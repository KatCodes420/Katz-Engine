#pragma once

#include <Katz/Math/Camera.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Katz::Render
{
    inline constexpr std::size_t DirectionalShadowCascadeCount = 3U;
    inline constexpr float DirectionalShadowCascadeBlendFraction = 0.08F;

    struct DirectionalShadowCascadeRange final
    {
        float nearDistance{0.0F};
        float farDistance{0.0F};
    };

    struct DirectionalShadowCascadeSelection final
    {
        std::size_t firstCascade{0U};
        std::size_t secondCascade{0U};
        float blend{0.0F};
        bool lit{false};
    };

    [[nodiscard]] bool BuildDirectionalShadowCascadeRanges(
        float cameraNearPlane,
        const std::array<float, DirectionalShadowCascadeCount>& splitDistances,
        float blendFraction,
        std::array<
            DirectionalShadowCascadeRange,
            DirectionalShadowCascadeCount
        >& output,
        std::string& error
    );

    [[nodiscard]] bool BuildDirectionalShadowCascadeCameraDesc(
        const Katz::Math::Camera& viewCamera,
        const Katz::Math::Vector3& rawLightDirection,
        float nearDistance,
        float farDistance,
        std::uint32_t shadowResolution,
        Katz::Math::CameraDesc& output,
        std::string& error
    );

    [[nodiscard]] bool SelectDirectionalShadowCascade(
        float viewDepth,
        const std::array<float, DirectionalShadowCascadeCount>& splitDistances,
        float blendFraction,
        DirectionalShadowCascadeSelection& output,
        std::string& error
    );
}
