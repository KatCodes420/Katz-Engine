#include <Katz/Render/VulkanContext.hpp>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    bool Check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::cerr << "[FAIL] " << message << '\n';
            return false;
        }

        return true;
    }

    int Skip(const char* message)
    {
        std::cerr << "[SKIP] " << message << '\n';
        glfwTerminate();
        return 77;
    }
}

int main()
{
    using Katz::Render::VulkanContext;
    using Katz::Render::VulkanContextDesc;

    if (glfwInit() != GLFW_TRUE)
    {
        return Skip("GLFW could not initialize a display connection.");
    }

    if (glfwVulkanSupported() != GLFW_TRUE)
    {
        return Skip("GLFW reports that Vulkan is unavailable.");
    }

    std::uint32_t extensionCount = 0U;
    const char** requiredExtensions =
        glfwGetRequiredInstanceExtensions(&extensionCount);

    if (requiredExtensions == nullptr || extensionCount == 0U)
    {
        return Skip("GLFW returned no required Vulkan instance extensions.");
    }

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    GLFWwindow* window = glfwCreateWindow(
        640,
        480,
        "Katz Vulkan Surface Test",
        nullptr,
        nullptr
    );

    if (window == nullptr)
    {
        return Skip("GLFW could not create a Vulkan-compatible window.");
    }

    bool success = true;
    std::string error;

    {
        VulkanContext context;
        VulkanContextDesc desc{};
        desc.applicationName = "Katz Vulkan Surface Test";
        desc.engineName = "Katz Engine";

        for (std::uint32_t index = 0U;
             index < extensionCount;
             ++index)
        {
            desc.requiredInstanceExtensions.emplace_back(
                requiredExtensions[index]
            );
        }

        desc.createSurface =
            [window](VkInstance instance, VkSurfaceKHR* surface)
            {
                return glfwCreateWindowSurface(
                    instance,
                    window,
                    nullptr,
                    surface
                );
            };

        if (!context.Initialize(desc, error))
        {
            std::cerr
                << "[FAIL] Vulkan surface context initialization failed: "
                << error << '\n';
            success = false;
        }
        else
        {
            success = Check(
                context.IsInitialized(),
                "Surface-backed Vulkan context should be initialized."
            );

            success = Check(
                context.SupportsPresentation(),
                "Vulkan context should report presentation support."
            ) && success;

            success = Check(
                context.GetSurface() != VK_NULL_HANDLE,
                "Vulkan context should own a valid surface."
            ) && success;

            success = Check(
                context.GetGraphicsQueue() != VK_NULL_HANDLE,
                "Vulkan graphics queue should be available."
            ) && success;

            success = Check(
                context.GetPresentQueue() != VK_NULL_HANDLE,
                "Vulkan presentation queue should be available."
            ) && success;

            success = Check(
                context.GetGraphicsQueueFamilyIndex() !=
                    VulkanContext::InvalidQueueFamily &&
                context.GetPresentQueueFamilyIndex() !=
                    VulkanContext::InvalidQueueFamily,
                "Graphics and presentation queue family indices should be valid."
            ) && success;

            VkSurfaceCapabilitiesKHR capabilities{};

            const VkResult capabilitiesResult =
                vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
                    context.GetPhysicalDevice(),
                    context.GetSurface(),
                    &capabilities
                );

            success = Check(
                capabilitiesResult == VK_SUCCESS,
                "Vulkan should query surface capabilities."
            ) && success;

            if (capabilitiesResult == VK_SUCCESS)
            {
                success = Check(
                    capabilities.minImageCount > 0U,
                    "Surface should support at least one swapchain image."
                ) && success;
            }

            std::uint32_t formatCount = 0U;

            const VkResult formatResult =
                vkGetPhysicalDeviceSurfaceFormatsKHR(
                    context.GetPhysicalDevice(),
                    context.GetSurface(),
                    &formatCount,
                    nullptr
                );

            success = Check(
                formatResult == VK_SUCCESS && formatCount > 0U,
                "Surface should expose at least one supported image format."
            ) && success;
        }
    }

    // The VulkanContext must destroy its surface before the GLFW window.
    glfwDestroyWindow(window);
    glfwTerminate();

    if (!success)
    {
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] GLFW created a Vulkan surface with graphics and "
        << "presentation queue support.\n";

    return EXIT_SUCCESS;
}
