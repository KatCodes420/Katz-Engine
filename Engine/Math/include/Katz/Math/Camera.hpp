#pragma once

#include <Katz/Math/Transform3D.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace Katz::Math
{
    enum class CameraProjectionType : std::uint8_t
    {
        Perspective,
        Orthographic
    };

    struct CameraDesc final
    {
        Transform3D transform{};

        CameraProjectionType projectionType{
            CameraProjectionType::Perspective
        };

        // Perspective settings.
        float verticalFovRadians{1.0471975512F};
        float aspectRatio{16.0F / 9.0F};

        // Orthographic settings.
        float orthographicWidth{10.0F};
        float orthographicHeight{10.0F};

        float nearPlane{0.1F};
        float farPlane{1000.0F};
    };

    class Camera final
    {
    public:
        Camera() = default;

        [[nodiscard]] static std::optional<Camera> Create(
            const CameraDesc& desc,
            std::string& error
        );

        [[nodiscard]] bool IsValid() const noexcept;

        [[nodiscard]] bool SetTransform(
            const Transform3D& transform,
            std::string& error
        );

        [[nodiscard]] bool SetPerspective(
            float verticalFovRadians,
            float aspectRatio,
            float nearPlane,
            float farPlane,
            std::string& error
        );

        [[nodiscard]] bool SetOrthographic(
            float width,
            float height,
            float nearPlane,
            float farPlane,
            std::string& error
        );

        [[nodiscard]] Matrix4 GetViewMatrix() const noexcept;

        [[nodiscard]] Matrix4 GetProjectionMatrix() const noexcept;

        [[nodiscard]] Matrix4 GetViewProjectionMatrix() const noexcept;

        [[nodiscard]] Vector3 GetPosition() const noexcept;

        [[nodiscard]] Vector3 GetForward() const noexcept;

        [[nodiscard]] Vector3 GetRight() const noexcept;

        [[nodiscard]] Vector3 GetUp() const noexcept;

        [[nodiscard]] const CameraDesc& GetDesc() const noexcept;

    private:
        CameraDesc m_desc{};
    };
}
