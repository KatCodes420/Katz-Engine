#pragma once

#include <string_view>

namespace Katz::Core
{
    enum class LogLevel
    {
        Trace,
        Debug,
        Info,
        Warning,
        Error,
        Critical,
        Off
    };

    void SetLogLevel(LogLevel level) noexcept;
    [[nodiscard]] LogLevel GetLogLevel() noexcept;
    [[nodiscard]] bool IsLogLevelEnabled(LogLevel level) noexcept;

    void Log(LogLevel level, std::string_view message);

    void LogTrace(std::string_view message);
    void LogDebug(std::string_view message);
    void LogInfo(std::string_view message);
    void LogWarning(std::string_view message);
    void LogError(std::string_view message);
    void LogCritical(std::string_view message);
}
