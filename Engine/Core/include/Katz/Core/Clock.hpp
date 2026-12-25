#pragma once

#include <chrono>

namespace Katz::Core
{
    class Clock final
    {
    public:
        Clock() noexcept;

        void Reset() noexcept;

        // Advances the frame clock and returns the elapsed time since
        // the previous Tick(). The first Tick() follows construction/reset.
        [[nodiscard]] double Tick() noexcept;

        [[nodiscard]] double DeltaSeconds() const noexcept;

        [[nodiscard]] double ElapsedSeconds() const noexcept;
        [[nodiscard]] double ElapsedMilliseconds() const noexcept;

    private:
        using SteadyClock = std::chrono::steady_clock;

        SteadyClock::time_point m_start;
        SteadyClock::time_point m_previous;
        double m_deltaSeconds{0.0};
    };
}
