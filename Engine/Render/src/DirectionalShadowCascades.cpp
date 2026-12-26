#include <Katz/Render/DirectionalShadowCascades.hpp>

#include <algorithm>
#include <cmath>

namespace Katz::Render
{
    namespace
    {
        namespace Math = Katz::Math;

        bool ValidateSplitConfiguration(
            const std::array<float, DirectionalShadowCascadeCount>& splits,
            float blendFraction,
            std::string& error
        )
        {
            error.clear();

            if (!std::isfinite(blendFraction) ||
                blendFraction < 0.0F ||
                blendFraction >= 0.5F)
            {
                error = "Cascade blend fraction must be finite and in [0, 0.5).";
                return false;
            }

            for (std::size_t index = 0U; index < splits.size(); ++index)
            {
                if (!std::isfinite(splits[index]) || splits[index] <= 0.0F)
                {
                    error = "Cascade split distances must be finite and positive.";
                    return false;
                }

                if (index > 0U && splits[index] <= splits[index - 1U])
                {
                    error = "Cascade split distances must be strictly increasing.";
                    return false;
                }
            }

            return true;
        }
    }

    bool BuildDirectionalShadowCascadeRanges(
        float cameraNearPlane,
        const std::array<float, DirectionalShadowCascadeCount>& splitDistances,
        float blendFraction,
        std::array<
            DirectionalShadowCascadeRange,
            DirectionalShadowCascadeCount
        >& output,
        std::string& error
    )
    {
        output = {};

        if (!ValidateSplitConfiguration(
            splitDistances,
            blendFraction,
            error
        ))
        {
            return false;
        }

        if (!std::isfinite(cameraNearPlane) ||
            cameraNearPlane <= 0.0F ||
            cameraNearPlane >= splitDistances[0])
        {
            error = "Camera near plane must be positive and before the first cascade split.";
            return false;
        }

        std::array<
            DirectionalShadowCascadeRange,
            DirectionalShadowCascadeCount
        > candidate{};

        for (std::size_t index = 0U; index < candidate.size(); ++index)
        {
            candidate[index].nearDistance =
                index == 0U
                    ? cameraNearPlane
                    : splitDistances[index - 1U] * (1.0F - blendFraction);

            candidate[index].farDistance =
                index + 1U == candidate.size()
                    ? splitDistances[index]
                    : splitDistances[index] * (1.0F + blendFraction);

            if (!std::isfinite(candidate[index].nearDistance) ||
                !std::isfinite(candidate[index].farDistance) ||
                candidate[index].nearDistance <= 0.0F ||
                candidate[index].farDistance <= candidate[index].nearDistance)
            {
                error = "Cascade range calculation produced an invalid near/far interval.";
                return false;
            }
        }

        output = candidate;
        error.clear();
        return true;
    }

    bool BuildDirectionalShadowCascadeCameraDesc(
        const Math::Camera& viewCamera,
        const Math::Vector3& rawLightDirection,
        float nearDistance,
        float farDistance,
        std::uint32_t shadowResolution,
        Math::CameraDesc& output,
        std::string& error
    )
    {
        output = {};
        error.clear();

        const Math::CameraDesc& viewDesc = viewCamera.GetDesc();

        if (!viewCamera.IsValid() ||
            viewDesc.projectionType != Math::CameraProjectionType::Perspective ||
            !std::isfinite(viewDesc.verticalFovRadians) ||
            viewDesc.verticalFovRadians <= 0.0F ||
            viewDesc.verticalFovRadians >= 3.13F ||
            !std::isfinite(viewDesc.aspectRatio) ||
            viewDesc.aspectRatio <= 0.0F ||
            !std::isfinite(nearDistance) ||
            !std::isfinite(farDistance) ||
            nearDistance <= 0.0F ||
            farDistance <= nearDistance ||
            shadowResolution == 0U)
        {
            error = "Invalid camera or frustum range for directional cascade.";
            return false;
        }

        Math::Vector3 lightDirection{};
        Math::Vector3 viewForward{};
        Math::Vector3 viewRight{};
        Math::Vector3 viewUp{};

        if (!Math::TryNormalize(rawLightDirection, lightDirection) ||
            !Math::TryNormalize(viewCamera.GetForward(), viewForward) ||
            !Math::TryNormalize(viewCamera.GetRight(), viewRight) ||
            !Math::TryNormalize(viewCamera.GetUp(), viewUp))
        {
            error = "Could not normalize a directional cascade basis vector.";
            return false;
        }

        const float tangentHalfFov = std::tan(
            viewDesc.verticalFovRadians * 0.5F
        );

        if (!std::isfinite(tangentHalfFov) || tangentHalfFov <= 0.0F)
        {
            error = "Perspective field of view is invalid for a cascade.";
            return false;
        }

        const Math::Vector3 viewPosition = viewCamera.GetPosition();
        const float middleDistance = (nearDistance + farDistance) * 0.5F;
        const Math::Vector3 sliceCenter =
            viewPosition + viewForward * middleDistance;

        float maximumRadiusSquared = 0.0F;

        for (float distance : {nearDistance, farDistance})
        {
            const float halfHeight = tangentHalfFov * distance;
            const float halfWidth = halfHeight * viewDesc.aspectRatio;
            const Math::Vector3 planeCenter =
                viewPosition + viewForward * distance;

            for (float verticalSign : {-1.0F, 1.0F})
            {
                for (float horizontalSign : {-1.0F, 1.0F})
                {
                    const Math::Vector3 corner =
                        planeCenter +
                        viewRight * (horizontalSign * halfWidth) +
                        viewUp * (verticalSign * halfHeight);

                    maximumRadiusSquared = std::max(
                        maximumRadiusSquared,
                        Math::LengthSquared(corner - sliceCenter)
                    );
                }
            }
        }

        float radius = std::sqrt(maximumRadiusSquared);

        if (!std::isfinite(radius) || radius <= 1.0e-4F)
        {
            error = "Directional cascade produced an invalid frustum radius.";
            return false;
        }

        // Quantize the radius and leave a small margin for texel snapping.
        radius = std::ceil(radius * 16.0F) / 16.0F;
        radius *= 1.01F;

        const Math::Vector3 lightForward = lightDirection * -1.0F;

        const float pitch = std::asin(
            std::clamp(lightForward.y, -1.0F, 1.0F)
        );

        const float yaw = std::atan2(
            -lightForward.x,
            -lightForward.z
        );

        const Math::Quaternion lightRotation =
            Math::Quaternion::FromEulerRadians({
                pitch,
                yaw,
                0.0F
            });

        const Math::Vector3 lightRight =
            lightRotation.Rotate({1.0F, 0.0F, 0.0F});
        const Math::Vector3 lightUp =
            lightRotation.Rotate({0.0F, 1.0F, 0.0F});

        const float worldUnitsPerTexel =
            (2.0F * radius) / static_cast<float>(shadowResolution);

        if (!std::isfinite(worldUnitsPerTexel) ||
            worldUnitsPerTexel <= 0.0F)
        {
            error = "Directional cascade texel size is invalid.";
            return false;
        }

        const float centerRight = Math::Dot(sliceCenter, lightRight);
        const float centerUp = Math::Dot(sliceCenter, lightUp);

        const float snappedRight =
            std::round(centerRight / worldUnitsPerTexel) *
            worldUnitsPerTexel;
        const float snappedUp =
            std::round(centerUp / worldUnitsPerTexel) *
            worldUnitsPerTexel;

        const Math::Vector3 snappedCenter =
            sliceCenter +
            lightRight * (snappedRight - centerRight) +
            lightUp * (snappedUp - centerUp);

        output = {};
        output.transform.position =
            snappedCenter + lightDirection * (radius * 2.0F + 10.0F);
        output.transform.rotation = lightRotation;
        output.projectionType = Math::CameraProjectionType::Orthographic;
        output.orthographicWidth = radius * 2.0F;
        output.orthographicHeight = radius * 2.0F;
        output.nearPlane = 0.1F;
        output.farPlane = radius * 4.0F + 20.0F;

        if (!output.transform.IsValid() ||
            !std::isfinite(output.orthographicWidth) ||
            !std::isfinite(output.orthographicHeight) ||
            !std::isfinite(output.farPlane))
        {
            output = {};
            error = "Directional cascade camera calculation was not finite.";
            return false;
        }

        return true;
    }

    bool SelectDirectionalShadowCascade(
        float viewDepth,
        const std::array<float, DirectionalShadowCascadeCount>& splitDistances,
        float blendFraction,
        DirectionalShadowCascadeSelection& output,
        std::string& error
    )
    {
        output = {};

        if (!ValidateSplitConfiguration(
            splitDistances,
            blendFraction,
            error
        ))
        {
            return false;
        }

        if (!std::isfinite(viewDepth) || viewDepth < 0.0F)
        {
            error = "View depth must be finite and non-negative.";
            return false;
        }

        if (viewDepth > splitDistances[2])
        {
            output.lit = true;
            error.clear();
            return true;
        }

        for (std::size_t cascade = 0U; cascade < 2U; ++cascade)
        {
            const float split = splitDistances[cascade];
            const float blendWidth = split * blendFraction;
            const float blendStart = split - blendWidth;
            const float blendEnd = split + blendWidth;

            if (viewDepth < blendStart)
            {
                output.firstCascade = cascade;
                output.secondCascade = cascade;
                error.clear();
                return true;
            }

            if (viewDepth < blendEnd)
            {
                const float normalized = std::clamp(
                    (viewDepth - blendStart) / (blendEnd - blendStart),
                    0.0F,
                    1.0F
                );

                output.firstCascade = cascade;
                output.secondCascade = cascade + 1U;
                output.blend =
                    normalized * normalized * (3.0F - 2.0F * normalized);

                error.clear();
                return true;
            }
        }

        output.firstCascade = 2U;
        output.secondCascade = 2U;
        error.clear();
        return true;
    }
}
