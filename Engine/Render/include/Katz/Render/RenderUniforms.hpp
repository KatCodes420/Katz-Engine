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

    // Three std140-compatible vec4 values for the fragment shader.
    struct alignas(16) LightingUniformData final
    {
        std::array<float, 4U> lightDirection{};
        std::array<float, 4U> lightColorIntensity{};
        std::array<float, 4U> surfaceResponse{};
    };

    // CPU-side lighting configuration. Direction is normalized when packed.
    struct LightingSettings final
    {
        Math::Vector3 lightDirection{-0.45F, 0.80F, 0.60F};
        Math::Vector3 lightColor{1.0F, 1.0F, 1.0F};
        float lightIntensity{0.78F};
        float ambientStrength{0.22F};
        float diffuseStrength{1.0F};
    };

    static_assert(sizeof(LightingUniformData) == 48U);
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
