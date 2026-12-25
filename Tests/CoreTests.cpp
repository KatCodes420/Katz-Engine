#include <Katz/Core/Engine.hpp>
#include <Katz/Core/Version.hpp>

#include <iostream>

int main()
{
    using Katz::Core::Engine;

    const auto version = Katz::Core::kEngineVersion;
    if (version.major != 0U || version.minor != 1U || version.patch != 0U)
    {
        std::cerr << "[FAIL] Unexpected engine version.\n";
        return 1;
    }

    Engine engine;

    if (engine.IsInitialized())
    {
        std::cerr << "[FAIL] Engine should start uninitialized.\n";
        return 1;
    }

    if (!engine.Initialize())
    {
        std::cerr << "[FAIL] First initialization should succeed.\n";
        return 1;
    }

    if (!engine.IsInitialized())
    {
        std::cerr << "[FAIL] Engine should report initialized.\n";
        return 1;
    }

    if (engine.Initialize())
    {
        std::cerr << "[FAIL] Repeated initialization should be rejected.\n";
        return 1;
    }

    engine.Shutdown();

    if (engine.IsInitialized())
    {
        std::cerr << "[FAIL] Engine should report shut down.\n";
        return 1;
    }

    std::cout << "[PASS] Katz Engine core lifecycle tests passed.\n";
    return 0;
}
