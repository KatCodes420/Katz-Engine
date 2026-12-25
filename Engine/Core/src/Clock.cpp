#include <Katz/Core/Clock.hpp>

namespace Katz::Core
{
    Clock::Clock() noexcept
        : m_start(SteadyClock::now()),
          m_previous(m_start)
    {
    }

    void Clock::Reset() noexcept
    {
        const SteadyClock::time_point now = SteadyClock::now();
        m_start = now;
        m_previous = now;
        m_deltaSeconds = 0.0;
    }

    double Clock::Tick() noexcept
    {
        const SteadyClock::time_point now = SteadyClock::now();

        m_deltaSeconds = std::chrono::duration<double>(
            now - m_previous
        ).count();

        m_previous = now;
        return m_deltaSeconds;
    }

    double Clock::DeltaSeconds() const noexcept
    {
        return m_deltaSeconds;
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
