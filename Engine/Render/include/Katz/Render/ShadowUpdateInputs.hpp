#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace Katz::Render
{
    using ShadowMatrixData = std::array<float, 16U>;

    inline constexpr float ShadowMatrixChangeTolerance = 1.0e-5F;

    [[nodiscard]] inline bool ShadowMatricesDiffer(
        const ShadowMatrixData& current,
        const ShadowMatrixData& previous
    ) noexcept
    {
        for (std::size_t index = 0U; index < current.size(); ++index)
        {
            if (!std::isfinite(current[index]) ||
                !std::isfinite(previous[index]) ||
                std::abs(current[index] - previous[index]) >
                    ShadowMatrixChangeTolerance)
            {
                return true;
            }
        }

        return false;
    }

    template <std::size_t CasterCount>
    [[nodiscard]] inline bool ShadowCasterMatricesDiffer(
        const std::array<ShadowMatrixData, CasterCount>& current,
        const std::array<ShadowMatrixData, CasterCount>& previous
    ) noexcept
    {
        for (std::size_t index = 0U; index < CasterCount; ++index)
        {
            if (ShadowMatricesDiffer(current[index], previous[index]))
            {
                return true;
            }
        }

        return false;
    }

    template <std::size_t CasterCount>
    [[nodiscard]] inline bool ShadowUpdateInputsChanged(
        bool hasRendered,
        const ShadowMatrixData& currentShadowMatrix,
        const ShadowMatrixData& previousShadowMatrix,
        const std::array<ShadowMatrixData, CasterCount>& currentCasterMatrices,
        const std::array<ShadowMatrixData, CasterCount>& previousCasterMatrices
    ) noexcept
    {
        return
            !hasRendered ||
            ShadowMatricesDiffer(
                currentShadowMatrix,
                previousShadowMatrix
            ) ||
            ShadowCasterMatricesDiffer(
                currentCasterMatrices,
                previousCasterMatrices
            );
    }

    // Retain the single-caster overload for simple callers and compatibility.
    [[nodiscard]] inline bool ShadowUpdateInputsChanged(
        bool hasRendered,
        const ShadowMatrixData& currentShadowMatrix,
        const ShadowMatrixData& previousShadowMatrix,
        const ShadowMatrixData& currentCasterMatrix,
        const ShadowMatrixData& previousCasterMatrix
    ) noexcept
    {
        return ShadowUpdateInputsChanged(
            hasRendered,
            currentShadowMatrix,
            previousShadowMatrix,
            std::array<ShadowMatrixData, 1U>{currentCasterMatrix},
            std::array<ShadowMatrixData, 1U>{previousCasterMatrix}
        );
    }
}
