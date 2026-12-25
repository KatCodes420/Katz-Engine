#pragma once

#include <Katz/Render/VulkanContext.hpp>

#include <cstddef>
#include <span>
#include <string>

namespace Katz::Render
{
    struct VulkanBufferDesc final
    {
        VkDeviceSize size{0U};
        VkBufferUsageFlags usage{0U};

        VkMemoryPropertyFlags requiredMemoryProperties{0U};
        VkMemoryPropertyFlags preferredMemoryProperties{0U};
    };

    // Owns a VkBuffer and its bound VkDeviceMemory allocation.
    // The VulkanContext must outlive this object.
    // Buffer instances are not internally synchronized.
    class VulkanBuffer final
    {
    public:
        VulkanBuffer() noexcept = default;
        ~VulkanBuffer();

        VulkanBuffer(const VulkanBuffer&) = delete;
        VulkanBuffer& operator=(const VulkanBuffer&) = delete;

        VulkanBuffer(VulkanBuffer&& other) noexcept;
        VulkanBuffer& operator=(VulkanBuffer&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const VulkanBufferDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsMapped() const noexcept;

        [[nodiscard]] VkBuffer GetHandle() const noexcept;
        [[nodiscard]] VkDeviceMemory GetMemory() const noexcept;

        [[nodiscard]] VkDeviceSize GetSize() const noexcept;
        [[nodiscard]] VkBufferUsageFlags GetUsage() const noexcept;
        [[nodiscard]] bool IsCompatibleWith(
            const VulkanContext& context
        ) const noexcept;
        [[nodiscard]] VkDeviceSize GetAllocationSize() const noexcept;

        [[nodiscard]] VkMemoryPropertyFlags GetMemoryProperties() const noexcept;

        [[nodiscard]] bool IsHostVisible() const noexcept;
        [[nodiscard]] bool IsHostCoherent() const noexcept;

        // Maps the entire allocation. The output pointer is assigned only
        // on success and remains valid until Unmap or Shutdown.
        // Only host-visible memory can be mapped.
        [[nodiscard]] bool Map(
            void*& mappedData,
            std::string& error
        );

        void Unmap() noexcept;

        // Writes and reads automatically map/unmap when necessary.
        // Non-coherent memory is flushed after writes and invalidated
        // before reads, with ranges aligned to nonCoherentAtomSize.
        [[nodiscard]] bool Write(
            VkDeviceSize offset,
            std::span<const std::byte> data,
            std::string& error
        );

        [[nodiscard]] bool Read(
            VkDeviceSize offset,
            std::span<std::byte> output,
            std::string& error
        );

    private:
        void MoveFrom(VulkanBuffer&& other) noexcept;

        [[nodiscard]] bool ValidateRange(
            VkDeviceSize offset,
            VkDeviceSize size,
            std::string& error
        ) const;

        [[nodiscard]] bool SynchronizeMappedRange(
            VkDeviceSize offset,
            VkDeviceSize size,
            bool flush,
            std::string& error
        ) const;

        VulkanContext* m_context{nullptr};

        VkBuffer m_buffer{VK_NULL_HANDLE};
        VkDeviceMemory m_memory{VK_NULL_HANDLE};

        VkDeviceSize m_size{0U};
        VkBufferUsageFlags m_usage{0U};
        VkDeviceSize m_allocationSize{0U};
        VkDeviceSize m_nonCoherentAtomSize{1U};

        VkMemoryPropertyFlags m_memoryProperties{0U};

        void* m_mappedData{nullptr};
    };
}
