#pragma once

#include <Katz/Jobs/JobSystem.hpp>
#include <Katz/Resources/ResourceManager.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Katz::Assets
{
    enum class AssetPriority : int
    {
        Background = 0,
        Normal = 1,
        High = 2,
        Critical = 3
    };

    enum class AssetStatus : std::uint8_t
    {
        Pending,
        Loading,
        Succeeded,
        Failed,
        Cancelled
    };

    struct AssetRequest final
    {
        std::string virtualPath;

        AssetPriority priority{AssetPriority::Normal};

        // Indices of prerequisite requests within this batch.
        std::vector<std::size_t> dependencies;
    };

    struct AssetResult final
    {
        AssetStatus status{AssetStatus::Pending};

        Resources::ResourceHandle resource{};

        std::string error;

        std::uint64_t bytesLoaded{0};

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return status == AssetStatus::Succeeded &&
                   resource.IsValid();
        }
    };

    struct AssetProgress final
    {
        std::size_t total{0};
        std::size_t pending{0};
        std::size_t loading{0};
        std::size_t succeeded{0};
        std::size_t failed{0};
        std::size_t cancelled{0};

        std::uint64_t bytesLoaded{0};

        [[nodiscard]] std::size_t Completed() const noexcept
        {
            return succeeded + failed + cancelled;
        }

        [[nodiscard]] bool IsComplete() const noexcept
        {
            return pending == 0U && loading == 0U;
        }
    };

    namespace Detail
    {
        struct AssetRequestState;
        struct AssetBatchState;
    }

    class AssetBatch final
    {
    public:
        AssetBatch() = default;

        [[nodiscard]] bool IsValid() const noexcept;

        [[nodiscard]] std::size_t Size() const noexcept;

        [[nodiscard]] AssetProgress GetProgress() const;

        [[nodiscard]] std::optional<AssetResult> GetResult(
            std::size_t index
        ) const;

        // Only pending requests can be cancelled.
        [[nodiscard]] bool Cancel(std::size_t index);

        [[nodiscard]] std::size_t CancelPending();

        [[nodiscard]] bool IsComplete() const;

        // Waits for every scheduled job in this batch.
        void Wait() const;

    private:
        explicit AssetBatch(
            std::shared_ptr<Detail::AssetBatchState> state
        );

        std::shared_ptr<Detail::AssetBatchState> m_state;

        friend class AssetStreamer;
    };

    class AssetStreamer final
    {
    public:
        AssetStreamer(
            Resources::ResourceManager& resourceManager,
            Jobs::JobSystem& jobSystem
        );

        // Higher-priority dependency-ready requests are submitted first.
        // Dependencies are indices in the provided request vector.
        // Invalid indices, duplicate dependencies and cycles are rejected.
        [[nodiscard]] AssetBatch LoadBatch(
            std::vector<AssetRequest> requests
        );

    private:
        Resources::ResourceManager& m_resourceManager;
        Jobs::JobSystem& m_jobSystem;
    };
}
