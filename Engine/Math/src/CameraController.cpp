#include <Katz/Math/CameraController.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Katz::Math
{
    CameraController::CameraController(
        CameraControllerSettings settings
    ) noexcept
        : m_settings(settings)
    {
    }

    bool CameraController::IsValid() const noexcept
    {
        return
            std::isfinite(m_settings.movementSpeed) &&
            m_settings.movementSpeed >= 0.0F &&
            std::isfinite(m_settings.lookSensitivity) &&
            m_settings.lookSensitivity >= 0.0F &&
            std::isfinite(m_settings.maximumPitchRadians) &&
            m_settings.maximumPitchRadians > 0.0F &&
            m_settings.maximumPitchRadians <
                (std::numbers::pi_v<float> * 0.5F) &&
            std::isfinite(m_settings.maximumDeltaSeconds) &&
            m_settings.maximumDeltaSeconds > 0.0F;
    }

    bool CameraController::Update(
        Camera& camera,
        const CameraControllerInput& input,
        float deltaSeconds,
        std::string& error
    ) const
    {
        error.clear();

        if (!IsValid())
        {
            error = "Camera controller settings are invalid.";
            return false;
        }

        if (!camera.IsValid())
        {
            error = "Cannot control an invalid camera.";
            return false;
        }

        if (!IsFinite(input.movement) ||
            !std::isfinite(input.lookDeltaX) ||
            !std::isfinite(input.lookDeltaY))
        {
            error = "Camera controller input must contain finite values.";
            return false;
        }

        if (!std::isfinite(deltaSeconds) || deltaSeconds < 0.0F)
        {
            error = "Camera controller delta time must be finite and non-negative.";
            return false;
        }

        const float yawRadians =
            -input.lookDeltaX * m_settings.lookSensitivity;
        const float pitchRadians =
            -input.lookDeltaY * m_settings.lookSensitivity;

        if (!std::isfinite(yawRadians) ||
            !std::isfinite(pitchRadians))
        {
            error = "Camera look input exceeds the supported range.";
            return false;
        }

        constexpr Vector3 worldUp{0.0F, 1.0F, 0.0F};
        constexpr Vector3 localRight{1.0F, 0.0F, 0.0F};
        constexpr Vector3 localForward{0.0F, 0.0F, -1.0F};

        const Quaternion currentRotation =
            camera.GetDesc().transform.rotation.Normalized();

        const Quaternion yawRotation =
            Quaternion::FromAxisAngle(worldUp, yawRadians);

        const Quaternion yawedRotation =
            (yawRotation * currentRotation).Normalized();

        const Vector3 yawedForward =
            yawedRotation.Rotate(localForward);

        Quaternion updatedRotation{};

        if (m_settings.allowFullPitchRotation)
        {
            // Apply pitch incrementally around the camera's local right
            // axis. Unlike an asin-based pitch angle, this can pass
            // through 90, 180, 270 and 360 degrees without wrapping.
            const Quaternion pitchRotation =
                Quaternion::FromAxisAngle(localRight, pitchRadians);

            updatedRotation =
                (yawedRotation * pitchRotation).Normalized();
        }
        else
        {
            // Conventional FPS camera: prevent looking beyond the horizon.
            const float currentPitch = std::asin(
                std::clamp(yawedForward.y, -1.0F, 1.0F)
            );

            const float targetPitch = std::clamp(
                currentPitch + pitchRadians,
                -m_settings.maximumPitchRadians,
                m_settings.maximumPitchRadians
            );

            const Quaternion pitchRotation =
                Quaternion::FromAxisAngle(
                    localRight,
                    targetPitch - currentPitch
                );

            updatedRotation =
                (yawedRotation * pitchRotation).Normalized();
        }

        Vector3 movementDirection =
            updatedRotation.Rotate(localRight) * input.movement.x +
            worldUp * input.movement.y +
            updatedRotation.Rotate(localForward) * input.movement.z;

        if (!IsFinite(movementDirection))
        {
            error = "Camera movement direction is not finite.";
            return false;
        }

        const float movementLengthSquared =
            LengthSquared(movementDirection);

        if (!std::isfinite(movementLengthSquared))
        {
            error = "Camera movement magnitude is out of range.";
            return false;
        }

        // Normalize diagonal input while preserving analog input below 1.
        if (movementLengthSquared > 1.0F)
        {
            movementDirection = Normalize(movementDirection);
        }

        const float clampedDelta = std::min(
            deltaSeconds,
            m_settings.maximumDeltaSeconds
        );

        Transform3D updatedTransform = camera.GetDesc().transform;
        updatedTransform.rotation = updatedRotation;
        updatedTransform.position =
            updatedTransform.position +
            movementDirection *
                (m_settings.movementSpeed * clampedDelta);

        if (!updatedTransform.IsValid())
        {
            error = "Camera controller produced an invalid transform.";
            return false;
        }

        return camera.SetTransform(updatedTransform, error);
    }

    const CameraControllerSettings&
    CameraController::GetSettings() const noexcept
    {
        return m_settings;
    }
}
