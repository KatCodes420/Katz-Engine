#include <Katz/Render/DirectionalShadowCascades.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <string>

namespace
{
    namespace Math = Katz::Math;
    namespace Render = Katz::Render;

    bool Check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::cerr << "[FAIL] " << message << '\n';
            return false;
        }

        return true;
    }

    bool NearlyEqual(
        float lhs,
        float rhs,
        float tolerance = 1.0e-4F
    )
    {
        return std::abs(lhs - rhs) <= tolerance;
    }

    bool CheckCascadeFrustumCoverage(
        const Math::Camera& viewCamera,
        const Render::DirectionalShadowCascadeRange& range,
        const Math::Vector3& lightDirection,
        std::uint32_t shadowResolution
    )
    {
        std::string error;
        Math::CameraDesc shadowDesc{};

        if (!Check(
            Render::BuildDirectionalShadowCascadeCameraDesc(
                viewCamera,
                lightDirection,
                range.nearDistance,
                range.farDistance,
                shadowResolution,
                shadowDesc,
                error
            ),
            "Cascade camera fitting should succeed for a valid frustum slice."
        ))
        {
            std::cerr << error << '\n';
            return false;
        }

        if (!Check(
            shadowDesc.projectionType ==
                Math::CameraProjectionType::Orthographic &&
            shadowDesc.orthographicWidth > 0.0F &&
            shadowDesc.orthographicHeight > 0.0F &&
            shadowDesc.transform.IsValid(),
            "Fitted cascade camera should have a valid orthographic projection."
        ))
        {
            return false;
        }

        auto shadowCamera = Math::Camera::Create(shadowDesc, error);

        if (!Check(
            shadowCamera.has_value(),
            "Fitted cascade camera descriptor should create a valid camera."
        ))
        {
            std::cerr << error << '\n';
            return false;
        }

        const Math::CameraDesc& viewDesc = viewCamera.GetDesc();
        const float tangentHalfFov = std::tan(
            viewDesc.verticalFovRadians * 0.5F
        );

        const Math::Vector3 viewPosition = viewCamera.GetPosition();
        const Math::Vector3 viewForward = viewCamera.GetForward();
        const Math::Vector3 viewRight = viewCamera.GetRight();
        const Math::Vector3 viewUp = viewCamera.GetUp();
        const Math::Matrix4 shadowViewProjection =
            shadowCamera->GetViewProjectionMatrix();

        for (float distance : {range.nearDistance, range.farDistance})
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

                    const auto clip = shadowViewProjection.Transform({
                        corner.x,
                        corner.y,
                        corner.z,
                        1.0F
                    });

                    if (!Check(
                        clip.w > 0.0F,
                        "Cascade frustum corner should be in front of the light camera."
                    ))
                    {
                        return false;
                    }

                    const float x = clip.x / clip.w;
                    const float y = clip.y / clip.w;
                    const float z = clip.z / clip.w;

                    if (!Check(
                        x >= -1.001F && x <= 1.001F &&
                        y >= -1.001F && y <= 1.001F &&
                        z >= -0.001F && z <= 1.001F,
                        "All eight slice corners should fit inside the cascade shadow frustum."
                    ))
                    {
                        return false;
                    }
                }
            }
        }

        return true;
    }

    bool NearlyEqualVector(
        const Math::Vector3& lhs,
        const Math::Vector3& rhs,
        float tolerance = 2.0e-4F
    )
    {
        return NearlyEqual(lhs.x, rhs.x, tolerance) &&
            NearlyEqual(lhs.y, rhs.y, tolerance) &&
            NearlyEqual(lhs.z, rhs.z, tolerance);
    }

    bool CheckCascadeTexelStability(
        const Math::Camera& viewCamera,
        const Render::DirectionalShadowCascadeRange& range,
        const Math::Vector3& lightDirection,
        std::uint32_t shadowResolution,
        std::size_t cascadeIndex
    )
    {
        std::string error;
        Math::CameraDesc baseShadowDesc{};

        if (!Render::BuildDirectionalShadowCascadeCameraDesc(
            viewCamera,
            lightDirection,
            range.nearDistance,
            range.farDistance,
            shadowResolution,
            baseShadowDesc,
            error
        ))
        {
            std::cerr << error << '\n';
            return Check(false, "Base cascade fitting should succeed.");
        }

        auto baseShadowCamera =
            Math::Camera::Create(baseShadowDesc, error);

        if (!Check(
            baseShadowCamera.has_value(),
            "Base fitted cascade camera should be valid."
        ))
        {
            std::cerr << error << '\n';
            return false;
        }

        const float worldUnitsPerTexel =
            baseShadowDesc.orthographicWidth /
            static_cast<float>(shadowResolution);

        if (!Check(
            std::isfinite(worldUnitsPerTexel) &&
                worldUnitsPerTexel > 0.0F,
            "Cascade world-units-per-texel should be positive."
        ))
        {
            return false;
        }

        const std::array<Math::Vector3, 2> lightAxes{
            baseShadowCamera->GetRight(),
            baseShadowCamera->GetUp()
        };

        const std::array<const char*, 2> axisNames{
            "light-right",
            "light-up"
        };

        const Math::Vector3 sliceCenter =
            viewCamera.GetPosition() +
            viewCamera.GetForward() *
                ((range.nearDistance + range.farDistance) * 0.5F);

        for (std::size_t axisIndex = 0U;
             axisIndex < lightAxes.size();
             ++axisIndex)
        {
            const Math::Vector3& axis = lightAxes[axisIndex];
            const Math::Vector3& perpendicularAxis =
                lightAxes[1U - axisIndex];

            const float centerCoordinate =
                Math::Dot(sliceCenter, axis);

            const float snappedCoordinate =
                std::round(
                    centerCoordinate / worldUnitsPerTexel
                ) * worldUnitsPerTexel;

            const float snapResidual =
                centerCoordinate - snappedCoordinate;

            // Move toward the current snapped position so this
            // sub-texel movement cannot cross a snapping boundary.
            const float movementDirection =
                snapResidual > 0.0F ? -1.0F : 1.0F;

            const float subTexelDistance =
                worldUnitsPerTexel * 0.20F;

            Math::CameraDesc subTexelViewDesc =
                viewCamera.GetDesc();

            subTexelViewDesc.transform.position =
                subTexelViewDesc.transform.position +
                axis * (movementDirection * subTexelDistance);

            auto subTexelViewCamera =
                Math::Camera::Create(subTexelViewDesc, error);

            if (!Check(
                subTexelViewCamera.has_value(),
                "Sub-texel translated view camera should be valid."
            ))
            {
                std::cerr << error << '\n';
                return false;
            }

            Math::CameraDesc subTexelShadowDesc{};

            if (!Check(
                Render::BuildDirectionalShadowCascadeCameraDesc(
                    *subTexelViewCamera,
                    lightDirection,
                    range.nearDistance,
                    range.farDistance,
                    shadowResolution,
                    subTexelShadowDesc,
                    error
                ),
                "Sub-texel cascade fitting should succeed."
            ))
            {
                std::cerr << error << '\n';
                return false;
            }

            if (!Check(
                NearlyEqualVector(
                    baseShadowDesc.transform.position,
                    subTexelShadowDesc.transform.position
                ) &&
                NearlyEqual(
                    baseShadowDesc.orthographicWidth,
                    subTexelShadowDesc.orthographicWidth
                ) &&
                NearlyEqual(
                    baseShadowDesc.orthographicHeight,
                    subTexelShadowDesc.orthographicHeight
                ),
                "Sub-texel camera motion should leave the fitted cascade unchanged."
            ))
            {
                std::cerr
                    << "[INFO] Cascade " << cascadeIndex
                    << ", " << axisNames[axisIndex]
                    << ", sub-texel movement: " << subTexelDistance
                    << " world units.\n";
                return false;
            }

            // Starting from the stable sub-texel position makes the
            // expected one-texel step independent of initial grid phase.
            Math::CameraDesc oneTexelViewDesc =
                subTexelViewCamera->GetDesc();

            oneTexelViewDesc.transform.position =
                oneTexelViewDesc.transform.position +
                axis * worldUnitsPerTexel;

            auto oneTexelViewCamera =
                Math::Camera::Create(oneTexelViewDesc, error);

            if (!Check(
                oneTexelViewCamera.has_value(),
                "One-texel translated view camera should be valid."
            ))
            {
                std::cerr << error << '\n';
                return false;
            }

            Math::CameraDesc oneTexelShadowDesc{};

            if (!Check(
                Render::BuildDirectionalShadowCascadeCameraDesc(
                    *oneTexelViewCamera,
                    lightDirection,
                    range.nearDistance,
                    range.farDistance,
                    shadowResolution,
                    oneTexelShadowDesc,
                    error
                ),
                "One-texel cascade fitting should succeed."
            ))
            {
                std::cerr << error << '\n';
                return false;
            }

            const Math::Vector3 fittedCameraDelta =
                oneTexelShadowDesc.transform.position -
                subTexelShadowDesc.transform.position;

            const float measuredAxisMovement =
                Math::Dot(fittedCameraDelta, axis);

            const float measuredPerpendicularMovement =
                Math::Dot(fittedCameraDelta, perpendicularAxis);

            const float measuredLightDepthMovement =
                Math::Dot(fittedCameraDelta, lightDirection);

            constexpr float texelMovementTolerance = 2.0e-4F;

            if (!Check(
                NearlyEqual(
                    measuredAxisMovement,
                    worldUnitsPerTexel,
                    texelMovementTolerance
                ) &&
                NearlyEqual(
                    measuredPerpendicularMovement,
                    0.0F,
                    texelMovementTolerance
                ) &&
                NearlyEqual(
                    measuredLightDepthMovement,
                    0.0F,
                    texelMovementTolerance
                ) &&
                NearlyEqual(
                    oneTexelShadowDesc.orthographicWidth,
                    baseShadowDesc.orthographicWidth
                ) &&
                NearlyEqual(
                    oneTexelShadowDesc.orthographicHeight,
                    baseShadowDesc.orthographicHeight
                ),
                "One-texel camera movement should shift the fitted projection by exactly one texel."
            ))
            {
                std::cerr
                    << "[INFO] Cascade " << cascadeIndex
                    << ", " << axisNames[axisIndex]
                    << ": expected=" << worldUnitsPerTexel
                    << ", measured=" << measuredAxisMovement
                    << ", perpendicular=" << measuredPerpendicularMovement
                    << ", light-depth=" << measuredLightDepthMovement
                    << '\n';
                return false;
            }
        }

        std::cout
            << "[PASS] Cascade " << cascadeIndex
            << " remains stable under sub-texel movement and shifts exactly "
            << "one texel along both light-space axes.\n";

        return true;
    }
}

int main()
{
    const std::array<float, Render::DirectionalShadowCascadeCount> splits{
        12.0F,
        36.0F,
        90.0F
    };

    constexpr float blendFraction =
        Render::DirectionalShadowCascadeBlendFraction;

    std::string error;

    std::array<
        Render::DirectionalShadowCascadeRange,
        Render::DirectionalShadowCascadeCount
    > ranges{};

    if (!Check(
        Render::BuildDirectionalShadowCascadeRanges(
            0.1F,
            splits,
            blendFraction,
            ranges,
            error
        ),
        "Valid cascade split distances should produce three ranges."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        NearlyEqual(ranges[0].nearDistance, 0.1F) &&
        NearlyEqual(ranges[0].farDistance, 12.96F) &&
        NearlyEqual(ranges[1].nearDistance, 11.04F) &&
        NearlyEqual(ranges[1].farDistance, 38.88F) &&
        NearlyEqual(ranges[2].nearDistance, 33.12F) &&
        NearlyEqual(ranges[2].farDistance, 90.0F),
        "Cascade ranges should use the configured 8 percent overlap."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        ranges[0].farDistance > ranges[1].nearDistance &&
        ranges[1].farDistance > ranges[2].nearDistance,
        "Adjacent cascade ranges should overlap."
    ))
    {
        return EXIT_FAILURE;
    }

    // Reject malformed ranges and split configurations.
    auto invalidSplits = splits;
    invalidSplits[1] = invalidSplits[0];

    if (!Check(
        !Render::BuildDirectionalShadowCascadeRanges(
            0.1F,
            invalidSplits,
            blendFraction,
            ranges,
            error
        ),
        "Duplicate split distances should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !Render::BuildDirectionalShadowCascadeRanges(
            12.0F,
            splits,
            blendFraction,
            ranges,
            error
        ),
        "Camera near plane at the first split should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !Render::BuildDirectionalShadowCascadeRanges(
            0.1F,
            splits,
            0.5F,
            ranges,
            error
        ),
        "An excessive cascade blend fraction should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    // Invalid-input checks clear their output. Restore the valid ranges
    // before using them for cascade selection and camera-fitting tests.
    if (!Check(
        Render::BuildDirectionalShadowCascadeRanges(
            0.1F,
            splits,
            blendFraction,
            ranges,
            error
        ),
        "Valid cascade ranges should be restored after invalid-input tests."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Verify the same cascade selection and smooth blend behavior used by GLSL.
    Render::DirectionalShadowCascadeSelection selection{};

    if (!Check(
        Render::SelectDirectionalShadowCascade(
            5.0F,
            splits,
            blendFraction,
            selection,
            error
        ) &&
        selection.firstCascade == 0U &&
        selection.secondCascade == 0U &&
        NearlyEqual(selection.blend, 0.0F) &&
        !selection.lit,
        "Depth before the first blend band should select the near cascade."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        Render::SelectDirectionalShadowCascade(
            splits[0],
            splits,
            blendFraction,
            selection,
            error
        ) &&
        selection.firstCascade == 0U &&
        selection.secondCascade == 1U &&
        NearlyEqual(selection.blend, 0.5F),
        "First split should blend equally between near and middle cascades."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const float firstBlendEnd =
        splits[0] * (1.0F + blendFraction);

    if (!Check(
        Render::SelectDirectionalShadowCascade(
            firstBlendEnd,
            splits,
            blendFraction,
            selection,
            error
        ) &&
        selection.firstCascade == 1U &&
        selection.secondCascade == 1U &&
        NearlyEqual(selection.blend, 0.0F),
        "End of the first blend band should select only the middle cascade."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        Render::SelectDirectionalShadowCascade(
            splits[1],
            splits,
            blendFraction,
            selection,
            error
        ) &&
        selection.firstCascade == 1U &&
        selection.secondCascade == 2U &&
        NearlyEqual(selection.blend, 0.5F),
        "Second split should blend equally between middle and far cascades."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        Render::SelectDirectionalShadowCascade(
            splits[2],
            splits,
            blendFraction,
            selection,
            error
        ) &&
        selection.firstCascade == 2U &&
        selection.secondCascade == 2U &&
        !selection.lit,
        "The final split distance should still use the far cascade."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        Render::SelectDirectionalShadowCascade(
            splits[2] + 1.0F,
            splits,
            blendFraction,
            selection,
            error
        ) &&
        selection.lit,
        "Depth beyond the final split should be unshadowed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        !Render::SelectDirectionalShadowCascade(
            -1.0F,
            splits,
            blendFraction,
            selection,
            error
        ),
        "Negative view depth should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    // Fit every cascade around a translated and rotated perspective camera.
    Math::CameraDesc viewDesc{};
    viewDesc.transform.position = {4.0F, 3.0F, 7.0F};
    viewDesc.transform.rotation = Math::Quaternion::FromEulerRadians({
        0.12F,
        -0.30F,
        0.0F
    });
    viewDesc.verticalFovRadians =
        std::numbers::pi_v<float> / 3.0F;
    viewDesc.aspectRatio = 16.0F / 9.0F;
    viewDesc.nearPlane = 0.1F;
    viewDesc.farPlane = 200.0F;

    auto viewCamera = Math::Camera::Create(viewDesc, error);

    if (!Check(
        viewCamera.has_value(),
        "Perspective test camera should be created."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const Math::Vector3 lightDirection =
        Math::Normalize({-0.45F, -1.0F, -0.30F});

    for (const auto& range : ranges)
    {
        if (!CheckCascadeFrustumCoverage(
            *viewCamera,
            range,
            lightDirection,
            1024U
        ))
        {
            return EXIT_FAILURE;
        }
    }

    // Verify temporal stability of all fitted cascade projections.
    for (std::size_t cascadeIndex = 0U;
         cascadeIndex < ranges.size();
         ++cascadeIndex)
    {
        if (!CheckCascadeTexelStability(
            *viewCamera,
            ranges[cascadeIndex],
            lightDirection,
            1024U,
            cascadeIndex
        ))
        {
            return EXIT_FAILURE;
        }
    }

    // Invalid camera-fitting inputs must fail cleanly.
    Math::CameraDesc ignoredDesc{};

    if (!Check(
        !Render::BuildDirectionalShadowCascadeCameraDesc(
            *viewCamera,
            {},
            ranges[0].nearDistance,
            ranges[0].farDistance,
            1024U,
            ignoredDesc,
            error
        ),
        "Zero directional light vector should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !Render::BuildDirectionalShadowCascadeCameraDesc(
            *viewCamera,
            lightDirection,
            ranges[0].nearDistance,
            ranges[0].farDistance,
            0U,
            ignoredDesc,
            error
        ),
        "Zero shadow-map resolution should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Directional shadow cascade regression tests.\n";
    return EXIT_SUCCESS;
}
