#include <Katz/Math/Camera.hpp>

#include <cmath>
#include <numbers>

namespace Katz::Math
{
    namespace
    {
        [[nodiscard]] bool ValidateCameraDesc(
            const CameraDesc& desc,
            std::string& error
        )
        {
            error.clear();

            if (!desc.transform.IsValid())
            {
                error = "Camera transform is invalid.";
                return false;
            }

            if (!std::isfinite(desc.nearPlane) ||
                !std::isfinite(desc.farPlane) ||
                desc.farPlane <= desc.nearPlane)
            {
                error = "Camera far plane must be greater than its near plane.";
                return false;
            }

            Matrix4 projection;

            switch (desc.projectionType)
            {
                case CameraProjectionType::Perspective:
                {
                    if (!std::isfinite(desc.verticalFovRadians) ||
                        desc.verticalFovRadians <= 0.0F ||
                        desc.verticalFovRadians >=
                            std::numbers::pi_v<float>)
                    {
                        error = "Camera vertical field of view must be between zero and pi.";
                        return false;
                    }

                    if (!std::isfinite(desc.aspectRatio) ||
                        desc.aspectRatio <= 0.0F ||
                        desc.nearPlane <= 0.0F)
                    {
                        error = "Perspective camera aspect ratio and near plane must be positive.";
                        return false;
                    }

                    projection = Matrix4::PerspectiveRH_ZO(
                        desc.verticalFovRadians,
                        desc.aspectRatio,
                        desc.nearPlane,
                        desc.farPlane
                    );
                    break;
                }

                case CameraProjectionType::Orthographic:
                {
                    if (!std::isfinite(desc.orthographicWidth) ||
                        !std::isfinite(desc.orthographicHeight) ||
                        desc.orthographicWidth <= 0.0F ||
                        desc.orthographicHeight <= 0.0F ||
                        desc.nearPlane < 0.0F)
                    {
                        error = "Orthographic camera dimensions must be positive and near plane non-negative.";
                        return false;
                    }

                    projection = Matrix4::OrthographicRH_ZO(
                        desc.orthographicWidth,
                        desc.orthographicHeight,
                        desc.nearPlane,
                        desc.farPlane
                    );
                    break;
                }

                default:
                    error = "Unsupported camera projection type.";
                    return false;
            }

            if (!projection.IsFinite())
            {
                error = "Camera projection contains non-finite values.";
                return false;
            }

            return true;
        }
    }

    std::optional<Camera> Camera::Create(
        const CameraDesc& desc,
        std::string& error
    )
    {
        if (!ValidateCameraDesc(desc, error))
        {
            return std::nullopt;
        }

        Camera camera;
        camera.m_desc = desc;
        return camera;
    }

    bool Camera::IsValid() const noexcept
    {
        std::string error;
        return ValidateCameraDesc(m_desc, error);
    }

    bool Camera::SetTransform(
        const Transform3D& transform,
        std::string& error
    )
    {
        error.clear();

        if (!transform.IsValid())
        {
            error = "Camera transform is invalid.";
            return false;
        }

        m_desc.transform = transform;
        return true;
    }

    bool Camera::SetPerspective(
        float verticalFovRadians,
        float aspectRatio,
        float nearPlane,
        float farPlane,
        std::string& error
    )
    {
        CameraDesc candidate = m_desc;
        candidate.projectionType = CameraProjectionType::Perspective;
        candidate.verticalFovRadians = verticalFovRadians;
        candidate.aspectRatio = aspectRatio;
        candidate.nearPlane = nearPlane;
        candidate.farPlane = farPlane;

        if (!ValidateCameraDesc(candidate, error))
        {
            return false;
        }

        m_desc = candidate;
        return true;
    }

    bool Camera::SetOrthographic(
        float width,
        float height,
        float nearPlane,
        float farPlane,
        std::string& error
    )
    {
        CameraDesc candidate = m_desc;
        candidate.projectionType = CameraProjectionType::Orthographic;
        candidate.orthographicWidth = width;
        candidate.orthographicHeight = height;
        candidate.nearPlane = nearPlane;
        candidate.farPlane = farPlane;

        if (!ValidateCameraDesc(candidate, error))
        {
            return false;
        }

        m_desc = candidate;
        return true;
    }

    Matrix4 Camera::GetViewMatrix() const noexcept
    {
        const Vector3 inversePosition{
            -m_desc.transform.position.x,
            -m_desc.transform.position.y,
            -m_desc.transform.position.z
        };

        return Matrix4::Rotation(
            m_desc.transform.rotation.Conjugate()
        ) * Matrix4::Translation(inversePosition);
    }

    Matrix4 Camera::GetProjectionMatrix() const noexcept
    {
        if (m_desc.projectionType ==
            CameraProjectionType::Perspective)
        {
            return Matrix4::PerspectiveRH_ZO(
                m_desc.verticalFovRadians,
                m_desc.aspectRatio,
                m_desc.nearPlane,
                m_desc.farPlane
            );
        }

        return Matrix4::OrthographicRH_ZO(
            m_desc.orthographicWidth,
            m_desc.orthographicHeight,
            m_desc.nearPlane,
            m_desc.farPlane
        );
    }

    Matrix4 Camera::GetViewProjectionMatrix() const noexcept
    {
        return GetProjectionMatrix() * GetViewMatrix();
    }

    Vector3 Camera::GetPosition() const noexcept
    {
        return m_desc.transform.position;
    }

    Vector3 Camera::GetForward() const noexcept
    {
        return m_desc.transform.rotation.Rotate({
            0.0F, 0.0F, -1.0F
        });
    }

    Vector3 Camera::GetRight() const noexcept
    {
        return m_desc.transform.rotation.Rotate({
            1.0F, 0.0F, 0.0F
        });
    }

    Vector3 Camera::GetUp() const noexcept
    {
        return m_desc.transform.rotation.Rotate({
            0.0F, 1.0F, 0.0F
        });
    }

    const CameraDesc& Camera::GetDesc() const noexcept
    {
        return m_desc;
    }
}
