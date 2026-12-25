#pragma once

#include <chrono>

namespace Katz::Core
{
    class Clock final
    {
    public:
        Clock() noexcept;

        void Reset() noexcept;

        [[nodiscard]] double ElapsedSeconds() const noexcept;
        [[nodiscard]] double ElapsedMilliseconds() const noexcept;

    private:
        using SteadyClock = std::chrono::steady_clock;

        SteadyClock::time_point m_start;
    };
}
