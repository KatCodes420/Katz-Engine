#pragma once

#include <Katz/Core/EngineConfig.hpp>

namespace Katz::Core
{
    class Engine final
    {
    public:
        [[nodiscard]] bool Initialize(const EngineConfig& config = {});
        void Shutdown();

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] const EngineConfig& GetConfig() const noexcept;

    private:
        EngineConfig m_config{};
        bool m_initialized{false};
    };
}
