#include <Katz/Core/Log.hpp>

#include <iostream>
#include <string_view>

namespace Katz::Core
{
    namespace
    {
        [[nodiscard]] std::string_view ToString(LogLevel level) noexcept
        {
            switch (level)
            {
            case LogLevel::Info:
                return "INFO";
            case LogLevel::Warning:
                return "WARNING";
            case LogLevel::Error:
                return "ERROR";
            }

            return "UNKNOWN";
        }
    }

    void Log(LogLevel level, std::string_view message)
    {
        std::ostream& output =
            (level == LogLevel::Info) ? std::cout : std::cerr;

        output << "[Katz][" << ToString(level) << "] "
               << message << '\n';
    }

    void LogInfo(std::string_view message)
    {
        Log(LogLevel::Info, message);
    }

    void LogWarning(std::string_view message)
    {
        Log(LogLevel::Warning, message);
    }

    void LogError(std::string_view message)
    {
        Log(LogLevel::Error, message);
    }
}
