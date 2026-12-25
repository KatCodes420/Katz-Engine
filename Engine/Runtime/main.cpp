#include <Katz/Core/Clock.hpp>
#include <Katz/Core/Engine.hpp>
#include <Katz/Core/Log.hpp>
#include <Katz/Core/Version.hpp>
#include <Katz/Render/NullRenderDevice.hpp>

#include <Katz/Platform/Directories.hpp>
#include <Katz/Platform/SystemInfo.hpp>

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

    const Platform::SystemInfo system =
        Platform::GetSystemInfo();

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
    Core::LogInfo("Katz Engine is running.");

    Core::LogDebug(
        "Startup elapsed time: "
        + std::to_string(startupClock.ElapsedMilliseconds())
        + " ms"
    );

    // Initialize the rendering hardware abstraction layer.
    Render::NullRenderDevice renderDevice;

    Render::RenderDeviceDesc renderDesc;
    renderDesc.applicationName = config.applicationName;

    std::string renderError;

    if (!renderDevice.Initialize(renderDesc, renderError))
    {
        Core::LogError("Renderer initialization failed: " + renderError);
        engine.Shutdown();
        return EXIT_FAILURE;
    }

    Core::LogInfo("Null renderer initialized.");

    if (!renderDevice.BeginFrame(renderError))
    {
        if (renderDevice.IsFrameSuspended())
        {
            Core::LogInfo(
                "Initial render frame skipped because the rendering surface is suspended."
            );
            renderDevice.Shutdown();
            engine.Shutdown();
            return EXIT_SUCCESS;
        }

        Core::LogError("Render frame failed: " + renderError);
        renderDevice.Shutdown();
        engine.Shutdown();
        return EXIT_FAILURE;
    }

    if (!renderDevice.EndFrame(renderError))
    {
        Core::LogError("Render frame completion failed: " + renderError);
        renderDevice.Shutdown();
        engine.Shutdown();
        return EXIT_FAILURE;
    }

    Core::LogInfo(
        "First render frame completed: "
        + std::to_string(renderDevice.FrameIndex())
    );

    renderDevice.Shutdown();

    engine.Shutdown();

    return EXIT_SUCCESS;
}
