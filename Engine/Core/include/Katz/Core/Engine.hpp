#pragma once

namespace Katz::Core
{
    class Engine final
    {
    public:
        [[nodiscard]] bool Initialize();
        void Shutdown();

        [[nodiscard]] bool IsInitialized() const noexcept;

    private:
        bool m_initialized{false};
    };
}
