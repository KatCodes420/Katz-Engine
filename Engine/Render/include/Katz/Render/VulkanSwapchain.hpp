#pragma once

#include <Katz/Render/VulkanContext.hpp>

#include <vector>

namespace Katz::Render
{
    // Owns a Vulkan swapchain and the image handles returned by it.
    // The VulkanContext must outlive this object. Image views are owned
    // separately by VulkanTextureRegistry when images are registered.
    class VulkanSwapchain final
    {
    public:
        VulkanSwapchain() noexcept = default;
        ~VulkanSwapchain();

        VulkanSwapchain(const VulkanSwapchain&) = delete;
        VulkanSwapchain& operator=(const VulkanSwapchain&) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            VkExtent2D requestedExtent,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] VkSwapchainKHR GetHandle() const noexcept;
        [[nodiscard]] VkFormat GetFormat() const noexcept;
        [[nodiscard]] VkColorSpaceKHR GetColorSpace() const noexcept;
        [[nodiscard]] VkPresentModeKHR GetPresentMode() const noexcept;
        [[nodiscard]] VkExtent2D GetExtent() const noexcept;

        [[nodiscard]] const std::vector<VkImage>& GetImages() const noexcept;
        [[nodiscard]] std::uint32_t GetImageCount() const noexcept;

    private:
        VulkanContext* m_context{nullptr};
        VkSwapchainKHR m_swapchain{VK_NULL_HANDLE};

        std::vector<VkImage> m_images;

        VkFormat m_format{VK_FORMAT_UNDEFINED};
        VkColorSpaceKHR m_colorSpace{
            VK_COLOR_SPACE_SRGB_NONLINEAR_KHR
        };
        VkPresentModeKHR m_presentMode{VK_PRESENT_MODE_FIFO_KHR};
        VkExtent2D m_extent{};
    };
}
