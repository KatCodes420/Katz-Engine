#include <Katz/Assets/AssetStreamer.hpp>

#include <algorithm>
#include <exception>
#include <limits>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <utility>

namespace Katz::Assets
{
    namespace Detail
    {
        struct AssetRequestState final
        {
            mutable std::mutex mutex;

            AssetStatus status{AssetStatus::Pending};

            Resources::ResourceHandle resource{};

            std::string error;

            std::uint64_t bytesLoaded{0};
        };

        struct AssetBatchState final
        {
            std::vector<std::shared_ptr<AssetRequestState>> requests;

            std::vector<Jobs::JobHandle> jobs;
        };
    }

    namespace
    {
        bool IsTerminal(AssetStatus status) noexcept
        {
            return status == AssetStatus::Succeeded ||
                   status == AssetStatus::Failed ||
                   status == AssetStatus::Cancelled;
        }

        void SetFailure(
            const std::shared_ptr<Detail::AssetRequestState>& state,
            std::string error
        )
        {
            const std::lock_guard<std::mutex> lock(state->mutex);

            state->error = std::move(error);
            state->status = AssetStatus::Failed;
        }
    }

    AssetBatch::AssetBatch(
        std::shared_ptr<Detail::AssetBatchState> state
    )
        : m_state(std::move(state))
    {
    }

    bool AssetBatch::IsValid() const noexcept
    {
        return m_state != nullptr;
    }

    std::size_t AssetBatch::Size() const noexcept
    {
        return m_state ? m_state->requests.size() : 0U;
    }

    AssetProgress AssetBatch::GetProgress() const
    {
        AssetProgress progress;

        if (!m_state)
        {
            return progress;
        }

        progress.total = m_state->requests.size();

        for (const auto& state : m_state->requests)
        {
            const std::lock_guard<std::mutex> lock(state->mutex);

            switch (state->status)
            {
            case AssetStatus::Pending:
                ++progress.pending;
                break;

            case AssetStatus::Loading:
                ++progress.loading;
                break;

            case AssetStatus::Succeeded:
                ++progress.succeeded;
                break;

            case AssetStatus::Failed:
                ++progress.failed;
                break;

            case AssetStatus::Cancelled:
                ++progress.cancelled;
                break;
            }

            if (state->bytesLoaded >
                std::numeric_limits<std::uint64_t>::max() -
                    progress.bytesLoaded)
            {
                progress.bytesLoaded =
                    std::numeric_limits<std::uint64_t>::max();
            }
            else
            {
                progress.bytesLoaded += state->bytesLoaded;
            }
        }

        return progress;
    }

    std::optional<AssetResult> AssetBatch::GetResult(
        std::size_t index
    ) const
    {
        if (!m_state || index >= m_state->requests.size())
        {
            return std::nullopt;
        }

        const auto& state = m_state->requests[index];

        const std::lock_guard<std::mutex> lock(state->mutex);

        return AssetResult{
            state->status,
            state->resource,
            state->error,
            state->bytesLoaded
        };
    }

    bool AssetBatch::Cancel(std::size_t index)
    {
        if (!m_state || index >= m_state->requests.size())
        {
            return false;
        }

        const auto& state = m_state->requests[index];

        const std::lock_guard<std::mutex> lock(state->mutex);

        if (state->status != AssetStatus::Pending)
        {
            return false;
        }

        state->status = AssetStatus::Cancelled;
        state->error = "Asset request was cancelled before loading.";

        return true;
    }

    std::size_t AssetBatch::CancelPending()
    {
        if (!m_state)
        {
            return 0U;
        }

        std::size_t cancelledCount = 0;

        for (std::size_t index = 0;
             index < m_state->requests.size();
             ++index)
        {
            if (Cancel(index))
            {
                ++cancelledCount;
            }
        }

        return cancelledCount;
    }

    bool AssetBatch::IsComplete() const
    {
        return GetProgress().IsComplete();
    }

    void AssetBatch::Wait() const
    {
        if (!m_state)
        {
            return;
        }

        for (const auto& job : m_state->jobs)
        {
            job.Wait();
        }
    }

    AssetStreamer::AssetStreamer(
        Resources::ResourceManager& resourceManager,
        Jobs::JobSystem& jobSystem
    )
        : m_resourceManager(resourceManager),
          m_jobSystem(jobSystem)
    {
    }

    AssetBatch AssetStreamer::LoadBatch(
        std::vector<AssetRequest> requests
    )
    {
        const std::size_t count = requests.size();

        struct ReadyNode final
        {
            std::size_t index;
            int priority;
        };

        struct PriorityCompare final
        {
            bool operator()(
                const ReadyNode& left,
                const ReadyNode& right
            ) const noexcept
            {
                if (left.priority != right.priority)
                {
                    return left.priority < right.priority;
                }

                return left.index > right.index;
            }
        };

        // Validate requests and construct the dependency graph.
        std::vector<std::size_t> indegree(count, 0U);

        std::vector<std::vector<std::size_t>> dependents(count);

        for (std::size_t index = 0; index < count; ++index)
        {
            if (requests[index].virtualPath.empty())
            {
                throw std::invalid_argument(
                    "Asset request path cannot be empty."
                );
            }

            std::vector<bool> seen(count, false);

            for (const std::size_t dependency :
                 requests[index].dependencies)
            {
                if (dependency >= count)
                {
                    throw std::invalid_argument(
                        "Asset dependency index is out of range."
                    );
                }

                if (dependency == index)
                {
                    throw std::invalid_argument(
                        "An asset cannot depend on itself."
                    );
                }

                if (seen[dependency])
                {
                    throw std::invalid_argument(
                        "Duplicate asset dependencies are not allowed."
                    );
                }

                seen[dependency] = true;

                ++indegree[index];
                dependents[dependency].push_back(index);
            }
        }

        // Topologically order requests. Among currently ready requests,
        // Critical is submitted before High, Normal and Background.
        std::priority_queue<
            ReadyNode,
            std::vector<ReadyNode>,
            PriorityCompare
        > ready;

        for (std::size_t index = 0; index < count; ++index)
        {
            if (indegree[index] == 0U)
            {
                ready.push({
                    index,
                    static_cast<int>(requests[index].priority)
                });
            }
        }

        std::vector<std::size_t> schedule;
        schedule.reserve(count);

        while (!ready.empty())
        {
            const ReadyNode current = ready.top();
            ready.pop();

            schedule.push_back(current.index);

            for (const std::size_t dependent :
                 dependents[current.index])
            {
                --indegree[dependent];

                if (indegree[dependent] == 0U)
                {
                    ready.push({
                        dependent,
                        static_cast<int>(
                            requests[dependent].priority
                        )
                    });
                }
            }
        }

        if (schedule.size() != count)
        {
            throw std::invalid_argument(
                "Asset dependency cycle detected."
            );
        }

        auto batch = std::make_shared<Detail::AssetBatchState>();

        batch->requests.reserve(count);
        batch->jobs.reserve(count);

        for (std::size_t index = 0; index < count; ++index)
        {
            batch->requests.push_back(
                std::make_shared<Detail::AssetRequestState>()
            );
        }

        std::vector<Jobs::JobHandle> handles(count);

        for (const std::size_t index : schedule)
        {
            const auto& request = requests[index];

            const auto state = batch->requests[index];

            std::vector<Jobs::JobHandle> dependencyHandles;
            std::vector<
                std::shared_ptr<Detail::AssetRequestState>
            > dependencyStates;

            for (const std::size_t dependency :
                 request.dependencies)
            {
                dependencyHandles.push_back(handles[dependency]);

                dependencyStates.push_back(
                    batch->requests[dependency]
                );
            }

            auto* resourceManager = &m_resourceManager;

            const std::string path = request.virtualPath;

            auto job = m_jobSystem.SubmitAfter(
                dependencyHandles,
                [
                    resourceManager,
                    state,
                    dependencyStates,
                    path
                ]
                {
                    // Cancellation and starting a request are
                    // mutually exclusive state transitions.
                    {
                        const std::lock_guard<std::mutex> lock(
                            state->mutex
                        );

                        if (state->status != AssetStatus::Pending)
                        {
                            return;
                        }

                        state->status = AssetStatus::Loading;
                    }

                    // A prerequisite that failed or was cancelled
                    // prevents this request from loading.
                    for (const auto& dependency : dependencyStates)
                    {
                        AssetStatus dependencyStatus;

                        {
                            const std::lock_guard<std::mutex> lock(
                                dependency->mutex
                            );

                            dependencyStatus = dependency->status;
                        }

                        if (dependencyStatus != AssetStatus::Succeeded)
                        {
                            SetFailure(
                                state,
                                "An asset dependency did not load successfully."
                            );

                            return;
                        }
                    }

                    try
                    {
                        const auto result =
                            resourceManager->Load(path);

                        if (!result.Succeeded())
                        {
                            SetFailure(
                                state,
                                result.error.empty()
                                    ? "Asset loading failed."
                                    : result.error
                            );

                            return;
                        }

                        std::uint64_t bytesLoaded = 0U;

                        const auto resource =
                            resourceManager->Get(result.handle);

                        if (resource)
                        {
                            bytesLoaded =
                                resource->metadata.sizeBytes;
                        }

                        {
                            const std::lock_guard<std::mutex> lock(
                                state->mutex
                            );

                            state->resource = result.handle;
                            state->bytesLoaded = bytesLoaded;
                            state->status = AssetStatus::Succeeded;
                        }
                    }
                    catch (const std::exception& exception)
                    {
                        SetFailure(state, exception.what());
                    }
                    catch (...)
                    {
                        SetFailure(
                            state,
                            "Unknown exception while loading an asset."
                        );
                    }
                }
            );

            handles[index] = job.Handle();
            batch->jobs.push_back(job.Handle());
        }

        return AssetBatch(std::move(batch));
    }
}
