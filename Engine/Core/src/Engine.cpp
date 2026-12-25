#include <Katz/Core/Engine.hpp>

#include <Katz/Core/Log.hpp>

namespace Katz::Core
{
    bool Engine::Initialize()
    {
        if (m_initialized)
        {
            LogWarning("Initialize() was called while the engine was already initialized.");
            return false;
        }

        m_initialized = true;
        LogInfo("Engine core initialized.");
        return true;
    }

    void Engine::Shutdown()
    {
        if (!m_initialized)
        {
            LogWarning("Shutdown() was called while the engine was not initialized.");
            return;
        }

        LogInfo("Engine core shutting down.");
        m_initialized = false;
    }

    bool Engine::IsInitialized() const noexcept
    {
        return m_initialized;
    }
}
