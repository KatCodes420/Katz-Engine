#pragma once

#include <Katz/Math/Camera.hpp>
#include <Katz/Math/Transform3D.hpp>
#include <Katz/Math/Vector3.hpp>
#include <Katz/Render/RenderDevice.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>

namespace Katz::Render
{
    // Column-major matrix data, matching Katz::Math::Matrix4.
    // The camera position is stored as a 16-byte vector.
    struct alignas(16) CameraUniformData final
    {
        std::array<float, 16U> viewProjection{};
        std::array<float, 4U> cameraPosition{};
    };

    struct alignas(16) ObjectUniformData final
    {
        std::array<float, 16U> model{};
    };

    inline constexpr std::size_t MaximumPointLights = 4U;
    inline constexpr std::size_t MaximumSpotLights = 4U;

    struct alignas(16) PointLightUniformData final
    {
        std::array<float, 4U> positionRange{};
        std::array<float, 4U> colorIntensity{};
        std::array<float, 4U> attenuation{};
    };

    struct alignas(16) SpotLightUniformData final
    {
        std::array<float, 4U> positionRange{};
        std::array<float, 4U> directionOuterCos{};
        std::array<float, 4U> colorIntensity{};
        std::array<float, 4U> attenuationInnerCos{};
    };

    struct alignas(16) LightingUniformData final
    {
        std::array<float, 4U> lightDirection{};
        std::array<float, 4U> lightColorIntensity{};
        std::array<float, 4U> surfaceResponse{};
        std::array<PointLightUniformData, MaximumPointLights> pointLights{};
        std::array<SpotLightUniformData, MaximumSpotLights> spotLights{};
    };

    struct PointLightSettings final
    {
        Math::Vector3 position{};
        Math::Vector3 color{1.0F, 1.0F, 1.0F};
        float intensity{1.0F};
        float range{12.0F};
        float attenuationConstant{1.0F};
        float attenuationLinear{0.09F};
        float attenuationQuadratic{0.032F};
    };

    struct SpotLightSettings final
    {
        Math::Vector3 position{};
        Math::Vector3 direction{0.0F, -1.0F, 0.0F};
        Math::Vector3 color{1.0F, 1.0F, 1.0F};
        float intensity{1.0F};
        float range{12.0F};
        float innerConeAngleRadians{0.35F};
        float outerConeAngleRadians{0.60F};
        float attenuationConstant{1.0F};
        float attenuationLinear{0.09F};
        float attenuationQuadratic{0.032F};
    };

    // CPU-side lighting configuration. Directions are normalized when packed.
    struct LightingSettings final
    {
        Math::Vector3 lightDirection{-0.45F, 0.80F, 0.60F};
        Math::Vector3 lightColor{1.0F, 1.0F, 1.0F};
        float lightIntensity{0.78F};
        float ambientStrength{0.22F};
        float diffuseStrength{1.0F};
        std::array<PointLightSettings, MaximumPointLights> pointLights{};
        std::size_t pointLightCount{0U};
        std::array<SpotLightSettings, MaximumSpotLights> spotLights{};
        std::size_t spotLightCount{0U};
    };

    static_assert(sizeof(PointLightUniformData) == 48U);
    static_assert(alignof(PointLightUniformData) == 16U);
    static_assert(std::is_standard_layout_v<PointLightUniformData>);
    static_assert(std::is_trivially_copyable_v<PointLightUniformData>);

    static_assert(sizeof(SpotLightUniformData) == 64U);
    static_assert(alignof(SpotLightUniformData) == 16U);
    static_assert(std::is_standard_layout_v<SpotLightUniformData>);
    static_assert(std::is_trivially_copyable_v<SpotLightUniformData>);

    static_assert(sizeof(LightingUniformData) == 496U);
    static_assert(alignof(LightingUniformData) == 16U);
    static_assert(std::is_standard_layout_v<LightingUniformData>);
    static_assert(std::is_trivially_copyable_v<LightingUniformData>);

    static_assert(sizeof(CameraUniformData) == 80U);
    static_assert(alignof(CameraUniformData) == 16U);
    static_assert(sizeof(ObjectUniformData) == 64U);
    static_assert(alignof(ObjectUniformData) == 16U);

    static_assert(std::is_standard_layout_v<CameraUniformData>);
    static_assert(std::is_trivially_copyable_v<CameraUniformData>);
    static_assert(std::is_standard_layout_v<ObjectUniformData>);
    static_assert(std::is_trivially_copyable_v<ObjectUniformData>);

    [[nodiscard]] bool BuildLightingUniformData(
        const LightingSettings& settings,
        LightingUniformData& output,
        std::string& error
    );

    [[nodiscard]] bool BuildCameraUniformData(
        const Math::Camera& camera,
        CameraUniformData& output,
        std::string& error
    );

    [[nodiscard]] bool BuildObjectUniformData(
        const Math::Transform3D& transform,
        ObjectUniformData& output,
        std::string& error
    );

    [[nodiscard]] bool WriteLightingUniformBuffer(
        IRenderDevice& device,
        BufferHandle buffer,
        std::uint64_t offset,
        const LightingSettings& settings,
        std::string& error
    );

    [[nodiscard]] bool WriteCameraUniformBuffer(
        IRenderDevice& device,
        BufferHandle buffer,
        std::uint64_t offset,
        const Math::Camera& camera,
        std::string& error
    );

    [[nodiscard]] bool WriteObjectUniformBuffer(
        IRenderDevice& device,
        BufferHandle buffer,
        std::uint64_t offset,
        const Math::Transform3D& transform,
        std::string& error
    );
}
