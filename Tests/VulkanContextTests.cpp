#include <Katz/Render/VulkanContext.hpp>

#include <cstdlib>
#include <iostream>
#include <string>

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
}

int main()
{
    using Katz::Render::VulkanContext;
    using Katz::Render::VulkanContextDesc;

    VulkanContext context;
    VulkanContextDesc desc;
    desc.applicationName = "Katz Vulkan Context Tests";
    desc.engineName = "Katz Engine";
    desc.apiVersion = VK_API_VERSION_1_2;
    desc.enableValidation = true;
    desc.requireValidation = false;
    desc.preferDiscreteGpu = true;

    std::string error;

    if (!Check(
        context.Initialize(desc, error),
        "Vulkan context initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        context.IsInitialized(),
        "Context should report initialized after creation."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        context.GetInstance() != VK_NULL_HANDLE &&
        context.GetPhysicalDevice() != VK_NULL_HANDLE &&
        context.GetDevice() != VK_NULL_HANDLE &&
        context.GetGraphicsQueue() != VK_NULL_HANDLE,
        "Vulkan instance, physical device, logical device and queue must exist."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        context.GetGraphicsQueueFamilyIndex() !=
            VulkanContext::InvalidQueueFamily,
        "Graphics queue family index must be valid."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto& properties = context.GetPhysicalDeviceProperties();

    if (!Check(
        properties.deviceName[0] != '\0',
        "Selected physical device must have a name."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        VK_VERSION_MAJOR(properties.apiVersion) >= 1,
        "Selected physical device must expose a valid Vulkan API version."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "Selected Vulkan device: "
              << properties.deviceName << '\n';
    std::cout << "Device API version: "
              << VK_VERSION_MAJOR(properties.apiVersion) << '.'
              << VK_VERSION_MINOR(properties.apiVersion) << '.'
              << VK_VERSION_PATCH(properties.apiVersion) << '\n';
    std::cout << "Graphics queue family: "
              << context.GetGraphicsQueueFamilyIndex() << '\n';
    std::cout << "Validation layer: "
              << (context.IsValidationEnabled() ? "enabled" : "unavailable")
              << '\n';

    if (!Check(
        !context.Initialize(desc, error),
        "Initializing an already initialized context must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        context.IsInitialized(),
        "A rejected second initialization must preserve the first context."
    ))
    {
        return EXIT_FAILURE;
    }

    context.Shutdown();

    if (!Check(
        !context.IsInitialized(),
        "Shutdown should reset the context."
    ))
    {
        return EXIT_FAILURE;
    }

    context.Shutdown();

    if (!Check(
        context.Initialize(desc, error),
        "Context should be reusable after shutdown."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    context.Shutdown();

    std::cout << "[PASS] Vulkan context initialization and lifecycle.\n";
    return EXIT_SUCCESS;
}
