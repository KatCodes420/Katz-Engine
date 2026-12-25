#include <Katz/Core/Engine.hpp>
#include <Katz/Core/Log.hpp>
#include <Katz/Core/Version.hpp>

#include <cstdlib>
#include <string>

int main()
{
    const Katz::Core::Version version = Katz::Core::kEngineVersion;

    Katz::Core::LogInfo("Starting Katz Engine.");
    Katz::Core::LogInfo(
        "Version: "
        + std::to_string(version.major) + "."
        + std::to_string(version.minor) + "."
        + std::to_string(version.patch)
    );

    Katz::Core::Engine engine;

    if (!engine.Initialize())
    {
        Katz::Core::LogError("Engine initialization failed.");
        return EXIT_FAILURE;
    }

    Katz::Core::LogInfo("Katz Engine foundation is running.");
    engine.Shutdown();

    return EXIT_SUCCESS;
}
