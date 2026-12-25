#include <Katz/Core/Clock.hpp>

namespace Katz::Core
{
    Clock::Clock() noexcept
        : m_start(SteadyClock::now())
    {
    }

    void Clock::Reset() noexcept
    {
        m_start = SteadyClock::now();
    }

    double Clock::ElapsedSeconds() const noexcept
    {
        return std::chrono::duration<double>(
            SteadyClock::now() - m_start
        ).count();
    }

    double Clock::ElapsedMilliseconds() const noexcept
    {
        return std::chrono::duration<double, std::milli>(
            SteadyClock::now() - m_start
        ).count();
    }
}
