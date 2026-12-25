#include <Katz/Resources/ResourceManager.hpp>

#include <memory>
#include <mutex>
#include <utility>

namespace Katz::Resources
{
    ResourceManager::ResourceManager(
        Platform::FileSystem& fileSystem
    )
        : m_fileSystem(fileSystem)
    {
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

        const std::string& normalizedPath =
            resolved->virtualPath;

        // First check whether the resource is already loaded.
        {
            const std::lock_guard<std::mutex> lock(m_mutex);

            const auto found =
                m_resourcesByPath.find(normalizedPath);

            if (found != m_resourcesByPath.end())
            {
                if (IsHandleValidLocked(found->second))
                {
                    return {found->second, {}};
                }

                m_resourcesByPath.erase(found);
            }
        }

        // Read outside the manager mutex.
        const auto readResult =
            m_fileSystem.ReadBinaryFile(normalizedPath);

        if (!readResult.success)
        {
            return {{}, readResult.error};
        }

        auto newResource = std::make_shared<Resource>();

        newResource->virtualPath = normalizedPath;
        newResource->data = readResult.data;

        ResourcePtr immutableResource = std::move(newResource);

        // Check the cache again in case another thread loaded it
        // while this thread was reading from disk.
        const std::lock_guard<std::mutex> lock(m_mutex);

        const auto found =
            m_resourcesByPath.find(normalizedPath);

        if (found != m_resourcesByPath.end())
        {
            if (IsHandleValidLocked(found->second))
            {
                return {found->second, {}};
            }

            m_resourcesByPath.erase(found);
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
        slot.resource = std::move(immutableResource);

        const ResourceHandle handle{
            index,
            slot.generation
        };

        m_resourcesByPath.emplace(normalizedPath, handle);

        return {handle, {}};
    }

    ResourcePtr ResourceManager::Get(
        ResourceHandle handle
    ) const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        if (!IsHandleValidLocked(handle))
        {
            return {};
        }

        return m_slots[handle.index].resource;
    }

    bool ResourceManager::Unload(ResourceHandle handle)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        if (!IsHandleValidLocked(handle))
        {
            return false;
        }

        Slot& slot = m_slots[handle.index];

        const auto found =
            m_resourcesByPath.find(slot.resource->virtualPath);

        if (found != m_resourcesByPath.end() &&
            found->second == handle)
        {
            m_resourcesByPath.erase(found);
        }

        slot.resource.reset();

        ++slot.generation;

        if (slot.generation == 0U)
        {
            slot.generation = 1U;
        }

        m_freeSlots.push_back(handle.index);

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

    void ResourceManager::Clear()
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        m_resourcesByPath.clear();
        m_freeSlots.clear();

        for (std::size_t index = 0;
             index < m_slots.size();
             ++index)
        {
            Slot& slot = m_slots[index];

            slot.resource.reset();

            ++slot.generation;

            if (slot.generation == 0U)
            {
                slot.generation = 1U;
            }

            m_freeSlots.push_back(
                static_cast<std::uint32_t>(index)
            );
        }
    }
}
