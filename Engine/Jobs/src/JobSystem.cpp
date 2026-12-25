#include <Katz/Jobs/JobSystem.hpp>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <unordered_set>

namespace Katz::Jobs
{
    namespace Detail
    {
        struct JobState final
        {
            explicit JobState(const JobSystem* system)
                : owner(system)
            {
            }

            const JobSystem* owner;

            std::atomic<bool> completed{false};

            std::mutex completionMutex;
            std::condition_variable completionCondition;
            std::exception_ptr failure;

            // Accessed only while the owning JobSystem mutex is locked.
            std::vector<std::shared_ptr<JobTask>> dependents;
        };

        struct JobTask final
        {
            std::function<void()> function;
            std::shared_ptr<JobState> state;

            std::size_t remainingDependencies{0};
        };
    }

    JobHandle::JobHandle(
        std::shared_ptr<Detail::JobState> state
    )
        : m_state(std::move(state))
    {
    }

    bool JobHandle::IsValid() const noexcept
    {
        return m_state != nullptr;
    }

    bool JobHandle::IsComplete() const noexcept
    {
        return m_state != nullptr &&
               m_state->completed.load(std::memory_order_acquire);
    }

    void JobHandle::Wait() const
    {
        if (!m_state)
        {
            return;
        }

        std::unique_lock<std::mutex> lock(
            m_state->completionMutex
        );

        m_state->completionCondition.wait(
            lock,
            [this]
            {
                return m_state->completed.load(
                    std::memory_order_acquire
                );
            }
        );
    }

    void JobHandle::RethrowIfFailed() const
    {
        Wait();

        if (!m_state)
        {
            return;
        }

        std::exception_ptr failure;

        {
            const std::lock_guard<std::mutex> lock(
                m_state->completionMutex
            );

            failure = m_state->failure;
        }

        if (failure)
        {
            std::rethrow_exception(failure);
        }
    }

    JobSystem::JobSystem(std::size_t workerCount)
    {
        if (workerCount == 0U)
        {
            const unsigned int detected =
                std::thread::hardware_concurrency();

            // Leave one logical processor available for the application.
            workerCount = detected > 1U
                ? static_cast<std::size_t>(detected - 1U)
                : 1U;
        }

        workerCount = std::max<std::size_t>(workerCount, 1U);

        m_workers.reserve(workerCount);

        try
        {
            for (std::size_t index = 0;
                 index < workerCount;
                 ++index)
            {
                m_workers.emplace_back(
                    [this]
                    {
                        WorkerLoop();
                    }
                );
            }
        }
        catch (...)
        {
            {
                const std::lock_guard<std::mutex> lock(m_mutex);

                m_accepting = false;
                m_stopping = true;
            }

            m_condition.notify_all();

            for (auto& worker : m_workers)
            {
                if (worker.joinable())
                {
                    worker.join();
                }
            }

            throw;
        }
    }

    JobSystem::~JobSystem()
    {
        Shutdown();
    }

    JobHandle JobSystem::SubmitTask(
        std::function<void()> function,
        const std::vector<JobHandle>& dependencies
    )
    {
        auto task = std::make_shared<Detail::JobTask>();

        task->function = std::move(function);
        task->state = std::make_shared<Detail::JobState>(this);

        bool notifyWorkers = false;

        {
            const std::lock_guard<std::mutex> lock(m_mutex);

            if (!m_accepting)
            {
                throw std::logic_error(
                    "Cannot submit a job after shutdown has started."
                );
            }

            // Validate dependencies and reject duplicates before
            // modifying scheduler state.
            std::unordered_set<const Detail::JobState*> uniqueDependencies;
            uniqueDependencies.reserve(dependencies.size());

            for (const JobHandle& dependency : dependencies)
            {
                if (!dependency.m_state)
                {
                    throw std::invalid_argument(
                        "A job dependency contains an invalid handle."
                    );
                }

                if (dependency.m_state->owner != this)
                {
                    throw std::invalid_argument(
                        "A job dependency belongs to another JobSystem."
                    );
                }

                if (!uniqueDependencies.insert(
                    dependency.m_state.get()
                ).second)
                {
                    throw std::invalid_argument(
                        "Duplicate job dependencies are not allowed."
                    );
                }
            }

            for (const JobHandle& dependency : dependencies)
            {
                const auto& dependencyState = dependency.m_state;

                if (!dependencyState->completed.load(
                    std::memory_order_acquire
                ))
                {
                    ++task->remainingDependencies;

                    dependencyState->dependents.push_back(task);
                }
            }

            ++m_outstandingTasks;

            if (task->remainingDependencies == 0U)
            {
                m_readyQueue.push_back(task);
                notifyWorkers = true;
            }
        }

        if (notifyWorkers)
        {
            m_condition.notify_one();
        }

        return JobHandle(task->state);
    }

    void JobSystem::WorkerLoop()
    {
        for (;;)
        {
            std::shared_ptr<Detail::JobTask> task;

            {
                std::unique_lock<std::mutex> lock(m_mutex);

                m_condition.wait(
                    lock,
                    [this]
                    {
                        return !m_readyQueue.empty() ||
                            (m_stopping && m_outstandingTasks == 0U);
                    }
                );

                if (m_readyQueue.empty())
                {
                    if (m_stopping && m_outstandingTasks == 0U)
                    {
                        return;
                    }

                    continue;
                }

                task = std::move(m_readyQueue.front());
                m_readyQueue.pop_front();
            }

            std::exception_ptr failure;

            try
            {
                task->function();
            }
            catch (...)
            {
                failure = std::current_exception();
            }

            {
                const std::lock_guard<std::mutex> lock(m_mutex);

                {
                    // Protect the condition-variable predicate with
                    // the same mutex used by JobHandle::Wait().
                    const std::lock_guard<std::mutex> completionLock(
                        task->state->completionMutex
                    );

                    task->state->failure = failure;
                    task->state->completed.store(
                        true,
                        std::memory_order_release
                    );
                }

                // Make dependent tasks ready when their last prerequisite
                // finishes. A failed prerequisite still counts as complete;
                // callers can inspect its exception through its JobHandle.
                for (const auto& dependent : task->state->dependents)
                {
                    if (dependent->remainingDependencies > 0U)
                    {
                        --dependent->remainingDependencies;
                    }

                    if (dependent->remainingDependencies == 0U)
                    {
                        m_readyQueue.push_back(dependent);
                    }
                }

                task->state->dependents.clear();

                --m_outstandingTasks;

                if (m_outstandingTasks == 0U)
                {
                    m_idleCondition.notify_all();
                }
            }

            task->state->completionCondition.notify_all();
            m_condition.notify_all();
        }
    }

    void JobSystem::WaitIdle()
    {
        std::unique_lock<std::mutex> lock(m_mutex);

        m_idleCondition.wait(
            lock,
            [this]
            {
                return m_outstandingTasks == 0U;
            }
        );
    }

    void JobSystem::Shutdown()
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);

            m_accepting = false;
            m_stopping = true;
        }

        m_condition.notify_all();

        for (auto& worker : m_workers)
        {
            if (worker.joinable())
            {
                worker.join();
            }
        }

        m_workers.clear();
    }

    std::size_t JobSystem::WorkerCount() const noexcept
    {
        return m_workers.size();
    }
}
