#include <Katz/Core/Log.hpp>

#include <atomic>
#include <iostream>
#include <mutex>
#include <string_view>

namespace Katz::Core
{
    namespace
    {
        std::atomic<LogLevel> g_minimumLogLevel{LogLevel::Info};
        std::mutex g_outputMutex;

        constexpr unsigned int ToValue(LogLevel level) noexcept
        {
            return static_cast<unsigned int>(level);
        }

        std::string_view ToString(LogLevel level) noexcept
        {
            switch (level)
            {
            case LogLevel::Trace:    return "TRACE";
            case LogLevel::Debug:    return "DEBUG";
            case LogLevel::Info:     return "INFO";
            case LogLevel::Warning:  return "WARNING";
            case LogLevel::Error:    return "ERROR";
            case LogLevel::Critical: return "CRITICAL";
            case LogLevel::Off:      return "OFF";
            }

            return "UNKNOWN";
        }
    }

    void SetLogLevel(LogLevel level) noexcept
    {
        g_minimumLogLevel.store(level, std::memory_order_relaxed);
    }

    LogLevel GetLogLevel() noexcept
    {
        return g_minimumLogLevel.load(std::memory_order_relaxed);
    }

    bool IsLogLevelEnabled(LogLevel level) noexcept
    {
        if (level == LogLevel::Off)
            return false;

        const LogLevel minimum = GetLogLevel();

        if (minimum == LogLevel::Off)
            return false;

        return ToValue(level) >= ToValue(minimum);
    }

    void Log(LogLevel level, std::string_view message)
    {
        if (!IsLogLevelEnabled(level))
            return;

        const std::lock_guard<std::mutex> lock(g_outputMutex);

        std::ostream& output =
            (level == LogLevel::Error || level == LogLevel::Critical)
                ? std::cerr
                : std::cout;

        output << "[Katz][" << ToString(level) << "] "
               << message << '\n';
    }

    void LogTrace(std::string_view message)
    {
        Log(LogLevel::Trace, message);
    }

    void LogDebug(std::string_view message)
    {
        Log(LogLevel::Debug, message);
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

    void LogCritical(std::string_view message)
    {
        Log(LogLevel::Critical, message);
    }
}
