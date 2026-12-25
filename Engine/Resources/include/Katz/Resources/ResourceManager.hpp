#pragma once

#include <Katz/Platform/FileSystem.hpp>
#include <Katz/Jobs/JobSystem.hpp>

#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <cstddef>

namespace Katz::Resources
{
    struct ResourceHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const ResourceHandle&,
            const ResourceHandle&
        ) = default;
    };

    struct Resource final
    {
        std::string virtualPath;
        std::vector<std::byte> data;
    };

    using ResourcePtr = std::shared_ptr<const Resource>;

    struct ResourceLoadResult final
    {
        ResourceHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };

    class ResourceManager final
    {
    public:
        explicit ResourceManager(Platform::FileSystem& fileSystem);

        // The ResourceManager and its FileSystem must remain alive
        // until this returned job has completed.
        [[nodiscard]] Jobs::Job<ResourceLoadResult> LoadAsync(
            Jobs::JobSystem& jobSystem,
            std::string virtualPath
        );

        [[nodiscard]] ResourceLoadResult Load(
            std::string_view virtualPath
        );

        [[nodiscard]] ResourcePtr Get(
            ResourceHandle handle
        ) const;

        [[nodiscard]] bool Unload(ResourceHandle handle);

        [[nodiscard]] bool IsLoaded(ResourceHandle handle) const;

        [[nodiscard]] std::size_t LoadedCount() const;

        void Clear();

    private:
        struct Slot final
        {
            std::uint32_t generation{1};
            ResourcePtr resource;
        };

        [[nodiscard]] bool IsHandleValidLocked(
            ResourceHandle handle
        ) const noexcept;

        Platform::FileSystem& m_fileSystem;

        mutable std::mutex m_mutex;

        std::vector<Slot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;

        std::unordered_map<std::string, ResourceHandle> m_resourcesByPath;
    };
}
