#pragma once

#include <Katz/Render/VulkanBuffer.hpp>

#include <string>

namespace Katz::Render
{
    struct VulkanImageDesc final
    {
        VkExtent3D extent{1U, 1U, 1U};
        VkFormat format{VK_FORMAT_R8G8B8A8_UNORM};
        VkImageUsageFlags usage{
            VK_IMAGE_USAGE_TRANSFER_DST_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT
        };
        VkImageAspectFlags aspect{VK_IMAGE_ASPECT_COLOR_BIT};
        VkImageTiling tiling{VK_IMAGE_TILING_OPTIMAL};

        VkMemoryPropertyFlags requiredMemoryProperties{
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
        };
        VkMemoryPropertyFlags preferredMemoryProperties{
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
        };
    };

    // Owns a 2D Vulkan image and its memory, or wraps an externally owned
    // image while owning only its image view. The VulkanContext must outlive
    // this object. The caller tracks image layouts and GPU usage.
    class VulkanImage final
    {
    public:
        VulkanImage() noexcept = default;
        ~VulkanImage();

        VulkanImage(const VulkanImage&) = delete;
        VulkanImage& operator=(const VulkanImage&) = delete;

        VulkanImage(VulkanImage&& other) noexcept;
        VulkanImage& operator=(VulkanImage&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const VulkanImageDesc& desc,
            std::string& error
        );

        // Wraps an image owned by another resource, such as a swapchain.
        // This object creates and owns the image view, but never destroys
        // the supplied VkImage or its memory.
        [[nodiscard]] bool InitializeExternal(
            VulkanContext& context,
            VkImage externalImage,
            const VulkanImageDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] bool IsCompatibleWith(
            const VulkanContext& context
        ) const noexcept;

        [[nodiscard]] VkImage GetHandle() const noexcept;
        [[nodiscard]] VkDeviceMemory GetMemory() const noexcept;
        [[nodiscard]] VkImageView GetView() const noexcept;

        [[nodiscard]] VkExtent3D GetExtent() const noexcept;
        [[nodiscard]] VkFormat GetFormat() const noexcept;
        [[nodiscard]] VkImageUsageFlags GetUsage() const noexcept;
        [[nodiscard]] VkImageAspectFlags GetAspect() const noexcept;

        // Records a supported image layout transition into an already
        // recording command buffer. The caller tracks oldLayout.
        [[nodiscard]] bool RecordLayoutTransition(
            VkCommandBuffer commandBuffer,
            VkImageLayout oldLayout,
            VkImageLayout newLayout,
            std::string& error
        ) const;

        // Records a tightly packed full-image copy from/to a compatible
        // transfer buffer. Only common uncompressed formats are supported.
        [[nodiscard]] bool RecordCopyFromBuffer(
            VkCommandBuffer commandBuffer,
            const VulkanBuffer& source,
            VkDeviceSize bufferOffset,
            std::string& error
        ) const;

        [[nodiscard]] bool RecordCopyToBuffer(
            VkCommandBuffer commandBuffer,
            const VulkanBuffer& destination,
            VkDeviceSize bufferOffset,
            std::string& error
        ) const;

    private:
        void MoveFrom(VulkanImage&& other) noexcept;

        [[nodiscard]] bool GetTightlyPackedByteSize(
            VkDeviceSize& size,
            std::string& error
        ) const;

        VulkanContext* m_context{nullptr};
        VkImage m_image{VK_NULL_HANDLE};
        VkDeviceMemory m_memory{VK_NULL_HANDLE};
        VkImageView m_view{VK_NULL_HANDLE};

        bool m_ownsImage{false};

        VulkanImageDesc m_desc{};
    };
}
