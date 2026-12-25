#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <limits>
#include <string>
#include <span>
#include <mutex>
#include <functional>
#include <vector>

namespace Katz::Render
{
    using VulkanSurfaceCreateCallback =
        std::function<VkResult(VkInstance, VkSurfaceKHR*)>;

    struct VulkanContextDesc final
    {
        std::string applicationName{"Katz Engine"};
        std::string engineName{"Katz Engine"};

        std::uint32_t applicationVersion{VK_MAKE_API_VERSION(0, 0, 1, 0)};
        std::uint32_t engineVersion{VK_MAKE_API_VERSION(0, 0, 1, 0)};
        std::uint32_t apiVersion{VK_API_VERSION_1_2};

        bool enableValidation{true};
        bool requireValidation{false};
        bool preferDiscreteGpu{true};

        // Optional window-system integration. Required extensions must
        // include VK_KHR_surface and the platform extension supplied by
        // the window system (for example, GLFW).
        std::vector<std::string> requiredInstanceExtensions;
        VulkanSurfaceCreateCallback createSurface{};
    };

    // Owns the Vulkan instance, optional window surface, selected physical
    // device, logical device, and graphics/presentation queues.
    class VulkanContext final
    {
    public:
        static constexpr std::uint32_t InvalidQueueFamily =
            std::numeric_limits<std::uint32_t>::max();

        VulkanContext() noexcept = default;
        ~VulkanContext();

        VulkanContext(const VulkanContext&) = delete;
        VulkanContext& operator=(const VulkanContext&) = delete;

        VulkanContext(VulkanContext&& other) noexcept;
        VulkanContext& operator=(VulkanContext&& other) noexcept;

        [[nodiscard]] bool Initialize(
            const VulkanContextDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsValidationEnabled() const noexcept;
        [[nodiscard]] bool IsFillModeNonSolidEnabled() const noexcept;

        [[nodiscard]] VkInstance GetInstance() const noexcept;
        [[nodiscard]] VkPhysicalDevice GetPhysicalDevice() const noexcept;
        [[nodiscard]] VkDevice GetDevice() const noexcept;
        [[nodiscard]] VkQueue GetGraphicsQueue() const noexcept;
        [[nodiscard]] VkQueue GetPresentQueue() const noexcept;
        [[nodiscard]] VkSurfaceKHR GetSurface() const noexcept;
        [[nodiscard]] bool SupportsPresentation() const noexcept;

        [[nodiscard]] std::uint32_t GetGraphicsQueueFamilyIndex() const noexcept;
        [[nodiscard]] std::uint32_t GetPresentQueueFamilyIndex() const noexcept;

        [[nodiscard]] const VkPhysicalDeviceProperties&
        GetPhysicalDeviceProperties() const noexcept;

        // Serializes queue access performed through this context.
        [[nodiscard]] bool Submit(
            std::span<const VkCommandBuffer> commandBuffers,
            std::span<const VkSemaphore> waitSemaphores,
            std::span<const VkPipelineStageFlags> waitStageMasks,
            std::span<const VkSemaphore> signalSemaphores,
            VkFence fence,
            std::string& error
        );

        [[nodiscard]] bool Present(
            const VkPresentInfoKHR& presentInfo,
            VkResult& presentResult,
            std::string& error
        );

        [[nodiscard]] bool WaitPresentQueueIdle(std::string& error);

        [[nodiscard]] bool WaitGraphicsQueueIdle(std::string& error);

    private:
        void MoveFrom(VulkanContext&& other) noexcept;

        VkInstance m_instance{VK_NULL_HANDLE};
        VkDebugUtilsMessengerEXT m_debugMessenger{VK_NULL_HANDLE};
        VkSurfaceKHR m_surface{VK_NULL_HANDLE};
        VkPhysicalDevice m_physicalDevice{VK_NULL_HANDLE};
        VkDevice m_device{VK_NULL_HANDLE};
        VkQueue m_graphicsQueue{VK_NULL_HANDLE};
        VkQueue m_presentQueue{VK_NULL_HANDLE};

        std::uint32_t m_graphicsQueueFamilyIndex{InvalidQueueFamily};
        std::uint32_t m_presentQueueFamilyIndex{InvalidQueueFamily};

        VkPhysicalDeviceProperties m_physicalDeviceProperties{};

        bool m_validationEnabled{false};
        bool m_fillModeNonSolidEnabled{false};
        std::mutex m_graphicsQueueMutex;
    };
}
