#include <Katz/Platform/Window.hpp>
#include <Katz/Render/VulkanRenderDevice.hpp>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>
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

    bool PresentClearFrame(
        Katz::Render::VulkanRenderDevice& device,
        const Katz::Render::ClearColorValue& color,
        std::string& error
    )
    {
        using namespace Katz::Render;

        if (!device.BeginFrame(error))
        {
            return false;
        }

        const RenderTargetHandle backbuffer =
            device.GetCurrentBackbufferRenderTarget();

        if (!backbuffer.IsValid())
        {
            error = "Windowed device did not expose an acquired backbuffer.";
            std::string ignored;
            (void)device.AbortFrame(ignored);
            return false;
        }

        if (!device.BindRenderTarget(backbuffer, error))
        {
            const std::string originalError = error;
            std::string abortError;
            (void)device.AbortFrame(abortError);
            error = originalError;

            if (!abortError.empty())
            {
                error += " Abort recovery: " + abortError;
            }

            return false;
        }

        if (!device.ClearColor(color, error))
        {
            const std::string originalError = error;
            std::string abortError;
            (void)device.AbortFrame(abortError);
            error = originalError;

            if (!abortError.empty())
            {
                error += " Abort recovery: " + abortError;
            }

            return false;
        }

        return device.EndFrame(error);
    }

    bool AbortAcquiredFrame(
        Katz::Render::VulkanRenderDevice& device,
        std::string& error
    )
    {
        using namespace Katz::Render;

        if (!device.BeginFrame(error))
        {
            return false;
        }

        const RenderTargetHandle backbuffer =
            device.GetCurrentBackbufferRenderTarget();

        if (!backbuffer.IsValid())
        {
            error = "Aborted frame did not receive a valid backbuffer.";
            std::string ignored;
            (void)device.AbortFrame(ignored);
            return false;
        }

        if (!device.BindRenderTarget(backbuffer, error))
        {
            const std::string originalError = error;
            std::string abortError;
            (void)device.AbortFrame(abortError);
            error = originalError;

            if (!abortError.empty())
            {
                error += " Abort recovery: " + abortError;
            }

            return false;
        }

        if (!device.ClearColor({0.2F, 0.3F, 0.4F, 1.0F}, error))
        {
            const std::string originalError = error;
            std::string abortError;
            (void)device.AbortFrame(abortError);
            error = originalError;

            if (!abortError.empty())
            {
                error += " Abort recovery: " + abortError;
            }

            return false;
        }

        return device.AbortFrame(error);
    }
}

int main()
{
    using namespace Katz::Render;
    using namespace Katz::Platform;

    std::string error;

    WindowDesc windowDesc{};
    windowDesc.title = "Katz Vulkan Presentation Integration Test";
    windowDesc.width = 640U;
    windowDesc.height = 480U;
    windowDesc.visible = true;

    auto window = Window::Create(windowDesc, error);

    if (!window.has_value())
    {
        std::cerr << "[SKIP] Could not create a GLFW window: "
                  << error << '\n';
        return 77;
    }

    VulkanRenderDevice device;

    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = "Katz Vulkan Presentation Tests";

    if (!device.InitializeForWindow(deviceDesc, *window, error))
    {
        std::cerr << "[FAIL] Windowed Vulkan device initialization failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        device.IsInitialized(),
        "Windowed Vulkan render device should be initialized."
    ))
    {
        return EXIT_FAILURE;
    }

    const VkExtent2D extent = device.GetSwapchainExtent();

    if (!Check(
        extent.width > 0U && extent.height > 0U,
        "Windowed render device should expose a nonzero swapchain extent."
    ))
    {
        return EXIT_FAILURE;
    }

    const ClearColorValue firstColor{0.12F, 0.18F, 0.28F, 1.0F};
    const ClearColorValue secondColor{0.65F, 0.20F, 0.12F, 1.0F};
    const ClearColorValue finalColor{0.10F, 0.55F, 0.30F, 1.0F};

    Window::PollEvents();

    if (!PresentClearFrame(device, firstColor, error))
    {
        std::cerr << "[FAIL] First frame presentation failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.IsFrameSuspended(),
        "A successfully presented windowed frame should not be suspended."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] First acquired frame was cleared and presented.\n";

    Window::PollEvents();

    if (!PresentClearFrame(device, secondColor, error))
    {
        std::cerr << "[FAIL] Second frame presentation failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Reused swapchain images were presented successfully.\n";

    Window::PollEvents();

    if (!AbortAcquiredFrame(device, error))
    {
        std::cerr << "[FAIL] Acquired frame abort failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Aborted frame released its acquired image.\n";

    Window::PollEvents();

    if (!PresentClearFrame(device, finalColor, error))
    {
        std::cerr << "[FAIL] Presentation after abort failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Rendering and presentation recovered after abort.\n";

    // Resize the native window and wait for GLFW to report its new
    // framebuffer dimensions before attempting another frame.
    const WindowExtent originalFramebufferExtent =
        window->GetFramebufferSize();

    window->SetSize(800U, 600U);

    WindowExtent resizedFramebufferExtent{};

    for (int attempt = 0; attempt < 150; ++attempt)
    {
        Window::PollEvents();
        resizedFramebufferExtent = window->GetFramebufferSize();

        if (resizedFramebufferExtent.width > 0 &&
            resizedFramebufferExtent.height > 0 &&
            (resizedFramebufferExtent.width != originalFramebufferExtent.width ||
             resizedFramebufferExtent.height != originalFramebufferExtent.height))
        {
            break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    if (!Check(
        resizedFramebufferExtent.width > 0 &&
        resizedFramebufferExtent.height > 0 &&
        (resizedFramebufferExtent.width != originalFramebufferExtent.width ||
         resizedFramebufferExtent.height != originalFramebufferExtent.height),
        "Window framebuffer should change after requesting a resize."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] GLFW reported the resized framebuffer dimensions.\n";

    // An acquire can still report OUT_OF_DATE if the surface changes again
    // while the swapchain is being replaced. In that case the next attempt
    // performs another recreation before acquiring an image.
    const ClearColorValue resizedColor{0.25F, 0.35F, 0.70F, 1.0F};
    bool resizedFramePresented = false;

    for (int attempt = 0; attempt < 3; ++attempt)
    {
        error.clear();

        if (PresentClearFrame(device, resizedColor, error))
        {
            resizedFramePresented = true;
            break;
        }

        if (error.find("out of date during image acquisition") ==
            std::string::npos)
        {
            break;
        }
    }

    if (!Check(
        resizedFramePresented,
        "A frame should render and present after swapchain recreation."
    ))
    {
        std::cerr << "[FAIL] Resize presentation error: " << error << '\n';
        return EXIT_FAILURE;
    }

    const VkExtent2D resizedSwapchainExtent = device.GetSwapchainExtent();

    if (!Check(
        resizedSwapchainExtent.width > 0U &&
        resizedSwapchainExtent.height > 0U &&
        (resizedSwapchainExtent.width != extent.width ||
         resizedSwapchainExtent.height != extent.height),
        "Swapchain extent should change after resizing the window."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.IsFrameSuspended(),
        "Rendering should resume without suspension after swapchain recreation."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Swapchain was recreated at the resized extent ("
              << resizedSwapchainExtent.width << " x "
              << resizedSwapchainExtent.height << ").\n";

    // Exercise real minimize/restore behavior. Some window systems,
    // including Wayland configurations, do not support programmatic
    // iconification. In that case, skip only the suspended-frame assertion.
    window->Iconify();

    bool minimizeObserved = false;

    for (int attempt = 0; attempt < 150; ++attempt)
    {
        Window::PollEvents();

        const WindowExtent framebuffer =
            window->GetFramebufferSize();

        if (window->IsIconified() &&
            (framebuffer.width <= 0 || framebuffer.height <= 0))
        {
            minimizeObserved = true;
            break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    if (minimizeObserved)
    {
        error.clear();

        const bool beganWhileMinimized = device.BeginFrame(error);

        if (!Check(
            !beganWhileMinimized &&
            device.IsFrameSuspended() &&
            error.empty(),
            "A minimized window should suspend rendering without a fatal error."
        ))
        {
            window->Restore();
            return EXIT_FAILURE;
        }

        std::cout << "[PASS] Minimized window suspended rendering cleanly.\n";
    }
    else
    {
        std::cout
            << "[SKIP] Window system did not expose a zero-sized minimized "
               "framebuffer; suspension assertion skipped.\n";
    }

    // Always restore, including when iconification was unsupported.
    window->Restore();

    bool restoreObserved = false;

    for (int attempt = 0; attempt < 150; ++attempt)
    {
        Window::PollEvents();

        const WindowExtent framebuffer =
            window->GetFramebufferSize();

        if (!window->IsIconified() &&
            framebuffer.width > 0 &&
            framebuffer.height > 0)
        {
            restoreObserved = true;
            break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    if (!Check(
        restoreObserved,
        "Window should return to a non-iconified, nonzero framebuffer state."
    ))
    {
        return EXIT_FAILURE;
    }

    const ClearColorValue restoredColor{0.35F, 0.25F, 0.65F, 1.0F};

    if (!PresentClearFrame(device, restoredColor, error))
    {
        std::cerr << "[FAIL] Rendering after window restoration failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.IsFrameSuspended(),
        "Renderer should leave suspension after the window is restored."
    ))
    {
        return EXIT_FAILURE;
    }

    const VkExtent2D restoredExtent = device.GetSwapchainExtent();

    if (!Check(
        restoredExtent.width > 0U && restoredExtent.height > 0U,
        "Restored window should have a valid swapchain extent."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Swapchain rendering recovered after window restoration.\n";

    if (!Check(
        device.FrameIndex() == 6U,
        "Device should have recorded six successful frame attempts."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Windowed Vulkan presentation integration completed.\n";

    return EXIT_SUCCESS;
}
