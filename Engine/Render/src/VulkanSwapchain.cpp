#include <Katz/Render/VulkanSwapchain.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] std::string VkError(
            const char* operation,
            VkResult result
        )
        {
            return std::string(operation) +
                " failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }

        [[nodiscard]] bool SupportsFormat(
            const std::vector<VkSurfaceFormatKHR>& formats,
            VkFormat format,
            VkColorSpaceKHR colorSpace
        ) noexcept
        {
            return std::any_of(
                formats.begin(),
                formats.end(),
                [format, colorSpace](const VkSurfaceFormatKHR& candidate)
                {
                    return candidate.format == format &&
                        candidate.colorSpace == colorSpace;
                }
            );
        }

        [[nodiscard]] bool SelectSurfaceFormat(
            const std::vector<VkSurfaceFormatKHR>& available,
            VkSurfaceFormatKHR& selected
        ) noexcept
        {
            if (available.empty())
            {
                return false;
            }

            // VK_FORMAT_UNDEFINED means the surface permits the application
            // to choose a format while retaining the advertised color space.
            if (available.size() == 1U &&
                available.front().format == VK_FORMAT_UNDEFINED)
            {
                selected.format = VK_FORMAT_B8G8R8A8_UNORM;
                selected.colorSpace = available.front().colorSpace;
                return true;
            }

            constexpr std::array<VkFormat, 4U> preferredFormats{
                VK_FORMAT_B8G8R8A8_SRGB,
                VK_FORMAT_R8G8B8A8_SRGB,
                VK_FORMAT_B8G8R8A8_UNORM,
                VK_FORMAT_R8G8B8A8_UNORM
            };

            for (VkFormat format : preferredFormats)
            {
                if (SupportsFormat(
                    available,
                    format,
                    VK_COLOR_SPACE_SRGB_NONLINEAR_KHR
                ))
                {
                    selected = {
                        format,
                        VK_COLOR_SPACE_SRGB_NONLINEAR_KHR
                    };
                    return true;
                }
            }

            for (VkFormat format : preferredFormats)
            {
                const auto found = std::find_if(
                    available.begin(),
                    available.end(),
                    [format](const VkSurfaceFormatKHR& candidate)
                    {
                        return candidate.format == format;
                    }
                );

                if (found != available.end())
                {
                    selected = *found;
                    return true;
                }
            }

            return false;
        }

        [[nodiscard]] bool SelectCompositeAlpha(
            VkCompositeAlphaFlagsKHR supported,
            VkCompositeAlphaFlagBitsKHR& selected
        ) noexcept
        {
            constexpr std::array<VkCompositeAlphaFlagBitsKHR, 4U> choices{
                VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
                VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
                VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
            };

            for (VkCompositeAlphaFlagBitsKHR choice : choices)
            {
                if ((supported &
                    static_cast<VkCompositeAlphaFlagsKHR>(choice)) != 0U)
                {
                    selected = choice;
                    return true;
                }
            }

            return false;
        }
    }

    VulkanSwapchain::~VulkanSwapchain()
    {
        Shutdown();
    }

    bool VulkanSwapchain::Initialize(
        VulkanContext& context,
        VkExtent2D requestedExtent,
        std::string& error
    )
    {
        error.clear();

        if (m_swapchain != VK_NULL_HANDLE)
        {
            error = "Vulkan swapchain is already initialized.";
            return false;
        }

        if (!context.IsInitialized() || !context.SupportsPresentation())
        {
            error = "Vulkan swapchain requires an initialized presentation-capable context.";
            return false;
        }

        if (requestedExtent.width == 0U || requestedExtent.height == 0U)
        {
            error = "Vulkan swapchain requested extent must be nonzero.";
            return false;
        }

        VkSurfaceCapabilitiesKHR capabilities{};

        VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
            context.GetPhysicalDevice(),
            context.GetSurface(),
            &capabilities
        );

        if (result != VK_SUCCESS)
        {
            error = VkError(
                "vkGetPhysicalDeviceSurfaceCapabilitiesKHR",
                result
            );
            return false;
        }

        if ((capabilities.supportedUsageFlags &
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0U)
        {
            error = "Window surface does not support color-attachment swapchain images.";
            return false;
        }

        std::uint32_t formatCount = 0U;

        result = vkGetPhysicalDeviceSurfaceFormatsKHR(
            context.GetPhysicalDevice(),
            context.GetSurface(),
            &formatCount,
            nullptr
        );

        if (result != VK_SUCCESS || formatCount == 0U)
        {
            error = result == VK_SUCCESS
                ? "Window surface exposes no swapchain image formats."
                : VkError("vkGetPhysicalDeviceSurfaceFormatsKHR", result);
            return false;
        }

        std::vector<VkSurfaceFormatKHR> availableFormats(formatCount);

        result = vkGetPhysicalDeviceSurfaceFormatsKHR(
            context.GetPhysicalDevice(),
            context.GetSurface(),
            &formatCount,
            availableFormats.data()
        );

        if (result != VK_SUCCESS)
        {
            error = VkError("vkGetPhysicalDeviceSurfaceFormatsKHR", result);
            return false;
        }

        availableFormats.resize(formatCount);

        VkSurfaceFormatKHR surfaceFormat{};

        if (!SelectSurfaceFormat(availableFormats, surfaceFormat))
        {
            error = "Window surface has no supported 8-bit RGBA/BGRA swapchain format.";
            return false;
        }

        std::uint32_t presentModeCount = 0U;

        result = vkGetPhysicalDeviceSurfacePresentModesKHR(
            context.GetPhysicalDevice(),
            context.GetSurface(),
            &presentModeCount,
            nullptr
        );

        if (result != VK_SUCCESS || presentModeCount == 0U)
        {
            error = result == VK_SUCCESS
                ? "Window surface exposes no presentation modes."
                : VkError(
                    "vkGetPhysicalDeviceSurfacePresentModesKHR",
                    result
                );
            return false;
        }

        std::vector<VkPresentModeKHR> presentModes(presentModeCount);

        result = vkGetPhysicalDeviceSurfacePresentModesKHR(
            context.GetPhysicalDevice(),
            context.GetSurface(),
            &presentModeCount,
            presentModes.data()
        );

        if (result != VK_SUCCESS)
        {
            error = VkError(
                "vkGetPhysicalDeviceSurfacePresentModesKHR",
                result
            );
            return false;
        }

        presentModes.resize(presentModeCount);

        // FIFO is guaranteed by Vulkan. MAILBOX is preferred when available.
        VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;

        if (std::find(
            presentModes.begin(),
            presentModes.end(),
            VK_PRESENT_MODE_MAILBOX_KHR
        ) != presentModes.end())
        {
            presentMode = VK_PRESENT_MODE_MAILBOX_KHR;
        }

        VkExtent2D extent{};

        if (capabilities.currentExtent.width !=
            std::numeric_limits<std::uint32_t>::max())
        {
            extent = capabilities.currentExtent;
        }
        else
        {
            extent.width = std::clamp(
                requestedExtent.width,
                capabilities.minImageExtent.width,
                capabilities.maxImageExtent.width
            );

            extent.height = std::clamp(
                requestedExtent.height,
                capabilities.minImageExtent.height,
                capabilities.maxImageExtent.height
            );
        }

        if (extent.width == 0U || extent.height == 0U)
        {
            error = "Window surface currently has a zero-sized swapchain extent.";
            return false;
        }

        std::uint32_t imageCount = capabilities.minImageCount;

        if (imageCount < std::numeric_limits<std::uint32_t>::max())
        {
            ++imageCount;
        }

        if (capabilities.maxImageCount != 0U &&
            imageCount > capabilities.maxImageCount)
        {
            imageCount = capabilities.maxImageCount;
        }

        if (imageCount < capabilities.minImageCount)
        {
            error = "Could not choose a valid swapchain image count.";
            return false;
        }

        VkCompositeAlphaFlagBitsKHR compositeAlpha{};

        if (!SelectCompositeAlpha(
            capabilities.supportedCompositeAlpha,
            compositeAlpha
        ))
        {
            error = "Window surface exposes no supported composite-alpha mode.";
            return false;
        }

        const std::uint32_t graphicsFamily =
            context.GetGraphicsQueueFamilyIndex();
        const std::uint32_t presentFamily =
            context.GetPresentQueueFamilyIndex();

        if (graphicsFamily == VulkanContext::InvalidQueueFamily ||
            presentFamily == VulkanContext::InvalidQueueFamily)
        {
            error = "Vulkan context has invalid graphics or presentation queue families.";
            return false;
        }

        const std::array<std::uint32_t, 2U> queueFamilies{
            graphicsFamily,
            presentFamily
        };

        VkSwapchainCreateInfoKHR createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createInfo.surface = context.GetSurface();
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = surfaceFormat.format;
        createInfo.imageColorSpace = surfaceFormat.colorSpace;
        createInfo.imageExtent = extent;
        createInfo.imageArrayLayers = 1U;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        createInfo.preTransform = capabilities.currentTransform;
        createInfo.compositeAlpha = compositeAlpha;
        createInfo.presentMode = presentMode;
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = VK_NULL_HANDLE;

        if (graphicsFamily != presentFamily)
        {
            createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            createInfo.queueFamilyIndexCount = 2U;
            createInfo.pQueueFamilyIndices = queueFamilies.data();
        }
        else
        {
            createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }

        VkSwapchainKHR swapchain = VK_NULL_HANDLE;

        result = vkCreateSwapchainKHR(
            context.GetDevice(),
            &createInfo,
            nullptr,
            &swapchain
        );

        if (result != VK_SUCCESS)
        {
            error = VkError("vkCreateSwapchainKHR", result);
            return false;
        }

        std::uint32_t actualImageCount = 0U;

        result = vkGetSwapchainImagesKHR(
            context.GetDevice(),
            swapchain,
            &actualImageCount,
            nullptr
        );

        if (result != VK_SUCCESS || actualImageCount == 0U)
        {
            vkDestroySwapchainKHR(context.GetDevice(), swapchain, nullptr);
            error = result == VK_SUCCESS
                ? "Vulkan created a swapchain without images."
                : VkError("vkGetSwapchainImagesKHR", result);
            return false;
        }

        std::vector<VkImage> images;

        try
        {
            images.resize(actualImageCount);
        }
        catch (...)
        {
            vkDestroySwapchainKHR(context.GetDevice(), swapchain, nullptr);
            error = "Could not allocate storage for swapchain images.";
            return false;
        }

        result = vkGetSwapchainImagesKHR(
            context.GetDevice(),
            swapchain,
            &actualImageCount,
            images.data()
        );

        if (result != VK_SUCCESS)
        {
            vkDestroySwapchainKHR(context.GetDevice(), swapchain, nullptr);
            error = VkError("vkGetSwapchainImagesKHR", result);
            return false;
        }

        images.resize(actualImageCount);

        m_context = &context;
        m_swapchain = swapchain;
        m_images = std::move(images);
        m_format = surfaceFormat.format;
        m_colorSpace = surfaceFormat.colorSpace;
        m_presentMode = presentMode;
        m_extent = extent;

        return true;
    }

    void VulkanSwapchain::Shutdown() noexcept
    {
        m_images.clear();

        if (m_context != nullptr &&
            m_swapchain != VK_NULL_HANDLE &&
            m_context->IsInitialized())
        {
            vkDestroySwapchainKHR(
                m_context->GetDevice(),
                m_swapchain,
                nullptr
            );
        }

        m_context = nullptr;
        m_swapchain = VK_NULL_HANDLE;
        m_format = VK_FORMAT_UNDEFINED;
        m_colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        m_presentMode = VK_PRESENT_MODE_FIFO_KHR;
        m_extent = {};
    }

    bool VulkanSwapchain::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_swapchain != VK_NULL_HANDLE &&
            !m_images.empty();
    }

    VkSwapchainKHR VulkanSwapchain::GetHandle() const noexcept
    {
        return m_swapchain;
    }

    VkFormat VulkanSwapchain::GetFormat() const noexcept
    {
        return m_format;
    }

    VkColorSpaceKHR VulkanSwapchain::GetColorSpace() const noexcept
    {
        return m_colorSpace;
    }

    VkPresentModeKHR VulkanSwapchain::GetPresentMode() const noexcept
    {
        return m_presentMode;
    }

    VkExtent2D VulkanSwapchain::GetExtent() const noexcept
    {
        return m_extent;
    }

    const std::vector<VkImage>& VulkanSwapchain::GetImages() const noexcept
    {
        return m_images;
    }

    std::uint32_t VulkanSwapchain::GetImageCount() const noexcept
    {
        return static_cast<std::uint32_t>(m_images.size());
    }
}
