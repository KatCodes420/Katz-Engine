#include <Katz/Render/ShadowUpdateScheduler.hpp>

#include <cmath>

namespace Katz::Render
{
    ShadowUpdateScheduler::ShadowUpdateScheduler(
        double minimumUpdateIntervalSeconds
    ) noexcept
        : m_minimumUpdateIntervalSeconds(minimumUpdateIntervalSeconds)
    {
    }

    bool ShadowUpdateScheduler::IsValid() const noexcept
    {
        return
            std::isfinite(m_minimumUpdateIntervalSeconds) &&
            m_minimumUpdateIntervalSeconds > 0.0;
    }

    void ShadowUpdateScheduler::MarkDirty() noexcept
    {
        m_dirty = true;
    }

    bool ShadowUpdateScheduler::ShouldUpdate(
        double elapsedSeconds
    ) const noexcept
    {
        if (!IsValid() ||
            !m_dirty ||
            !std::isfinite(elapsedSeconds) ||
            elapsedSeconds < 0.0)
        {
            return false;
        }

        if (!m_hasUpdated)
        {
            return true;
        }

        if (elapsedSeconds < m_lastUpdateSeconds)
        {
            return false;
        }

        return
            elapsedSeconds - m_lastUpdateSeconds >=
            m_minimumUpdateIntervalSeconds;
    }

    bool ShadowUpdateScheduler::MarkUpdated(
        double elapsedSeconds
    ) noexcept
    {
        if (!ShouldUpdate(elapsedSeconds))
        {
            return false;
        }

        m_dirty = false;
        m_hasUpdated = true;
        m_lastUpdateSeconds = elapsedSeconds;
        ++m_updateCount;
        return true;
    }

    bool ShadowUpdateScheduler::IsDirty() const noexcept
    {
        return m_dirty;
    }

    std::uint64_t ShadowUpdateScheduler::GetUpdateCount() const noexcept
    {
        return m_updateCount;
    }
}
