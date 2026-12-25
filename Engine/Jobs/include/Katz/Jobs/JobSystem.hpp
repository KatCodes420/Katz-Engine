#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace Katz::Jobs
{
    namespace Detail
    {
        struct JobState;
        struct JobTask;
    }

    class JobSystem;

    class JobHandle final
    {
    public:
        JobHandle() = default;

        [[nodiscard]] bool IsValid() const noexcept;
        [[nodiscard]] bool IsComplete() const noexcept;

        void Wait() const;
        void RethrowIfFailed() const;

    private:
        explicit JobHandle(
            std::shared_ptr<Detail::JobState> state
        );

        std::shared_ptr<Detail::JobState> m_state;

        friend class JobSystem;
    };

    template <typename T>
    class Job final
    {
    public:
        Job(JobHandle handle, std::future<T>&& future)
            : m_handle(std::move(handle)),
              m_future(std::move(future))
        {
        }

        Job(const Job&) = delete;
        Job& operator=(const Job&) = delete;

        Job(Job&&) noexcept = default;
        Job& operator=(Job&&) noexcept = default;

        [[nodiscard]] JobHandle Handle() const noexcept
        {
            return m_handle;
        }

        [[nodiscard]] bool IsReady() const noexcept
        {
            return m_handle.IsComplete();
        }

        void Wait() const
        {
            m_handle.Wait();
        }

        T Get() requires (!std::is_void_v<T>)
        {
            return m_future.get();
        }

        void Get() requires std::is_void_v<T>
        {
            m_future.get();
        }

    private:
        JobHandle m_handle;
        std::future<T> m_future;
    };

    class JobSystem final
    {
    public:
        // Zero selects an automatic worker count.
        explicit JobSystem(std::size_t workerCount = 0);

        ~JobSystem();

        JobSystem(const JobSystem&) = delete;
        JobSystem& operator=(const JobSystem&) = delete;

        JobSystem(JobSystem&&) = delete;
        JobSystem& operator=(JobSystem&&) = delete;

        template <typename Function>
        auto Submit(Function&& function)
        {
            return SubmitAfter(
                std::vector<JobHandle>{},
                std::forward<Function>(function)
            );
        }

        template <typename Function>
        auto SubmitAfter(
            const std::vector<JobHandle>& dependencies,
            Function&& function
        )
        {
            using Callable = std::decay_t<Function>;
            using Result = std::invoke_result_t<Callable&>;

            static_assert(
                !std::is_reference_v<Result>,
                "Jobs must return values, void, or value types; references are not supported."
            );

            auto promise =
                std::make_shared<std::promise<Result>>();

            auto future = promise->get_future();

            auto callable =
                std::make_shared<Callable>(
                    std::forward<Function>(function)
                );

            std::function<void()> task =
                [promise, callable]() mutable
                {
                    try
                    {
                        if constexpr (std::is_void_v<Result>)
                        {
                            std::invoke(*callable);
                            promise->set_value();
                        }
                        else
                        {
                            promise->set_value(
                                std::invoke(*callable)
                            );
                        }
                    }
                    catch (...)
                    {
                        const std::exception_ptr failure =
                            std::current_exception();

                        try
                        {
                            promise->set_exception(failure);
                        }
                        catch (...)
                        {
                            // Preserve the original task exception.
                        }

                        throw;
                    }
                };

            JobHandle handle = SubmitTask(
                std::move(task),
                dependencies
            );

            return Job<Result>(
                std::move(handle),
                std::move(future)
            );
        }

        // Wait for every accepted task, including dependent tasks.
        void WaitIdle();

        // Stop accepting tasks, drain pending work, and join workers.
        void Shutdown();

        [[nodiscard]] std::size_t WorkerCount() const noexcept;

    private:
        [[nodiscard]] JobHandle SubmitTask(
            std::function<void()> function,
            const std::vector<JobHandle>& dependencies
        );

        void WorkerLoop();

        mutable std::mutex m_mutex;
        std::condition_variable m_condition;
        std::condition_variable m_idleCondition;

        std::deque<std::shared_ptr<Detail::JobTask>> m_readyQueue;
        std::vector<std::thread> m_workers;

        bool m_accepting{true};
        bool m_stopping{false};

        std::size_t m_outstandingTasks{0};
    };
}
