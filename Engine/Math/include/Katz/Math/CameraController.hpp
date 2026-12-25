#pragma once

#include <Katz/Math/Camera.hpp>

#include <string>

namespace Katz::Math
{
    // Platform-independent input for a camera update.
    // Movement X is local right, Y is world up, and Z is local forward.
    // Look deltas are relative mouse-style deltas.
    struct CameraControllerInput final
    {
        Vector3 movement{};
        float lookDeltaX{0.0F};
        float lookDeltaY{0.0F};
    };

    struct CameraControllerSettings final
    {
        float movementSpeed{5.0F};
        float lookSensitivity{0.0025F};
        float maximumPitchRadians{1.55334306F};
        float maximumDeltaSeconds{0.1F};

        // When enabled, pitch is accumulated without the FPS-style
        // horizon clamp, allowing editor-style full vertical rotation.
        bool allowFullPitchRotation{false};
    };

    // Applies movement and yaw/pitch input to a perspective or
    // orthographic camera. Input backends can translate keyboard/mouse
    // events into CameraControllerInput without coupling Math to a platform.
    class CameraController final
    {
    public:
        explicit CameraController(
            CameraControllerSettings settings = {}
        ) noexcept;

        [[nodiscard]] bool IsValid() const noexcept;

        [[nodiscard]] bool Update(
            Camera& camera,
            const CameraControllerInput& input,
            float deltaSeconds,
            std::string& error
        ) const;

        [[nodiscard]] const CameraControllerSettings&
        GetSettings() const noexcept;

    private:
        CameraControllerSettings m_settings{};
    };
}
