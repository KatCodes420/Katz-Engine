#include <Katz/Core/Clock.hpp>
#include <Katz/Core/Engine.hpp>
#include <Katz/Core/EngineConfig.hpp>
#include <Katz/Core/Log.hpp>
#include <Katz/Core/Version.hpp>

#include <Katz/Platform/Directories.hpp>
#include <Katz/Platform/SystemInfo.hpp>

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
    using Katz::Core::Clock;
    using Katz::Core::Engine;
    using Katz::Core::EngineConfig;
    using Katz::Core::LogLevel;

    // Engine version
    const auto version = Katz::Core::kEngineVersion;

    if (!Check(
        version.major == 0U &&
        version.minor == 1U &&
        version.patch == 0U,
        "Unexpected engine version."
    ))
        return EXIT_FAILURE;

    // Platform detection
    const auto system = Katz::Platform::GetSystemInfo();

    if (!Check(
        system.operatingSystem != Katz::Platform::OperatingSystem::Unknown,
        "Operating system detection failed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        system.logicalCpuCount >= 1U,
        "Logical CPU count must be at least one."
    ))
        return EXIT_FAILURE;

    if (!Check(
        system.pointerSizeBytes > 0U,
        "Pointer size must be greater than zero."
    ))
        return EXIT_FAILURE;

    if (!Check(
        system.endianness != Katz::Platform::Endianness::Unknown,
        "Endianness detection failed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        std::string(
            Katz::Platform::GetOperatingSystemName(system.operatingSystem)
        ) != "Unknown",
        "Operating system name should be available."
    ))
        return EXIT_FAILURE;

    // Platform directory resolution
    const auto directories =
        Katz::Platform::GetPlatformDirectories("Katz Engine");

    if (!Check(
        !directories.home.empty(),
        "Home directory should be resolved."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !directories.config.empty() &&
        !directories.data.empty() &&
        !directories.cache.empty(),
        "Application directories should be resolved."
    ))
        return EXIT_FAILURE;

    if (!Check(
        directories.config.filename().string() == "Katz Engine",
        "Configuration directory should use the application name."
    ))
        return EXIT_FAILURE;

    const auto unsafeDirectories =
        Katz::Platform::GetPlatformDirectories("../escape");

    const std::string safeName =
        unsafeDirectories.config.filename().string();

    if (!Check(
        safeName != ".." &&
        safeName.find('/') == std::string::npos &&
        safeName.find('\\') == std::string::npos,
        "Application directory name must not allow path traversal."
    ))
        return EXIT_FAILURE;

    // High-resolution clock
    Clock clock;

    if (!Check(
        clock.ElapsedSeconds() >= 0.0,
        "Elapsed seconds should not be negative."
    ))
        return EXIT_FAILURE;

    if (!Check(
        clock.ElapsedMilliseconds() >= 0.0,
        "Elapsed milliseconds should not be negative."
    ))
        return EXIT_FAILURE;

    clock.Reset();

    if (!Check(
        clock.ElapsedSeconds() >= 0.0,
        "Clock should remain valid after reset."
    ))
        return EXIT_FAILURE;

    const double frameDelta = clock.Tick();

    if (!Check(
        frameDelta >= 0.0 &&
        clock.DeltaSeconds() == frameDelta,
        "Clock Tick should expose a non-negative frame delta."
    ))
        return EXIT_FAILURE;

    clock.Reset();

    if (!Check(
        clock.DeltaSeconds() == 0.0,
        "Clock reset should clear the previous frame delta."
    ))
        return EXIT_FAILURE;

    // Logger filtering
    Katz::Core::SetLogLevel(LogLevel::Warning);

    if (!Check(
        !Katz::Core::IsLogLevelEnabled(LogLevel::Info),
        "Info should be filtered at Warning level."
    ))
        return EXIT_FAILURE;

    if (!Check(
        Katz::Core::IsLogLevelEnabled(LogLevel::Error),
        "Error should be enabled at Warning level."
    ))
        return EXIT_FAILURE;

    Katz::Core::SetLogLevel(LogLevel::Off);

    if (!Check(
        !Katz::Core::IsLogLevelEnabled(LogLevel::Critical),
        "Logging Off should disable all messages."
    ))
        return EXIT_FAILURE;

    Katz::Core::SetLogLevel(LogLevel::Info);

    // Invalid engine configuration
    Engine invalidEngine;
    EngineConfig invalidConfig;
    invalidConfig.applicationName.clear();

    if (!Check(
        !invalidEngine.Initialize(invalidConfig),
        "An empty application name should be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !invalidEngine.IsInitialized(),
        "Invalid configuration must not initialize the engine."
    ))
        return EXIT_FAILURE;

    // Normal engine lifecycle
    Engine engine;
    EngineConfig config;

    config.applicationName = "Katz Engine Tests";
    config.minimumLogLevel = LogLevel::Debug;

    if (!Check(
        !engine.IsInitialized(),
        "Engine should initially be uninitialized."
    ))
        return EXIT_FAILURE;

    if (!Check(
        engine.Initialize(config),
        "Valid configuration should initialize the engine."
    ))
        return EXIT_FAILURE;

    if (!Check(
        engine.IsInitialized(),
        "Engine should report initialized."
    ))
        return EXIT_FAILURE;

    if (!Check(
        engine.GetConfig().applicationName == "Katz Engine Tests",
        "Engine should retain its application name."
    ))
        return EXIT_FAILURE;

    if (!Check(
        Katz::Core::GetLogLevel() == LogLevel::Debug,
        "Engine configuration should set the logger threshold."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !engine.Initialize(config),
        "Repeated initialization should be rejected."
    ))
        return EXIT_FAILURE;

    engine.Shutdown();

    if (!Check(
        !engine.IsInitialized(),
        "Engine should report shut down."
    ))
        return EXIT_FAILURE;

    std::cout
        << "[PASS] Katz Engine platform, directories, clock, "
        << "configuration, logging, and lifecycle tests passed.\n";

    return EXIT_SUCCESS;
}
