#include <Katz/Render/VulkanImage.hpp>

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] std::string ImageVkError(
            const char* operation,
            VkResult result
        )
        {
            return std::string(operation) +
                " failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }

        [[nodiscard]] bool SelectImageMemoryType(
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

        struct ImageTransitionInfo final
        {
            VkAccessFlags sourceAccess{0U};
            VkAccessFlags destinationAccess{0U};
            VkPipelineStageFlags sourceStage{0U};
            VkPipelineStageFlags destinationStage{0U};
        };

        [[nodiscard]] bool GetImageTransitionInfo(
            VkImageLayout oldLayout,
            VkImageLayout newLayout,
            ImageTransitionInfo& info
        ) noexcept
        {
            constexpr VkPipelineStageFlags shaderStages =
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

            if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
            {
                info = {
                    0U,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
                newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)
            {
                info = {
                    0U,
                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR &&
                newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)
            {
                info = {
                    0U,
                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
                newLayout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR)
            {
                info = {
                    0U,
                    0U,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
                newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL)
            {
                info = {
                    0U,
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
            {
                info = {
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_ACCESS_TRANSFER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
            {
                info = {
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    shaderStages
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
            {
                info = {
                    VK_ACCESS_TRANSFER_READ_BIT,
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    shaderStages
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
            {
                info = {
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_TRANSFER_READ_BIT,
                    shaderStages,
                    VK_PIPELINE_STAGE_TRANSFER_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
            {
                info = {
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    shaderStages,
                    VK_PIPELINE_STAGE_TRANSFER_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
            {
                info = {
                    VK_ACCESS_TRANSFER_READ_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL)
            {
                info = {
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
            {
                info = {
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR)
            {
                info = {
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    0U,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
            {
                info = {
                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
            {
                info = {
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_TRANSFER_READ_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)
            {
                info = {
                    VK_ACCESS_TRANSFER_READ_BIT,
                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
            {
                info = {
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                    shaderStages
                };
                return true;
            }

            if (oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)
            {
                info = {
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    shaderStages,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
                };
                return true;
            }

            if (oldLayout ==
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL &&
                newLayout ==
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL)
            {
                info = {
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                    shaderStages
                };
                return true;
            }

            if (oldLayout ==
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL &&
                newLayout ==
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL)
            {
                info = {
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    shaderStages,
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT
                };
                return true;
            }

            return false;
        }
    }

    VulkanImage::~VulkanImage()
    {
        Shutdown();
    }

    VulkanImage::VulkanImage(VulkanImage&& other) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanImage& VulkanImage::operator=(VulkanImage&& other) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanImage::MoveFrom(VulkanImage&& other) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_image = std::exchange(other.m_image, VK_NULL_HANDLE);
        m_memory = std::exchange(other.m_memory, VK_NULL_HANDLE);
        m_view = std::exchange(other.m_view, VK_NULL_HANDLE);
        m_ownsImage = std::exchange(other.m_ownsImage, false);
        m_desc = other.m_desc;
        other.m_desc = {};
    }

    bool VulkanImage::InitializeExternal(
        VulkanContext& context,
        VkImage externalImage,
        const VulkanImageDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan image is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot wrap an image from an uninitialized Vulkan context.";
            return false;
        }

        if (externalImage == VK_NULL_HANDLE)
        {
            error = "Cannot wrap a null external Vulkan image.";
            return false;
        }

        if (desc.extent.width == 0U ||
            desc.extent.height == 0U ||
            desc.extent.depth != 1U)
        {
            error = "External Vulkan image dimensions must be nonzero and depth must be one.";
            return false;
        }

        if (desc.format == VK_FORMAT_UNDEFINED ||
            desc.usage == 0U ||
            desc.aspect == 0U)
        {
            error = "External Vulkan image format, usage, and aspect must be valid.";
            return false;
        }

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = externalImage;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = desc.format;
        viewInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.subresourceRange.aspectMask = desc.aspect;
        viewInfo.subresourceRange.baseMipLevel = 0U;
        viewInfo.subresourceRange.levelCount = 1U;
        viewInfo.subresourceRange.baseArrayLayer = 0U;
        viewInfo.subresourceRange.layerCount = 1U;

        VkImageView view = VK_NULL_HANDLE;
        const VkResult result = vkCreateImageView(
            context.GetDevice(),
            &viewInfo,
            nullptr,
            &view
        );

        if (result != VK_SUCCESS)
        {
            error = ImageVkError("vkCreateImageView(external image)", result);
            return false;
        }

        m_context = &context;
        m_image = externalImage;
        m_memory = VK_NULL_HANDLE;
        m_view = view;
        m_ownsImage = false;
        m_desc = desc;

        return true;
    }

    bool VulkanImage::Initialize(
        VulkanContext& context,
        const VulkanImageDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan image is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create an image from an uninitialized Vulkan context.";
            return false;
        }

        if (desc.extent.width == 0U ||
            desc.extent.height == 0U ||
            desc.extent.depth != 1U)
        {
            error = "Vulkan 2D image dimensions must be nonzero and depth must be one.";
            return false;
        }

        if (desc.format == VK_FORMAT_UNDEFINED ||
            desc.usage == 0U ||
            desc.aspect == 0U)
        {
            error = "Vulkan image format, usage, and aspect must be valid.";
            return false;
        }

        VkImageFormatProperties formatProperties{};
        const VkResult formatResult = vkGetPhysicalDeviceImageFormatProperties(
            context.GetPhysicalDevice(),
            desc.format,
            VK_IMAGE_TYPE_2D,
            desc.tiling,
            desc.usage,
            0U,
            &formatProperties
        );

        if (formatResult != VK_SUCCESS)
        {
            error = ImageVkError(
                "vkGetPhysicalDeviceImageFormatProperties",
                formatResult
            );
            return false;
        }

        if (desc.extent.width > formatProperties.maxExtent.width ||
            desc.extent.height > formatProperties.maxExtent.height ||
            formatProperties.maxMipLevels < 1U ||
            formatProperties.maxArrayLayers < 1U ||
            (formatProperties.sampleCounts & VK_SAMPLE_COUNT_1_BIT) == 0U)
        {
            error = "Requested Vulkan image dimensions or sample count are unsupported.";
            return false;
        }

        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = desc.format;
        imageInfo.extent = desc.extent;
        imageInfo.mipLevels = 1U;
        imageInfo.arrayLayers = 1U;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.tiling = desc.tiling;
        imageInfo.usage = desc.usage;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        VkImage image = VK_NULL_HANDLE;
        VkResult result = vkCreateImage(
            context.GetDevice(),
            &imageInfo,
            nullptr,
            &image
        );

        if (result != VK_SUCCESS)
        {
            error = ImageVkError("vkCreateImage", result);
            return false;
        }

        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(
            context.GetDevice(),
            image,
            &requirements
        );

        VkPhysicalDeviceMemoryProperties memoryProperties{};
        vkGetPhysicalDeviceMemoryProperties(
            context.GetPhysicalDevice(),
            &memoryProperties
        );

        std::uint32_t memoryTypeIndex = 0U;
        VkMemoryPropertyFlags selectedProperties = 0U;

        if (!SelectImageMemoryType(
            memoryProperties,
            requirements.memoryTypeBits,
            desc.requiredMemoryProperties,
            desc.preferredMemoryProperties,
            memoryTypeIndex,
            selectedProperties
        ))
        {
            vkDestroyImage(context.GetDevice(), image, nullptr);
            error = "No compatible Vulkan memory type satisfies the image memory requirements.";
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
            vkDestroyImage(context.GetDevice(), image, nullptr);
            error = ImageVkError("vkAllocateMemory(image)", result);
            return false;
        }

        result = vkBindImageMemory(
            context.GetDevice(),
            image,
            memory,
            0U
        );

        if (result != VK_SUCCESS)
        {
            vkFreeMemory(context.GetDevice(), memory, nullptr);
            vkDestroyImage(context.GetDevice(), image, nullptr);
            error = ImageVkError("vkBindImageMemory", result);
            return false;
        }

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = desc.format;
        viewInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.subresourceRange.aspectMask = desc.aspect;
        viewInfo.subresourceRange.baseMipLevel = 0U;
        viewInfo.subresourceRange.levelCount = 1U;
        viewInfo.subresourceRange.baseArrayLayer = 0U;
        viewInfo.subresourceRange.layerCount = 1U;

        VkImageView view = VK_NULL_HANDLE;
        result = vkCreateImageView(
            context.GetDevice(),
            &viewInfo,
            nullptr,
            &view
        );

        if (result != VK_SUCCESS)
        {
            vkFreeMemory(context.GetDevice(), memory, nullptr);
            vkDestroyImage(context.GetDevice(), image, nullptr);
            error = ImageVkError("vkCreateImageView", result);
            return false;
        }

        m_context = &context;
        m_image = image;
        m_memory = memory;
        m_view = view;
        m_ownsImage = true;
        m_desc = desc;

        (void)selectedProperties;
        return true;
    }

    void VulkanImage::Shutdown() noexcept
    {
        if (m_context != nullptr && m_context->IsInitialized())
        {
            const VkDevice device = m_context->GetDevice();

            if (m_view != VK_NULL_HANDLE)
            {
                vkDestroyImageView(device, m_view, nullptr);
            }

            if (m_ownsImage && m_image != VK_NULL_HANDLE)
            {
                vkDestroyImage(device, m_image, nullptr);
            }

            if (m_ownsImage && m_memory != VK_NULL_HANDLE)
            {
                vkFreeMemory(device, m_memory, nullptr);
            }
        }

        m_context = nullptr;
        m_image = VK_NULL_HANDLE;
        m_memory = VK_NULL_HANDLE;
        m_view = VK_NULL_HANDLE;
        m_ownsImage = false;
        m_desc = {};
    }

    bool VulkanImage::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_image != VK_NULL_HANDLE &&
            m_view != VK_NULL_HANDLE &&
            (!m_ownsImage || m_memory != VK_NULL_HANDLE);
    }

    bool VulkanImage::IsCompatibleWith(
        const VulkanContext& context
    ) const noexcept
    {
        return m_context == &context;
    }

    VkImage VulkanImage::GetHandle() const noexcept
    {
        return m_image;
    }

    VkDeviceMemory VulkanImage::GetMemory() const noexcept
    {
        return m_memory;
    }

    VkImageView VulkanImage::GetView() const noexcept
    {
        return m_view;
    }

    VkExtent3D VulkanImage::GetExtent() const noexcept
    {
        return m_desc.extent;
    }

    VkFormat VulkanImage::GetFormat() const noexcept
    {
        return m_desc.format;
    }

    VkImageUsageFlags VulkanImage::GetUsage() const noexcept
    {
        return m_desc.usage;
    }

    VkImageAspectFlags VulkanImage::GetAspect() const noexcept
    {
        return m_desc.aspect;
    }

    bool VulkanImage::RecordLayoutTransition(
        VkCommandBuffer commandBuffer,
        VkImageLayout oldLayout,
        VkImageLayout newLayout,
        std::string& error
    ) const
    {
        error.clear();

        if (!IsInitialized() || commandBuffer == VK_NULL_HANDLE)
        {
            error = "Image transition requires an initialized image and valid command buffer.";
            return false;
        }

        if (oldLayout == newLayout)
        {
            error = "Image transition old and new layouts must be different.";
            return false;
        }

        if ((oldLayout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR ||
             newLayout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) &&
            (m_context == nullptr || !m_context->SupportsPresentation()))
        {
            error = "Presentation image layouts require a presentation-capable Vulkan context.";
            return false;
        }

        ImageTransitionInfo transition{};

        if (!GetImageTransitionInfo(oldLayout, newLayout, transition))
        {
            error = "Requested Vulkan image layout transition is not supported by this helper.";
            return false;
        }

        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = transition.sourceAccess;
        barrier.dstAccessMask = transition.destinationAccess;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = m_image;
        barrier.subresourceRange.aspectMask = m_desc.aspect;
        barrier.subresourceRange.baseMipLevel = 0U;
        barrier.subresourceRange.levelCount = 1U;
        barrier.subresourceRange.baseArrayLayer = 0U;
        barrier.subresourceRange.layerCount = 1U;

        vkCmdPipelineBarrier(
            commandBuffer,
            transition.sourceStage,
            transition.destinationStage,
            0U,
            0U,
            nullptr,
            0U,
            nullptr,
            1U,
            &barrier
        );

        return true;
    }

    bool VulkanImage::GetTightlyPackedByteSize(
        VkDeviceSize& size,
        std::string& error
    ) const
    {
        error.clear();

        std::uint32_t bytesPerTexel = 0U;

        switch (m_desc.format)
        {
        case VK_FORMAT_R8_UNORM:
        case VK_FORMAT_R8_SRGB:
            bytesPerTexel = 1U;
            break;

        case VK_FORMAT_R8G8_UNORM:
        case VK_FORMAT_R8G8_SNORM:
        case VK_FORMAT_R16_UNORM:
        case VK_FORMAT_R16_SFLOAT:
        case VK_FORMAT_D16_UNORM:
            bytesPerTexel = 2U;
            break;

        case VK_FORMAT_R8G8B8_UNORM:
        case VK_FORMAT_B8G8R8_UNORM:
            bytesPerTexel = 3U;
            break;

        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
        case VK_FORMAT_B8G8R8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_SRGB:
        case VK_FORMAT_R16G16_UNORM:
        case VK_FORMAT_R16G16_SFLOAT:
        case VK_FORMAT_R32_SFLOAT:
        case VK_FORMAT_D32_SFLOAT:
        case VK_FORMAT_D24_UNORM_S8_UINT:
            bytesPerTexel = 4U;
            break;

        case VK_FORMAT_R16G16B16A16_UNORM:
        case VK_FORMAT_R16G16B16A16_SFLOAT:
        case VK_FORMAT_R32G32_SFLOAT:
        case VK_FORMAT_R32G32B32A32_SFLOAT:
        case VK_FORMAT_D32_SFLOAT_S8_UINT:
            bytesPerTexel = 8U;
            break;

        case VK_FORMAT_R32G32B32_SFLOAT:
            bytesPerTexel = 12U;
            break;

        default:
            error = "Tightly packed buffer copies do not support this Vulkan image format.";
            return false;
        }

        VkDeviceSize texelCount =
            static_cast<VkDeviceSize>(m_desc.extent.width);

        const VkDeviceSize height =
            static_cast<VkDeviceSize>(m_desc.extent.height);

        const VkDeviceSize depth =
            static_cast<VkDeviceSize>(m_desc.extent.depth);

        if (height > std::numeric_limits<VkDeviceSize>::max() / texelCount)
        {
            error = "Image texel count overflows VkDeviceSize.";
            return false;
        }

        texelCount *= height;

        if (depth > std::numeric_limits<VkDeviceSize>::max() / texelCount)
        {
            error = "Image texel count overflows VkDeviceSize.";
            return false;
        }

        texelCount *= depth;

        if (static_cast<VkDeviceSize>(bytesPerTexel) >
            std::numeric_limits<VkDeviceSize>::max() / texelCount)
        {
            error = "Image byte size overflows VkDeviceSize.";
            return false;
        }

        size = texelCount * static_cast<VkDeviceSize>(bytesPerTexel);
        return true;
    }

    bool VulkanImage::RecordCopyFromBuffer(
        VkCommandBuffer commandBuffer,
        const VulkanBuffer& source,
        VkDeviceSize bufferOffset,
        std::string& error
    ) const
    {
        error.clear();

        if (!IsInitialized() ||
            commandBuffer == VK_NULL_HANDLE ||
            !source.IsInitialized() ||
            !source.IsCompatibleWith(*m_context))
        {
            error = "Buffer-to-image copy requires compatible initialized resources and a valid command buffer.";
            return false;
        }

        if ((m_desc.usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) == 0U ||
            (source.GetUsage() & VK_BUFFER_USAGE_TRANSFER_SRC_BIT) == 0U)
        {
            error = "Buffer-to-image copy requires transfer-destination image and transfer-source buffer usage.";
            return false;
        }

        VkDeviceSize requiredSize = 0U;

        if (!GetTightlyPackedByteSize(requiredSize, error))
        {
            return false;
        }

        if ((bufferOffset % 4U) != 0U ||
            bufferOffset > source.GetSize() ||
            requiredSize > source.GetSize() - bufferOffset)
        {
            error = "Buffer-to-image copy source range is unaligned or too small.";
            return false;
        }

        VkBufferImageCopy region{};
        region.bufferOffset = bufferOffset;
        region.bufferRowLength = 0U;
        region.bufferImageHeight = 0U;
        region.imageSubresource.aspectMask = m_desc.aspect;
        region.imageSubresource.mipLevel = 0U;
        region.imageSubresource.baseArrayLayer = 0U;
        region.imageSubresource.layerCount = 1U;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = m_desc.extent;

        vkCmdCopyBufferToImage(
            commandBuffer,
            source.GetHandle(),
            m_image,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1U,
            &region
        );

        return true;
    }

    bool VulkanImage::RecordCopyToBuffer(
        VkCommandBuffer commandBuffer,
        const VulkanBuffer& destination,
        VkDeviceSize bufferOffset,
        std::string& error
    ) const
    {
        error.clear();

        if (!IsInitialized() ||
            commandBuffer == VK_NULL_HANDLE ||
            !destination.IsInitialized() ||
            !destination.IsCompatibleWith(*m_context))
        {
            error = "Image-to-buffer copy requires compatible initialized resources and a valid command buffer.";
            return false;
        }

        if ((m_desc.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) == 0U ||
            (destination.GetUsage() & VK_BUFFER_USAGE_TRANSFER_DST_BIT) == 0U)
        {
            error = "Image-to-buffer copy requires transfer-source image and transfer-destination buffer usage.";
            return false;
        }

        VkDeviceSize requiredSize = 0U;

        if (!GetTightlyPackedByteSize(requiredSize, error))
        {
            return false;
        }

        if ((bufferOffset % 4U) != 0U ||
            bufferOffset > destination.GetSize() ||
            requiredSize > destination.GetSize() - bufferOffset)
        {
            error = "Image-to-buffer copy destination range is unaligned or too small.";
            return false;
        }

        VkBufferImageCopy region{};
        region.bufferOffset = bufferOffset;
        region.bufferRowLength = 0U;
        region.bufferImageHeight = 0U;
        region.imageSubresource.aspectMask = m_desc.aspect;
        region.imageSubresource.mipLevel = 0U;
        region.imageSubresource.baseArrayLayer = 0U;
        region.imageSubresource.layerCount = 1U;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = m_desc.extent;

        vkCmdCopyImageToBuffer(
            commandBuffer,
            m_image,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            destination.GetHandle(),
            1U,
            &region
        );

        return true;
    }
}
