#pragma once

#include <Katz/Core/Log.hpp>
#include <string>

namespace Katz::Core
{
    struct EngineConfig final
    {
        std::string applicationName{"Katz Engine"};
        LogLevel minimumLogLevel{LogLevel::Info};
    };
}
