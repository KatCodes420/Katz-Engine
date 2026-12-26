#pragma once

#include <cstddef>
#include <cstdint>

namespace Katz::Render
{
    enum class ShadowDebugMode : std::uint32_t
    {
        Disabled = 0U,
        ShadowMap = 1U,
        Cascades = 2U
    };

    struct ShadowDebugUpdate final
    {
        bool modeChanged{false};
        bool mapChanged{false};
    };

    class ShadowDebugController final
    {
    public:
        static constexpr std::size_t ShadowMapCount = 10U;

        [[nodiscard]] ShadowDebugUpdate Update(
            bool tabDown,
            bool pageUpDown,
            bool pageDownDown
        ) noexcept
        {
            ShadowDebugUpdate result{};

            if (tabDown && !m_tabWasDown)
            {
                if (m_mode == ShadowDebugMode::Disabled)
                {
                    m_mode = ShadowDebugMode::ShadowMap;
                }
                else if (m_mode == ShadowDebugMode::ShadowMap)
                {
                    m_mode = ShadowDebugMode::Cascades;
                }
                else
                {
                    m_mode = ShadowDebugMode::Disabled;
                }

                result.modeChanged = true;
            }

            if (pageUpDown && !m_pageUpWasDown)
            {
                m_selectedMapIndex =
                    (m_selectedMapIndex + 1U) % ShadowMapCount;
                result.mapChanged = true;
            }

            if (pageDownDown && !m_pageDownWasDown)
            {
                m_selectedMapIndex =
                    (m_selectedMapIndex + ShadowMapCount - 1U) %
                    ShadowMapCount;
                result.mapChanged = true;
            }

            m_tabWasDown = tabDown;
            m_pageUpWasDown = pageUpDown;
            m_pageDownWasDown = pageDownDown;

            return result;
        }

        [[nodiscard]] ShadowDebugMode GetMode() const noexcept
        {
            return m_mode;
        }

        [[nodiscard]] std::size_t GetSelectedMapIndex() const noexcept
        {
            return m_selectedMapIndex;
        }

    private:
        ShadowDebugMode m_mode{ShadowDebugMode::Disabled};
        std::size_t m_selectedMapIndex{0U};

        bool m_tabWasDown{false};
        bool m_pageUpWasDown{false};
        bool m_pageDownWasDown{false};
    };
}
