#include <Katz/Core/Clock.hpp>
#include <Katz/Core/Engine.hpp>
#include <Katz/Core/Log.hpp>
#include <Katz/Core/Version.hpp>

#include <Katz/Platform/Directories.hpp>
#include <Katz/Platform/SystemInfo.hpp>
#include <Katz/Platform/Window.hpp>

#if defined(KATZ_RUNTIME_HAS_VULKAN)
#include <Katz/Render/VulkanRenderDevice.hpp>
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

int main()
{
    using namespace Katz;

    const Core::Version version = Core::kEngineVersion;

    Core::LogInfo("Starting Katz Engine.");

    Core::LogInfo(
        "Version: "
        + std::to_string(version.major) + "."
        + std::to_string(version.minor) + "."
        + std::to_string(version.patch)
    );

    Core::EngineConfig config;
    config.applicationName = "Katz Engine";
    config.minimumLogLevel = Core::LogLevel::Debug;

    Core::Engine engine;

    if (!engine.Initialize(config))
    {
        Core::LogCritical("Engine initialization failed.");
        return EXIT_FAILURE;
    }

    const Platform::SystemInfo system = Platform::GetSystemInfo();

    Core::LogInfo(
        "Operating system: "
        + std::string(
            Platform::GetOperatingSystemName(system.operatingSystem)
        )
    );

    Core::LogInfo(
        "Architecture: "
        + std::string(
            Platform::GetArchitectureName(system.architecture)
        )
    );

    Core::LogInfo(
        "Logical processors: "
        + std::to_string(system.logicalCpuCount)
    );

    Core::LogInfo(
        "Pointer size: "
        + std::to_string(system.pointerSizeBytes * 8U)
        + " bits"
    );

    Core::LogInfo(
        "Endianness: "
        + std::string(
            Platform::GetEndiannessName(system.endianness)
        )
    );

    const auto directories =
        Platform::GetPlatformDirectories(config.applicationName);

    Core::LogInfo(
        "Configuration directory: " + directories.config.string()
    );

    Core::LogInfo(
        "Data directory: " + directories.data.string()
    );

    Core::LogInfo(
        "Cache directory: " + directories.cache.string()
    );

    Core::Clock startupClock;

    Core::LogDebug("Katz Engine platform foundation initialized.");

    Core::LogDebug(
        "Startup elapsed time: "
        + std::to_string(startupClock.ElapsedMilliseconds())
        + " ms"
    );

#if !defined(KATZ_RUNTIME_HAS_VULKAN)

    Core::LogCritical(
        "The interactive runtime requires a build with KATZ_ENABLE_VULKAN=ON."
    );

    engine.Shutdown();
    return EXIT_FAILURE;

#else

    Platform::WindowDesc windowDesc{};
    windowDesc.title = "Katz Engine";
    windowDesc.width = 1280U;
    windowDesc.height = 720U;
    windowDesc.resizable = true;
    windowDesc.visible = true;

    std::string windowError;
    auto window = Platform::Window::Create(windowDesc, windowError);

    if (!window.has_value())
    {
        Core::LogError("Window creation failed: " + windowError);
        engine.Shutdown();
        return EXIT_FAILURE;
    }

    Render::VulkanRenderDevice renderDevice;

    Render::RenderDeviceDesc renderDesc{};
    renderDesc.applicationName = config.applicationName;

    std::string renderError;

    if (!renderDevice.InitializeForWindow(
        renderDesc,
        *window,
        renderError
    ))
    {
        Core::LogError(
            "Windowed Vulkan renderer initialization failed: "
            + renderError
        );

        renderDevice.Shutdown();
        window.reset();
        engine.Shutdown();
        return EXIT_FAILURE;
    }

    Core::LogInfo("Windowed Vulkan renderer initialized.");
    Core::LogInfo("Press Escape or close the window to exit.");

    Core::Clock frameClock;
    double elapsedSeconds = 0.0;
    std::uint64_t presentedFrames = 0U;
    int exitCode = EXIT_SUCCESS;

    while (!window->ShouldClose())
    {
        Platform::Window::PollEvents();

        if (window->IsKeyDown(Platform::KeyCode::Escape))
        {
            window->RequestClose();
            continue;
        }

        if (window->ShouldClose())
        {
            break;
        }

        // Clamp unusually large time steps, such as after restoring a
        // minimized window, so visual updates remain stable.
        const double deltaSeconds =
            std::clamp(frameClock.Tick(), 0.0, 0.1);

        elapsedSeconds += deltaSeconds;

        if (!renderDevice.BeginFrame(renderError))
        {
            if (renderDevice.IsFrameSuspended())
            {
                // A minimized or temporarily unavailable surface is not
                // a fatal error. Sleep until events arrive or time expires.
                Platform::Window::WaitEventsTimeout(0.05);
                continue;
            }

            Core::LogError(
                "Beginning render frame failed: " + renderError
            );

            exitCode = EXIT_FAILURE;
            break;
        }

        const Render::RenderTargetHandle backbuffer =
            renderDevice.GetCurrentBackbufferRenderTarget();

        if (!backbuffer.IsValid())
        {
            renderError = "No valid swapchain backbuffer was acquired.";

            std::string abortError;
            (void)renderDevice.AbortFrame(abortError);

            Core::LogError(renderError);
            if (!abortError.empty())
            {
                Core::LogError("Frame abort failed: " + abortError);
            }

            exitCode = EXIT_FAILURE;
            break;
        }

        if (!renderDevice.BindRenderTarget(backbuffer, renderError))
        {
            const std::string operationError = renderError;
            std::string abortError;
            (void)renderDevice.AbortFrame(abortError);

            Core::LogError(
                "Binding the window backbuffer failed: " + operationError
            );

            if (!abortError.empty())
            {
                Core::LogError("Frame abort failed: " + abortError);
            }

            exitCode = EXIT_FAILURE;
            break;
        }

        // Animate a subtle background using the frame delta time. This
        // provides immediate visual confirmation that the frame loop runs.
        const float pulse = static_cast<float>(
            0.5 + 0.5 * std::sin(elapsedSeconds * 0.65)
        );

        const Render::ClearColorValue clearColor{
            0.025F + 0.035F * pulse,
            0.040F + 0.025F * (1.0F - pulse),
            0.075F + 0.050F * (1.0F - pulse),
            1.0F
        };

        if (!renderDevice.ClearColor(clearColor, renderError))
        {
            const std::string operationError = renderError;
            std::string abortError;
            (void)renderDevice.AbortFrame(abortError);

            Core::LogError(
                "Clearing the window backbuffer failed: " + operationError
            );

            if (!abortError.empty())
            {
                Core::LogError("Frame abort failed: " + abortError);
            }

            exitCode = EXIT_FAILURE;
            break;
        }

        if (!renderDevice.EndFrame(renderError))
        {
            Core::LogError(
                "Submitting or presenting the render frame failed: "
                + renderError
            );

            exitCode = EXIT_FAILURE;
            break;
        }

        ++presentedFrames;
    }

    // The device borrows the window, so shut it down before destroying
    // the GLFW window and its Vulkan surface.
    renderDevice.Shutdown();
    window.reset();

    Core::LogInfo(
        "Runtime stopped after presenting "
        + std::to_string(presentedFrames)
        + " frames."
    );

    engine.Shutdown();

    return exitCode;

#endif
}
