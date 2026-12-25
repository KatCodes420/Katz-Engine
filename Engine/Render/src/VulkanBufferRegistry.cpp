#include <Katz/Render/VulkanBufferRegistry.hpp>

#include <algorithm>
#include <limits>
#include <exception>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        bool MapBufferUsage(
            BufferUsage usage,
            VkBufferUsageFlags& output,
            std::string& error
        )
        {
            constexpr VkBufferUsageFlags transferUsage =
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT;

            switch (usage)
            {
            case BufferUsage::Vertex:
                output = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | transferUsage;
                return true;

            case BufferUsage::Index:
                output = VK_BUFFER_USAGE_INDEX_BUFFER_BIT | transferUsage;
                return true;

            case BufferUsage::Uniform:
                output = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | transferUsage;
                return true;

            case BufferUsage::Storage:
                output = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | transferUsage;
                return true;

            case BufferUsage::Staging:
                output = transferUsage;
                return true;
            }

            error = "Unsupported buffer usage.";
            return false;
        }
    }

    VulkanBufferRegistry::~VulkanBufferRegistry()
    {
        Shutdown();
    }

    bool VulkanBufferRegistry::Initialize(
        VulkanContext& context,
        std::uint64_t maximumBufferBytes,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan buffer registry is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot initialize a buffer registry with an uninitialized Vulkan context.";
            return false;
        }

        m_context = &context;
        m_maximumBufferBytes = maximumBufferBytes;

        return true;
    }

    void VulkanBufferRegistry::Shutdown() noexcept
    {
        for (BufferSlot& slot : m_slots)
        {
            slot.buffer.Shutdown();
            slot.active = false;
            slot.desc = {};
        }

        m_slots.clear();
        m_freeSlots.clear();

        m_context = nullptr;
        m_maximumBufferBytes = 0U;
    }

    bool VulkanBufferRegistry::IsInitialized() const noexcept
    {
        return m_context != nullptr && m_context->IsInitialized();
    }

    std::uint32_t VulkanBufferRegistry::NextGeneration(
        std::uint32_t generation
    ) noexcept
    {
        ++generation;

        if (generation == 0U)
        {
            generation = 1U;
        }

        return generation;
    }

    bool VulkanBufferRegistry::IsHandleValid(
        BufferHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            static_cast<std::size_t>(handle.index) >= m_slots.size())
        {
            return false;
        }

        const BufferSlot& slot = m_slots[handle.index];

        return slot.active && slot.generation == handle.generation;
    }

    BufferCreateResult VulkanBufferRegistry::CreateBuffer(
        const BufferDesc& desc,
        std::span<const std::byte> initialData
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Vulkan buffer registry is not initialized."};
        }

        if (desc.sizeBytes == 0U)
        {
            return {{}, "Buffer size must be greater than zero."};
        }

        if (desc.sizeBytes >
            static_cast<std::uint64_t>(
                std::numeric_limits<std::size_t>::max()
            ))
        {
            return {{}, "Buffer size exceeds the platform size limit."};
        }

        if (m_maximumBufferBytes != 0U &&
            desc.sizeBytes > m_maximumBufferBytes)
        {
            return {{}, "Buffer exceeds the configured device limit."};
        }

        if (initialData.size() > desc.sizeBytes)
        {
            return {{}, "Initial buffer data exceeds buffer capacity."};
        }

        VkBufferUsageFlags usage = 0U;
        std::string error;

        if (!MapBufferUsage(desc.usage, usage, error))
        {
            return {{}, std::move(error)};
        }

        VulkanBuffer buffer;
        VulkanBufferDesc vulkanDesc{};
        vulkanDesc.size = static_cast<VkDeviceSize>(desc.sizeBytes);
        vulkanDesc.usage = usage;

        // All initial RHI buffers are host writable in this first backend
        // slice. Non-coherent memory is supported by VulkanBuffer::Write.
        vulkanDesc.requiredMemoryProperties =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        vulkanDesc.preferredMemoryProperties =
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

        if (!buffer.Initialize(*m_context, vulkanDesc, error))
        {
            return {{}, std::move(error)};
        }

        if (!initialData.empty() &&
            !buffer.Write(0U, initialData, error))
        {
            return {{}, std::move(error)};
        }

        std::uint32_t index = BufferHandle::InvalidIndex;

        if (!m_freeSlots.empty())
        {
            index = m_freeSlots.back();
            m_freeSlots.pop_back();
        }
        else
        {
            if (m_slots.size() >=
                static_cast<std::size_t>(BufferHandle::InvalidIndex))
            {
                return {{}, "Vulkan buffer handle capacity exhausted."};
            }

            try
            {
                index = static_cast<std::uint32_t>(m_slots.size());
                m_slots.emplace_back();
            }
            catch (const std::exception& exception)
            {
                return {
                    {},
                    std::string("Vulkan buffer slot allocation failed: ") +
                        exception.what()
                };
            }
        }

        BufferSlot& slot = m_slots[index];
        slot.desc = desc;
        slot.buffer = std::move(buffer);
        slot.active = true;

        return {
            BufferHandle{index, slot.generation},
            {}
        };
    }

    bool VulkanBufferRegistry::WriteBuffer(
        BufferHandle handle,
        std::uint64_t offset,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan buffer registry is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale Vulkan buffer handle.";
            return false;
        }

        BufferSlot& slot = m_slots[handle.index];

        if (offset > slot.desc.sizeBytes ||
            data.size() > slot.desc.sizeBytes - offset)
        {
            error = "Buffer write exceeds buffer capacity.";
            return false;
        }

        return slot.buffer.Write(
            static_cast<VkDeviceSize>(offset),
            data,
            error
        );
    }

    bool VulkanBufferRegistry::DestroyBuffer(
        BufferHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan buffer registry is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale Vulkan buffer handle.";
            return false;
        }

        BufferSlot& slot = m_slots[handle.index];

        if (slot.referenceCount != 0U)
        {
            error = "Cannot destroy a buffer while it is referenced by another resource.";
            return false;
        }

        // Reserve before releasing the Vulkan allocation so a bookkeeping
        // allocation failure cannot leave a half-destroyed registry entry.
        try
        {
            m_freeSlots.reserve(m_freeSlots.size() + 1U);
        }
        catch (const std::exception& exception)
        {
            error = std::string("Failed to prepare buffer slot release: ") +
                exception.what();
            return false;
        }

        slot.buffer.Shutdown();
        slot.desc = {};
        slot.referenceCount = 0U;
        slot.active = false;
        slot.generation = NextGeneration(slot.generation);

        m_freeSlots.push_back(handle.index);

        return true;
    }

    bool VulkanBufferRegistry::IsBufferValid(
        BufferHandle handle
    ) const noexcept
    {
        return IsInitialized() && IsHandleValid(handle);
    }

    std::optional<BufferDesc> VulkanBufferRegistry::GetBufferDesc(
        BufferHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_slots[handle.index].desc;
    }

    VulkanBuffer* VulkanBufferRegistry::GetNativeBuffer(
        BufferHandle handle
    ) noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return nullptr;
        }

        return &m_slots[handle.index].buffer;
    }

    const VulkanBuffer* VulkanBufferRegistry::GetNativeBuffer(
        BufferHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return nullptr;
        }

        return &m_slots[handle.index].buffer;
    }

    bool VulkanBufferRegistry::AcquireReference(
        BufferHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsHandleValid(handle))
        {
            error = "Cannot reference an invalid or stale Vulkan buffer handle.";
            return false;
        }

        BufferSlot& slot = m_slots[handle.index];

        if (slot.referenceCount == std::numeric_limits<std::uint32_t>::max())
        {
            error = "Vulkan buffer reference count capacity exhausted.";
            return false;
        }

        ++slot.referenceCount;
        return true;
    }

    bool VulkanBufferRegistry::ReleaseReference(
        BufferHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsHandleValid(handle))
        {
            error = "Cannot release a reference to an invalid or stale Vulkan buffer.";
            return false;
        }

        BufferSlot& slot = m_slots[handle.index];

        if (slot.referenceCount == 0U)
        {
            error = "Vulkan buffer has no external references to release.";
            return false;
        }

        --slot.referenceCount;
        return true;
    }

    std::uint32_t VulkanBufferRegistry::GetReferenceCount(
        BufferHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return 0U;
        }

        return m_slots[handle.index].referenceCount;
    }

    std::size_t VulkanBufferRegistry::GetActiveBufferCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(
                m_slots.begin(),
                m_slots.end(),
                [](const BufferSlot& slot)
                {
                    return slot.active;
                }
            )
        );
    }
}
