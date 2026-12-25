#include <Katz/Core/Engine.hpp>
#include <Katz/Core/Log.hpp>

namespace Katz::Core
{
    bool Engine::Initialize(const EngineConfig& config)
    {
        if (m_initialized)
        {
            LogWarning("Engine is already initialized.");
            return false;
        }

        if (config.applicationName.empty())
        {
            LogError("Application name cannot be empty.");
            return false;
        }

        m_config = config;
        SetLogLevel(m_config.minimumLogLevel);

        m_initialized = true;

        LogInfo(m_config.applicationName + " core initialized.");

        return true;
    }

    void Engine::Shutdown()
    {
        if (!m_initialized)
        {
            LogWarning("Engine is not initialized.");
            return;
        }

        LogInfo(m_config.applicationName + " core shutting down.");

        m_initialized = false;
    }

    bool Engine::IsInitialized() const noexcept
    {
        return m_initialized;
    }

    const EngineConfig& Engine::GetConfig() const noexcept
    {
        return m_config;
    }
}
