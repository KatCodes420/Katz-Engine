#include <Katz/Core/Engine.hpp>
#include <Katz/Core/EngineConfig.hpp>
#include <Katz/Core/Log.hpp>
#include <Katz/Core/Version.hpp>

#include <cstdlib>
#include <iostream>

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
    using Katz::Core::Engine;
    using Katz::Core::EngineConfig;
    using Katz::Core::LogLevel;

    // Version
    const auto version = Katz::Core::kEngineVersion;

    if (!Check(
        version.major == 0U &&
        version.minor == 1U &&
        version.patch == 0U,
        "Unexpected engine version."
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

    // Invalid configuration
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

    // Normal initialization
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
        << "[PASS] Katz Engine configuration, logging, "
        << "and lifecycle tests passed.\n";

    return EXIT_SUCCESS;
}
