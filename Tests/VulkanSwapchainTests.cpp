#include <Katz/Platform/Window.hpp>

#include <Katz/Render/VulkanContext.hpp>
#include <Katz/Render/VulkanSwapchain.hpp>
#include <Katz/Render/VulkanTextureRegistry.hpp>
#include <Katz/Render/VulkanRenderTargetRegistry.hpp>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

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
        return 77;
    }

    bool GetTextureFormat(
        VkFormat format,
        Katz::Render::TextureFormat& textureFormat
    )
    {
        using Katz::Render::TextureFormat;

        switch (format)
        {
        case VK_FORMAT_R8G8B8A8_UNORM:
            textureFormat = TextureFormat::RGBA8_UNorm;
            return true;

        case VK_FORMAT_B8G8R8A8_UNORM:
            textureFormat = TextureFormat::BGRA8_UNorm;
            return true;

        case VK_FORMAT_R8G8B8A8_SRGB:
            textureFormat = TextureFormat::RGBA8_SRGB;
            return true;

        case VK_FORMAT_B8G8R8A8_SRGB:
            textureFormat = TextureFormat::BGRA8_SRGB;
            return true;

        default:
            return false;
        }
    }
}

int main()
{
    using namespace Katz::Render;

    std::string error;

    Katz::Platform::WindowDesc windowDesc{};
    windowDesc.title = "Katz Vulkan Swapchain Test";
    windowDesc.width = 640U;
    windowDesc.height = 480U;
    windowDesc.visible = false;

    auto window = Katz::Platform::Window::Create(windowDesc, error);

    if (!window.has_value())
    {
        return Skip("GLFW could not create a window.");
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

    VulkanContext context;
    VulkanContextDesc contextDesc{};
    contextDesc.applicationName = "Katz Vulkan Swapchain Tests";
    contextDesc.engineName = "Katz Engine";

    for (std::uint32_t index = 0U; index < extensionCount; ++index)
    {
        contextDesc.requiredInstanceExtensions.emplace_back(
            requiredExtensions[index]
        );
    }

    GLFWwindow* nativeWindow = window->GetNativeHandle();

    contextDesc.createSurface =
        [nativeWindow](VkInstance instance, VkSurfaceKHR* surface)
        {
            return glfwCreateWindowSurface(
                instance,
                nativeWindow,
                nullptr,
                surface
            );
        };

    if (!Check(
        context.Initialize(contextDesc, error),
        "Surface-backed Vulkan context initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        context.SupportsPresentation(),
        "Context should support presentation."
    ))
    {
        return EXIT_FAILURE;
    }

    const Katz::Platform::WindowExtent framebufferExtent =
        window->GetFramebufferSize();

    if (framebufferExtent.width <= 0 || framebufferExtent.height <= 0)
    {
        return Skip("Window framebuffer has a zero-sized extent.");
    }

    VulkanSwapchain swapchain;

    if (!Check(
        swapchain.Initialize(
            context,
            VkExtent2D{
                static_cast<std::uint32_t>(framebufferExtent.width),
                static_cast<std::uint32_t>(framebufferExtent.height)
            },
            error
        ),
        "Vulkan swapchain creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        swapchain.IsInitialized() &&
        swapchain.GetHandle() != VK_NULL_HANDLE &&
        swapchain.GetImageCount() >= 2U &&
        swapchain.GetImages().size() == swapchain.GetImageCount() &&
        swapchain.GetFormat() != VK_FORMAT_UNDEFINED &&
        swapchain.GetExtent().width > 0U &&
        swapchain.GetExtent().height > 0U,
        "Swapchain should expose valid images, format, and extent."
    ))
    {
        return EXIT_FAILURE;
    }

    TextureFormat textureFormat{};

    if (!Check(
        GetTextureFormat(swapchain.GetFormat(), textureFormat),
        "Swapchain format should map to an engine texture format."
    ))
    {
        return EXIT_FAILURE;
    }

    // Declare the texture registry after the swapchain so its image views
    // are destroyed before the swapchain-owned images.
    VulkanTextureRegistry textures;

    if (!Check(
        textures.Initialize(context, 0U, 0U, error),
        "Texture registry initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Render targets are declared after textures and therefore shut down
    // before texture views.
    VulkanRenderTargetRegistry renderTargets;

    if (!Check(
        renderTargets.Initialize(context, textures, 0U, error),
        "Render target registry initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const VkExtent2D extent = swapchain.GetExtent();
    VulkanImageDesc imageDesc{};
    imageDesc.extent = {extent.width, extent.height, 1U};
    imageDesc.format = swapchain.GetFormat();
    imageDesc.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    imageDesc.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    for (VkImage image : swapchain.GetImages())
    {
        TextureDesc textureDesc{};
        textureDesc.width = extent.width;
        textureDesc.height = extent.height;
        textureDesc.format = textureFormat;

        const TextureCreateResult textureResult =
            textures.RegisterExternalTexture(
                textureDesc,
                image,
                imageDesc,
                VK_IMAGE_LAYOUT_UNDEFINED
            );

        if (!Check(
            textureResult.Succeeded(),
            "Swapchain image registration should create an image view."
        ))
        {
            std::cerr << textureResult.error << '\n';
            return EXIT_FAILURE;
        }

        RenderTargetDesc targetDesc{};
        targetDesc.colorAttachment = textureResult.handle;

        const RenderTargetCreateResult targetResult =
            renderTargets.CreateRenderTarget(
                targetDesc,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
            );

        if (!Check(
            targetResult.Succeeded(),
            "Swapchain image should create a presentation render target."
        ))
        {
            std::cerr << targetResult.error << '\n';
            return EXIT_FAILURE;
        }

        const VulkanRenderPass* renderPass =
            renderTargets.GetNativeRenderPass(targetResult.handle);

        if (!Check(
            renderPass != nullptr &&
            renderPass->IsInitialized() &&
            renderPass->GetColorFinalLayout() ==
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            "Swapchain render target should finish in presentation layout."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    std::cout
        << "[PASS] Swapchain created with "
        << swapchain.GetImageCount()
        << " images at "
        << swapchain.GetExtent().width
        << "x"
        << swapchain.GetExtent().height
        << ".\n";

    std::cout
        << "[PASS] All swapchain images were registered and received "
        << "presentation render targets.\n";

    return EXIT_SUCCESS;
}
