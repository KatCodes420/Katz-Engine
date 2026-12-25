#pragma once

#include <Katz/Math/Camera.hpp>
#include <Katz/Math/Transform3D.hpp>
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

    static_assert(sizeof(CameraUniformData) == 80U);
    static_assert(alignof(CameraUniformData) == 16U);
    static_assert(sizeof(ObjectUniformData) == 64U);
    static_assert(alignof(ObjectUniformData) == 16U);

    static_assert(std::is_standard_layout_v<CameraUniformData>);
    static_assert(std::is_trivially_copyable_v<CameraUniformData>);
    static_assert(std::is_standard_layout_v<ObjectUniformData>);
    static_assert(std::is_trivially_copyable_v<ObjectUniformData>);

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
