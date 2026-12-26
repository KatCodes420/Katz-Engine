#pragma once

#include <cstdint>

namespace Katz::Render
{
    class ShadowUpdateScheduler final
    {
    public:
        ShadowUpdateScheduler() noexcept = default;

        explicit ShadowUpdateScheduler(
            double minimumUpdateIntervalSeconds
        ) noexcept;

        [[nodiscard]] bool IsValid() const noexcept;

        void MarkDirty() noexcept;

        [[nodiscard]] bool ShouldUpdate(
            double elapsedSeconds
        ) const noexcept;

        [[nodiscard]] bool MarkUpdated(
            double elapsedSeconds
        ) noexcept;

        [[nodiscard]] bool IsDirty() const noexcept;

        [[nodiscard]] std::uint64_t GetUpdateCount() const noexcept;

    private:
        double m_minimumUpdateIntervalSeconds{1.0 / 30.0};
        double m_lastUpdateSeconds{0.0};
        std::uint64_t m_updateCount{0U};
        bool m_dirty{true};
        bool m_hasUpdated{false};
    };
}
