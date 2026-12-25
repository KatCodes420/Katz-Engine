#include <Katz/Resources/ResourceManager.hpp>

#include <algorithm>
#include <cctype>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

namespace Katz::Resources
{
    const char* GetResourceTypeName(ResourceType type) noexcept
    {
        switch (type)
        {
        case ResourceType::Unknown:   return "Unknown";
        case ResourceType::Text:      return "Text";
        case ResourceType::Model:     return "Model";
        case ResourceType::Texture:   return "Texture";
        case ResourceType::Audio:     return "Audio";
        case ResourceType::Shader:    return "Shader";
        case ResourceType::Scene:     return "Scene";
        case ResourceType::Material:  return "Material";
        case ResourceType::Animation: return "Animation";
        case ResourceType::Font:      return "Font";
        case ResourceType::Binary:    return "Binary";
        }

        return "Unknown";
    }

    ResourceManager::ResourceManager(
        Platform::FileSystem& fileSystem,
        std::uint64_t memoryBudgetBytes
    )
        : m_fileSystem(fileSystem),
          m_memoryBudgetBytes(memoryBudgetBytes)
    {
    }

    ResourceType ResourceManager::DetectResourceType(
        std::string_view virtualPath
    ) noexcept
    {
        const std::size_t dot = virtualPath.find_last_of('.');

        if (dot == std::string_view::npos)
        {
            return ResourceType::Unknown;
        }

        std::string extension(virtualPath.substr(dot));

        std::transform(
            extension.begin(),
            extension.end(),
            extension.begin(),
            [](unsigned char character)
            {
                return static_cast<char>(std::tolower(character));
            }
        );

        if (extension == ".txt" ||
            extension == ".json" ||
            extension == ".xml" ||
            extension == ".yaml" ||
            extension == ".yml" ||
            extension == ".ini" ||
            extension == ".cfg" ||
            extension == ".csv" ||
            extension == ".md")
        {
            return ResourceType::Text;
        }

        if (extension == ".obj" ||
            extension == ".fbx" ||
            extension == ".gltf" ||
            extension == ".glb" ||
            extension == ".mesh" ||
            extension == ".model")
        {
            return ResourceType::Model;
        }

        if (extension == ".png" ||
            extension == ".jpg" ||
            extension == ".jpeg" ||
            extension == ".tga" ||
            extension == ".bmp" ||
            extension == ".dds" ||
            extension == ".ktx" ||
            extension == ".ktx2")
        {
            return ResourceType::Texture;
        }

        if (extension == ".wav" ||
            extension == ".ogg" ||
            extension == ".mp3" ||
            extension == ".flac")
        {
            return ResourceType::Audio;
        }

        if (extension == ".shader" ||
            extension == ".glsl" ||
            extension == ".vert" ||
            extension == ".frag" ||
            extension == ".hlsl" ||
            extension == ".spv")
        {
            return ResourceType::Shader;
        }

        if (extension == ".scene" || extension == ".katzscene")
        {
            return ResourceType::Scene;
        }

        if (extension == ".material" || extension == ".mat")
        {
            return ResourceType::Material;
        }

        if (extension == ".anim")
        {
            return ResourceType::Animation;
        }

        if (extension == ".ttf" || extension == ".otf")
        {
            return ResourceType::Font;
        }

        return ResourceType::Binary;
    }

    bool ResourceManager::IsHandleValidLocked(
        ResourceHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() || handle.index >= m_slots.size())
        {
            return false;
        }

        const Slot& slot = m_slots[handle.index];

        return slot.resource != nullptr &&
               slot.generation == handle.generation;
    }

    void ResourceManager::TouchLocked(Slot& slot) noexcept
    {
        ++m_accessCounter;

        // Keep zero reserved as the initial unused access value.
        if (m_accessCounter == 0U)
        {
            m_accessCounter = 1U;
        }

        slot.lastAccess = m_accessCounter;
    }

    void ResourceManager::EvictSlotLocked(std::uint32_t index)
    {
        Slot& slot = m_slots[index];

        if (!slot.resource)
        {
            return;
        }

        const ResourceHandle oldHandle{
            index,
            slot.generation
        };

        const auto found =
            m_resourcesByPath.find(slot.resource->virtualPath);

        if (found != m_resourcesByPath.end() &&
            found->second == oldHandle)
        {
            m_resourcesByPath.erase(found);
        }

        const std::uint64_t resourceBytes =
            slot.resource->metadata.sizeBytes;

        if (resourceBytes <= m_cachedBytes)
        {
            m_cachedBytes -= resourceBytes;
        }
        else
        {
            m_cachedBytes = 0;
        }

        slot.resource.reset();
        slot.lastAccess = 0;

        ++slot.generation;

        if (slot.generation == 0U)
        {
            slot.generation = 1U;
        }

        m_freeSlots.push_back(index);
    }

    bool ResourceManager::MakeRoomLocked(
        std::uint64_t incomingBytes,
        std::uint32_t excludedIndex,
        std::uint64_t reclaimBytes
    )
    {
        if (m_memoryBudgetBytes == 0U)
        {
            return true;
        }

        if (incomingBytes > m_memoryBudgetBytes ||
            reclaimBytes > m_cachedBytes)
        {
            return false;
        }

        while (m_cachedBytes - reclaimBytes >
               m_memoryBudgetBytes - incomingBytes)
        {
            std::uint32_t candidateIndex =
                ResourceHandle::InvalidIndex;

            std::uint64_t oldestAccess =
                std::numeric_limits<std::uint64_t>::max();

            for (std::size_t index = 0;
                 index < m_slots.size();
                 ++index)
            {
                const Slot& slot = m_slots[index];

                if (!slot.resource ||
                    index == excludedIndex ||
                    slot.resource.use_count() != 1L)
                {
                    continue;
                }

                if (slot.lastAccess < oldestAccess)
                {
                    oldestAccess = slot.lastAccess;
                    candidateIndex =
                        static_cast<std::uint32_t>(index);
                }
            }

            if (candidateIndex == ResourceHandle::InvalidIndex)
            {
                return false;
            }

            EvictSlotLocked(candidateIndex);
        }

        return true;
    }

    ResourceLoadResult ResourceManager::Load(
        std::string_view virtualPath
    )
    {
        std::string resolveError;

        const auto resolved = m_fileSystem.Resolve(
            virtualPath,
            resolveError
        );

        if (!resolved)
        {
            return {{}, std::move(resolveError)};
        }

        const std::string normalizedPath =
            resolved->virtualPath;

        // Fast path: return an already cached resource.
        {
            const std::lock_guard<std::mutex> lock(m_mutex);

            const auto found =
                m_resourcesByPath.find(normalizedPath);

            if (found != m_resourcesByPath.end())
            {
                if (IsHandleValidLocked(found->second))
                {
                    TouchLocked(m_slots[found->second.index]);
                    return {found->second, {}};
                }

                m_resourcesByPath.erase(found);
            }
        }

        // Perform disk I/O without holding the resource-manager mutex.
        auto readResult =
            m_fileSystem.ReadBinaryFile(normalizedPath);

        if (!readResult.success)
        {
            return {{}, readResult.error};
        }

        std::string metadataError;

        const auto fileMetadata = m_fileSystem.GetMetadata(
            normalizedPath,
            metadataError
        );

        if (!fileMetadata)
        {
            return {{}, std::move(metadataError)};
        }

        auto newResource = std::make_shared<Resource>();

        newResource->virtualPath = normalizedPath;
        newResource->data = std::move(readResult.data);

        newResource->metadata.type =
            DetectResourceType(normalizedPath);

        // Account for the bytes actually loaded, not a possibly
        // changing file size reported after the read.
        newResource->metadata.sizeBytes =
            static_cast<std::uint64_t>(newResource->data.size());

        newResource->metadata.lastWriteTime =
            fileMetadata->lastWriteTime;

        ResourcePtr immutableResource = std::move(newResource);

        const std::lock_guard<std::mutex> lock(m_mutex);

        // Another worker may have loaded this path while disk I/O ran.
        const auto existing =
            m_resourcesByPath.find(normalizedPath);

        if (existing != m_resourcesByPath.end())
        {
            if (IsHandleValidLocked(existing->second))
            {
                TouchLocked(m_slots[existing->second.index]);
                return {existing->second, {}};
            }

            m_resourcesByPath.erase(existing);
        }

        const std::uint64_t incomingBytes =
            immutableResource->metadata.sizeBytes;

        if (!MakeRoomLocked(incomingBytes))
        {
            return {
                {},
                "Resource exceeds the cache memory budget or all "
                "eviction candidates are referenced."
            };
        }

        if (incomingBytes >
            std::numeric_limits<std::uint64_t>::max() - m_cachedBytes)
        {
            return {{}, "Resource cache memory accounting overflow."};
        }

        std::uint32_t index = ResourceHandle::InvalidIndex;

        if (!m_freeSlots.empty())
        {
            index = m_freeSlots.back();
            m_freeSlots.pop_back();
        }
        else
        {
            if (m_slots.size() >=
                static_cast<std::size_t>(ResourceHandle::InvalidIndex))
            {
                return {{}, "Resource handle capacity exhausted."};
            }

            index = static_cast<std::uint32_t>(m_slots.size());
            m_slots.emplace_back();
        }

        Slot& slot = m_slots[index];

        const ResourceHandle handle{
            index,
            slot.generation
        };

        const auto [iterator, inserted] =
            m_resourcesByPath.emplace(normalizedPath, handle);

        if (!inserted)
        {
            m_freeSlots.push_back(index);
            return {{}, "Resource cache insertion failed."};
        }

        static_cast<void>(iterator);

        slot.resource = std::move(immutableResource);
        TouchLocked(slot);

        m_cachedBytes += incomingBytes;

        return {handle, {}};
    }

    Jobs::Job<ResourceLoadResult> ResourceManager::LoadAsync(
        Jobs::JobSystem& jobSystem,
        std::string virtualPath
    )
    {
        return jobSystem.Submit(
            [this, path = std::move(virtualPath)]
            {
                return Load(path);
            }
        );
    }

    ResourcePtr ResourceManager::Get(ResourceHandle handle)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        if (!IsHandleValidLocked(handle))
        {
            return {};
        }

        Slot& slot = m_slots[handle.index];
        TouchLocked(slot);

        return slot.resource;
    }

    bool ResourceManager::Unload(ResourceHandle handle)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        if (!IsHandleValidLocked(handle))
        {
            return false;
        }

        EvictSlotLocked(handle.index);
        return true;
    }

    bool ResourceManager::IsLoaded(ResourceHandle handle) const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return IsHandleValidLocked(handle);
    }

    std::size_t ResourceManager::LoadedCount() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_resourcesByPath.size();
    }

    std::uint64_t ResourceManager::CachedBytes() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_cachedBytes;
    }

    std::uint64_t ResourceManager::MemoryBudgetBytes() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_memoryBudgetBytes;
    }

    bool ResourceManager::SetMemoryBudget(std::uint64_t budgetBytes)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        m_memoryBudgetBytes = budgetBytes;

        if (budgetBytes == 0U)
        {
            return true;
        }

        return MakeRoomLocked(0U);
    }

    std::size_t ResourceManager::EvictUnused()
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        std::size_t evictedCount = 0;

        for (;;)
        {
            std::uint32_t candidateIndex =
                ResourceHandle::InvalidIndex;

            std::uint64_t oldestAccess =
                std::numeric_limits<std::uint64_t>::max();

            for (std::size_t index = 0;
                 index < m_slots.size();
                 ++index)
            {
                const Slot& slot = m_slots[index];

                if (!slot.resource ||
                    slot.resource.use_count() != 1L)
                {
                    continue;
                }

                if (slot.lastAccess < oldestAccess)
                {
                    oldestAccess = slot.lastAccess;

                    candidateIndex =
                        static_cast<std::uint32_t>(index);
                }
            }

            if (candidateIndex == ResourceHandle::InvalidIndex)
            {
                break;
            }

            EvictSlotLocked(candidateIndex);
            ++evictedCount;
        }

        return evictedCount;
    }

    std::size_t ResourceManager::GetReferenceCount(
        ResourceHandle handle
    ) const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        if (!IsHandleValidLocked(handle))
        {
            return 0U;
        }

        const long references =
            m_slots[handle.index].resource.use_count();

        return references > 1L
            ? static_cast<std::size_t>(references - 1L)
            : 0U;
    }

    ResourceReloadResult ResourceManager::Reload(
        ResourceHandle handle
    )
    {
        std::string virtualPath;
        std::uint64_t previousSize = 0;

        // Get the path and verify that the resource is not currently pinned.
        {
            const std::lock_guard<std::mutex> lock(m_mutex);

            if (!IsHandleValidLocked(handle))
            {
                return {false, false, "Invalid resource handle."};
            }

            const Slot& slot = m_slots[handle.index];

            if (slot.resource.use_count() != 1L)
            {
                return {
                    false,
                    false,
                    "Cannot reload a resource while external references exist."
                };
            }

            virtualPath = slot.resource->virtualPath;
            previousSize = slot.resource->metadata.sizeBytes;
        }

        auto readResult =
            m_fileSystem.ReadBinaryFile(virtualPath);

        if (!readResult.success)
        {
            return {false, false, readResult.error};
        }

        std::string metadataError;

        const auto fileMetadata = m_fileSystem.GetMetadata(
            virtualPath,
            metadataError
        );

        if (!fileMetadata)
        {
            return {false, false, std::move(metadataError)};
        }

        auto updatedResource = std::make_shared<Resource>();

        updatedResource->virtualPath = virtualPath;
        updatedResource->data = std::move(readResult.data);

        updatedResource->metadata.type =
            DetectResourceType(virtualPath);

        updatedResource->metadata.sizeBytes =
            static_cast<std::uint64_t>(updatedResource->data.size());

        updatedResource->metadata.lastWriteTime =
            fileMetadata->lastWriteTime;

        ResourcePtr immutableResource = std::move(updatedResource);

        const std::lock_guard<std::mutex> lock(m_mutex);

        if (!IsHandleValidLocked(handle))
        {
            return {
                false,
                false,
                "Resource was unloaded while reload was in progress."
            };
        }

        Slot& slot = m_slots[handle.index];

        if (slot.resource.use_count() != 1L)
        {
            return {
                false,
                false,
                "Resource became referenced while reload was in progress."
            };
        }

        if (slot.resource->metadata.sizeBytes != previousSize)
        {
            return {
                false,
                false,
                "Resource changed while reload was in progress."
            };
        }

        const std::uint64_t newSize =
            immutableResource->metadata.sizeBytes;

        if (!MakeRoomLocked(
            newSize,
            handle.index,
            previousSize
        ))
        {
            return {
                false,
                false,
                "Reload would exceed the memory budget."
            };
        }

        const std::uint64_t remainingBytes =
            m_cachedBytes - previousSize;

        if (newSize >
            std::numeric_limits<std::uint64_t>::max() - remainingBytes)
        {
            return {
                false,
                false,
                "Resource cache memory accounting overflow."
            };
        }

        slot.resource = std::move(immutableResource);
        m_cachedBytes = remainingBytes + newSize;

        TouchLocked(slot);

        return {true, true, {}};
    }

    ResourceReloadResult ResourceManager::ReloadIfChanged(
        ResourceHandle handle
    )
    {
        std::string virtualPath;
        ResourceMetadata previousMetadata;

        {
            const std::lock_guard<std::mutex> lock(m_mutex);

            if (!IsHandleValidLocked(handle))
            {
                return {false, false, "Invalid resource handle."};
            }

            const Slot& slot = m_slots[handle.index];

            virtualPath = slot.resource->virtualPath;
            previousMetadata = slot.resource->metadata;
        }

        std::string metadataError;

        const auto currentMetadata = m_fileSystem.GetMetadata(
            virtualPath,
            metadataError
        );

        if (!currentMetadata)
        {
            return {false, false, std::move(metadataError)};
        }

        if (currentMetadata->sizeBytes == previousMetadata.sizeBytes &&
            currentMetadata->lastWriteTime ==
                previousMetadata.lastWriteTime)
        {
            return {true, false, {}};
        }

        return Reload(handle);
    }

    void ResourceManager::Clear()
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        m_resourcesByPath.clear();
        m_freeSlots.clear();
        m_cachedBytes = 0;

        for (std::size_t index = 0;
             index < m_slots.size();
             ++index)
        {
            Slot& slot = m_slots[index];

            if (slot.resource)
            {
                slot.resource.reset();

                ++slot.generation;

                if (slot.generation == 0U)
                {
                    slot.generation = 1U;
                }
            }

            slot.lastAccess = 0;

            m_freeSlots.push_back(
                static_cast<std::uint32_t>(index)
            );
        }
    }
}
