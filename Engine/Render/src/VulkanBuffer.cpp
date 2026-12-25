#include <Katz/Render/VulkanBuffer.hpp>

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] std::string BufferVkError(
            const char* operation,
            VkResult result
        )
        {
            return std::string(operation) +
                " failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }

        [[nodiscard]] bool SelectMemoryType(
            const VkPhysicalDeviceMemoryProperties& memoryProperties,
            std::uint32_t allowedTypes,
            VkMemoryPropertyFlags required,
            VkMemoryPropertyFlags preferred,
            std::uint32_t& selectedIndex,
            VkMemoryPropertyFlags& selectedProperties
        )
        {
            bool found = false;
            unsigned int bestScore = 0U;

            for (std::uint32_t index = 0U;
                 index < memoryProperties.memoryTypeCount;
                 ++index)
            {
                if ((allowedTypes & (1U << index)) == 0U)
                {
                    continue;
                }

                const VkMemoryPropertyFlags flags =
                    memoryProperties.memoryTypes[index].propertyFlags;

                if ((flags & required) != required)
                {
                    continue;
                }

                const auto matchedPreferred =
                    static_cast<std::uint32_t>(flags & preferred);

                const unsigned int score =
                    static_cast<unsigned int>(
                        std::popcount(matchedPreferred)
                    );

                if (!found || score > bestScore)
                {
                    found = true;
                    bestScore = score;
                    selectedIndex = index;
                    selectedProperties = flags;
                }
            }

            return found;
        }
    }

    VulkanBuffer::~VulkanBuffer()
    {
        Shutdown();
    }

    VulkanBuffer::VulkanBuffer(VulkanBuffer&& other) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanBuffer& VulkanBuffer::operator=(VulkanBuffer&& other) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanBuffer::MoveFrom(VulkanBuffer&& other) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_buffer = std::exchange(other.m_buffer, VK_NULL_HANDLE);
        m_memory = std::exchange(other.m_memory, VK_NULL_HANDLE);

        m_size = std::exchange(other.m_size, 0U);
        m_usage = std::exchange(other.m_usage, 0U);
        m_allocationSize = std::exchange(other.m_allocationSize, 0U);
        m_nonCoherentAtomSize =
            std::exchange(other.m_nonCoherentAtomSize, 1U);

        m_memoryProperties =
            std::exchange(other.m_memoryProperties, 0U);

        m_mappedData = std::exchange(other.m_mappedData, nullptr);
    }

    bool VulkanBuffer::Initialize(
        VulkanContext& context,
        const VulkanBufferDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan buffer is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a buffer from an uninitialized Vulkan context.";
            return false;
        }

        if (desc.size == 0U)
        {
            error = "Vulkan buffer size must be greater than zero.";
            return false;
        }

        if (desc.usage == 0U)
        {
            error = "Vulkan buffer usage must not be empty.";
            return false;
        }

        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = desc.size;
        bufferInfo.usage = desc.usage;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VkBuffer buffer = VK_NULL_HANDLE;
        VkResult result = vkCreateBuffer(
            context.GetDevice(),
            &bufferInfo,
            nullptr,
            &buffer
        );

        if (result != VK_SUCCESS)
        {
            error = BufferVkError("vkCreateBuffer", result);
            return false;
        }

        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(
            context.GetDevice(),
            buffer,
            &requirements
        );

        VkPhysicalDeviceMemoryProperties physicalMemoryProperties{};
        vkGetPhysicalDeviceMemoryProperties(
            context.GetPhysicalDevice(),
            &physicalMemoryProperties
        );

        std::uint32_t memoryTypeIndex = 0U;
        VkMemoryPropertyFlags selectedProperties = 0U;

        if (!SelectMemoryType(
            physicalMemoryProperties,
            requirements.memoryTypeBits,
            desc.requiredMemoryProperties,
            desc.preferredMemoryProperties,
            memoryTypeIndex,
            selectedProperties
        ))
        {
            vkDestroyBuffer(context.GetDevice(), buffer, nullptr);
            error = "No compatible Vulkan memory type satisfies the required properties.";
            return false;
        }

        VkMemoryAllocateInfo allocationInfo{};
        allocationInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocationInfo.allocationSize = requirements.size;
        allocationInfo.memoryTypeIndex = memoryTypeIndex;

        VkDeviceMemory memory = VK_NULL_HANDLE;

        result = vkAllocateMemory(
            context.GetDevice(),
            &allocationInfo,
            nullptr,
            &memory
        );

        if (result != VK_SUCCESS)
        {
            vkDestroyBuffer(context.GetDevice(), buffer, nullptr);
            error = BufferVkError("vkAllocateMemory", result);
            return false;
        }

        result = vkBindBufferMemory(
            context.GetDevice(),
            buffer,
            memory,
            0U
        );

        if (result != VK_SUCCESS)
        {
            vkFreeMemory(context.GetDevice(), memory, nullptr);
            vkDestroyBuffer(context.GetDevice(), buffer, nullptr);
            error = BufferVkError("vkBindBufferMemory", result);
            return false;
        }

        m_context = &context;
        m_buffer = buffer;
        m_memory = memory;
        m_size = desc.size;
        m_usage = desc.usage;
        m_allocationSize = requirements.size;
        m_memoryProperties = selectedProperties;

        m_nonCoherentAtomSize = std::max<VkDeviceSize>(
            context.GetPhysicalDeviceProperties()
                .limits.nonCoherentAtomSize,
            1U
        );

        return true;
    }

    void VulkanBuffer::Shutdown() noexcept
    {
        if (m_context != nullptr && m_context->IsInitialized())
        {
            const VkDevice device = m_context->GetDevice();

            if (m_mappedData != nullptr &&
                m_memory != VK_NULL_HANDLE)
            {
                vkUnmapMemory(device, m_memory);
            }

            if (m_buffer != VK_NULL_HANDLE)
            {
                vkDestroyBuffer(device, m_buffer, nullptr);
            }

            if (m_memory != VK_NULL_HANDLE)
            {
                vkFreeMemory(device, m_memory, nullptr);
            }
        }

        m_context = nullptr;
        m_buffer = VK_NULL_HANDLE;
        m_memory = VK_NULL_HANDLE;
        m_size = 0U;
        m_usage = 0U;
        m_allocationSize = 0U;
        m_nonCoherentAtomSize = 1U;
        m_memoryProperties = 0U;
        m_mappedData = nullptr;
    }

    bool VulkanBuffer::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_buffer != VK_NULL_HANDLE &&
            m_memory != VK_NULL_HANDLE;
    }

    bool VulkanBuffer::IsMapped() const noexcept
    {
        return m_mappedData != nullptr;
    }

    VkBuffer VulkanBuffer::GetHandle() const noexcept
    {
        return m_buffer;
    }

    VkDeviceMemory VulkanBuffer::GetMemory() const noexcept
    {
        return m_memory;
    }

    VkDeviceSize VulkanBuffer::GetSize() const noexcept
    {
        return m_size;
    }

    VkBufferUsageFlags VulkanBuffer::GetUsage() const noexcept
    {
        return m_usage;
    }

    bool VulkanBuffer::IsCompatibleWith(
        const VulkanContext& context
    ) const noexcept
    {
        return m_context == &context;
    }

    VkDeviceSize VulkanBuffer::GetAllocationSize() const noexcept
    {
        return m_allocationSize;
    }

    VkMemoryPropertyFlags VulkanBuffer::GetMemoryProperties() const noexcept
    {
        return m_memoryProperties;
    }

    bool VulkanBuffer::IsHostVisible() const noexcept
    {
        return (m_memoryProperties &
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0U;
    }

    bool VulkanBuffer::IsHostCoherent() const noexcept
    {
        return (m_memoryProperties &
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0U;
    }

    bool VulkanBuffer::ValidateRange(
        VkDeviceSize offset,
        VkDeviceSize size,
        std::string& error
    ) const
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan buffer is not initialized.";
            return false;
        }

        if (offset > m_size || size > m_size - offset)
        {
            error = "Vulkan buffer operation exceeds buffer capacity.";
            return false;
        }

        return true;
    }

    bool VulkanBuffer::Map(
        void*& mappedData,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot map an uninitialized Vulkan buffer.";
            return false;
        }

        if (!IsHostVisible())
        {
            error = "Vulkan buffer memory is not host visible.";
            return false;
        }

        if (m_mappedData != nullptr)
        {
            error = "Vulkan buffer memory is already mapped.";
            return false;
        }

        const VkResult result = vkMapMemory(
            m_context->GetDevice(),
            m_memory,
            0U,
            VK_WHOLE_SIZE,
            0U,
            &m_mappedData
        );

        if (result != VK_SUCCESS)
        {
            m_mappedData = nullptr;
            error = BufferVkError("vkMapMemory", result);
            return false;
        }

        mappedData = m_mappedData;
        return true;
    }

    void VulkanBuffer::Unmap() noexcept
    {
        if (m_mappedData == nullptr)
        {
            return;
        }

        if (m_context != nullptr &&
            m_context->IsInitialized() &&
            m_memory != VK_NULL_HANDLE)
        {
            vkUnmapMemory(m_context->GetDevice(), m_memory);
        }

        m_mappedData = nullptr;
    }

    bool VulkanBuffer::SynchronizeMappedRange(
        VkDeviceSize offset,
        VkDeviceSize size,
        bool flush,
        std::string& error
    ) const
    {
        error.clear();

        if (size == 0U || IsHostCoherent())
        {
            return true;
        }

        if (m_mappedData == nullptr)
        {
            error = "Cannot synchronize Vulkan memory that is not mapped.";
            return false;
        }

        const VkDeviceSize atom = m_nonCoherentAtomSize;
        const VkDeviceSize alignedOffset = (offset / atom) * atom;
        const VkDeviceSize end = offset + size;
        VkDeviceSize alignedEnd = end;

        const VkDeviceSize remainder = end % atom;

        if (remainder != 0U)
        {
            const VkDeviceSize adjustment = atom - remainder;

            if (adjustment <= m_allocationSize - end)
            {
                alignedEnd += adjustment;
            }
            else
            {
                // Vulkan permits the final non-coherent range to end at
                // the allocation boundary even when that boundary is not
                // a multiple of nonCoherentAtomSize.
                alignedEnd = m_allocationSize;
            }
        }

        alignedEnd = std::min(alignedEnd, m_allocationSize);

        if (alignedEnd <= alignedOffset)
        {
            error = "Calculated non-coherent memory range is invalid.";
            return false;
        }

        VkMappedMemoryRange range{};
        range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        range.memory = m_memory;
        range.offset = alignedOffset;
        range.size = alignedEnd == m_allocationSize
            ? VK_WHOLE_SIZE
            : alignedEnd - alignedOffset;

        const VkResult result = flush
            ? vkFlushMappedMemoryRanges(
                m_context->GetDevice(),
                1U,
                &range
            )
            : vkInvalidateMappedMemoryRanges(
                m_context->GetDevice(),
                1U,
                &range
            );

        if (result != VK_SUCCESS)
        {
            error = BufferVkError(
                flush
                    ? "vkFlushMappedMemoryRanges"
                    : "vkInvalidateMappedMemoryRanges",
                result
            );
            return false;
        }

        return true;
    }

    bool VulkanBuffer::Write(
        VkDeviceSize offset,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        if (!ValidateRange(
            offset,
            static_cast<VkDeviceSize>(data.size()),
            error
        ))
        {
            return false;
        }

        if (data.empty())
        {
            return true;
        }

        if (!IsHostVisible())
        {
            error = "Cannot write directly to non-host-visible Vulkan memory.";
            return false;
        }

        const bool mappedHere = !IsMapped();

        if (mappedHere)
        {
            void* mapped = nullptr;

            if (!Map(mapped, error))
            {
                return false;
            }
        }

        auto* destination =
            static_cast<std::byte*>(m_mappedData) +
            static_cast<std::size_t>(offset);

        std::memcpy(destination, data.data(), data.size());

        const bool synchronized = SynchronizeMappedRange(
            offset,
            static_cast<VkDeviceSize>(data.size()),
            true,
            error
        );

        if (mappedHere)
        {
            Unmap();
        }

        return synchronized;
    }

    bool VulkanBuffer::Read(
        VkDeviceSize offset,
        std::span<std::byte> output,
        std::string& error
    )
    {
        if (!ValidateRange(
            offset,
            static_cast<VkDeviceSize>(output.size()),
            error
        ))
        {
            return false;
        }

        if (output.empty())
        {
            return true;
        }

        if (!IsHostVisible())
        {
            error = "Cannot read directly from non-host-visible Vulkan memory.";
            return false;
        }

        const bool mappedHere = !IsMapped();

        if (mappedHere)
        {
            void* mapped = nullptr;

            if (!Map(mapped, error))
            {
                return false;
            }
        }

        if (!SynchronizeMappedRange(
            offset,
            static_cast<VkDeviceSize>(output.size()),
            false,
            error
        ))
        {
            if (mappedHere)
            {
                Unmap();
            }

            return false;
        }

        const auto* source =
            static_cast<const std::byte*>(m_mappedData) +
            static_cast<std::size_t>(offset);

        std::memcpy(output.data(), source, output.size());

        if (mappedHere)
        {
            Unmap();
        }

        return true;
    }
}
