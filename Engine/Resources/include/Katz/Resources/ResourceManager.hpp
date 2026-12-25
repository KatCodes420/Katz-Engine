#pragma once

#include <Katz/Platform/FileSystem.hpp>
#include <Katz/Jobs/JobSystem.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Katz::Resources
{
    enum class ResourceType
    {
        Unknown,
        Text,
        Model,
        Texture,
        Audio,
        Shader,
        Scene,
        Material,
        Animation,
        Font,
        Binary
    };

    [[nodiscard]] const char* GetResourceTypeName(
        ResourceType type
    ) noexcept;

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

        friend bool operator!=(
            const ResourceHandle&,
            const ResourceHandle&
        ) = default;
    };

    struct ResourceMetadata final
    {
        ResourceType type{ResourceType::Unknown};
        std::uint64_t sizeBytes{0};
        std::filesystem::file_time_type lastWriteTime{};
    };

    struct Resource final
    {
        std::string virtualPath;
        ResourceMetadata metadata;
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

    struct ResourceReloadResult final
    {
        bool success{false};
        bool reloaded{false};
        std::string error;
    };

    class ResourceManager final
    {
    public:
        // A budget of zero means unlimited cache memory.
        explicit ResourceManager(
            Platform::FileSystem& fileSystem,
            std::uint64_t memoryBudgetBytes = 0
        );

        [[nodiscard]] ResourceLoadResult Load(
            std::string_view virtualPath
        );

        [[nodiscard]] Jobs::Job<ResourceLoadResult> LoadAsync(
            Jobs::JobSystem& jobSystem,
            std::string virtualPath
        );

        // Returned shared pointers keep their resource data alive.
        [[nodiscard]] ResourcePtr Get(ResourceHandle handle);

        [[nodiscard]] bool Unload(ResourceHandle handle);

        [[nodiscard]] bool IsLoaded(ResourceHandle handle) const;

        [[nodiscard]] std::size_t LoadedCount() const;

        [[nodiscard]] std::uint64_t CachedBytes() const;

        [[nodiscard]] std::uint64_t MemoryBudgetBytes() const;

        // Returns false if referenced resources prevent meeting the budget.
        // The new budget is still applied, and future loads respect it.
        [[nodiscard]] bool SetMemoryBudget(
            std::uint64_t budgetBytes
        );

        // Evicts every resource which has no external references.
        [[nodiscard]] std::size_t EvictUnused();

        // Number of external shared-pointer references.
        // The manager's own cache reference is excluded.
        [[nodiscard]] std::size_t GetReferenceCount(
            ResourceHandle handle
        ) const;

        // Reload preserves the handle but replaces the resource data.
        // Reload is rejected while external references exist.
        [[nodiscard]] ResourceReloadResult Reload(
            ResourceHandle handle
        );

        // Reloads only when size or modification time has changed.
        [[nodiscard]] ResourceReloadResult ReloadIfChanged(
            ResourceHandle handle
        );

        void Clear();

    private:
        struct Slot final
        {
            std::uint32_t generation{1};
            ResourcePtr resource;
            std::uint64_t lastAccess{0};
        };

        [[nodiscard]] static ResourceType DetectResourceType(
            std::string_view virtualPath
        ) noexcept;

        [[nodiscard]] bool IsHandleValidLocked(
            ResourceHandle handle
        ) const noexcept;

        void TouchLocked(Slot& slot) noexcept;

        [[nodiscard]] bool MakeRoomLocked(
            std::uint64_t incomingBytes,
            std::uint32_t excludedIndex = ResourceHandle::InvalidIndex,
            std::uint64_t reclaimBytes = 0
        );

        void EvictSlotLocked(std::uint32_t index);

        Platform::FileSystem& m_fileSystem;

        mutable std::mutex m_mutex;

        std::vector<Slot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;

        std::unordered_map<std::string, ResourceHandle>
            m_resourcesByPath;

        std::uint64_t m_cachedBytes{0};
        std::uint64_t m_memoryBudgetBytes{0};
        std::uint64_t m_accessCounter{0};
    };
}
