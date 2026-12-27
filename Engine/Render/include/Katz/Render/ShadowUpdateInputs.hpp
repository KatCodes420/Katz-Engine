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

    [[nodiscard]] inline bool ShadowUpdateInputsChanged(
        bool hasRendered,
        const ShadowMatrixData& currentShadowMatrix,
        const ShadowMatrixData& previousShadowMatrix,
        const ShadowMatrixData& currentCasterMatrix,
        const ShadowMatrixData& previousCasterMatrix
    ) noexcept
    {
        return
            !hasRendered ||
            ShadowMatricesDiffer(
                currentShadowMatrix,
                previousShadowMatrix
            ) ||
            ShadowMatricesDiffer(
                currentCasterMatrix,
                previousCasterMatrix
            );
    }
}
