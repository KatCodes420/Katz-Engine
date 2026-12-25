#include <Katz/Math/Math.hpp>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>

namespace
{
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
}

int main()
{
    using Katz::Math::Cross;
    using Katz::Math::Dot;
    using Katz::Math::Length;
    using Katz::Math::Matrix4;
    using Katz::Math::Normalize;
    using Katz::Math::Quaternion;
    using Katz::Math::Transform3D;
    using Katz::Math::TryNormalize;
    using Katz::Math::Vector3;

    const Vector3 xAxis{1.0F, 0.0F, 0.0F};
    const Vector3 yAxis{0.0F, 1.0F, 0.0F};
    const Vector3 zAxis{0.0F, 0.0F, 1.0F};

    if (!Check(
        Dot(xAxis, yAxis) == 0.0F &&
        Cross(xAxis, yAxis) == zAxis,
        "Vector dot and cross products should be correct."
    ))
        return EXIT_FAILURE;

    if (!Check(
        NearlyEqual(Length(Vector3{3.0F, 4.0F, 0.0F}), 5.0F),
        "Vector length should be correct."
    ))
        return EXIT_FAILURE;

    const Vector3 normalized = Normalize({0.0F, 3.0F, 4.0F});

    if (!Check(
        NearlyEqual(Length(normalized), 1.0F),
        "Vector normalization should produce unit length."
    ))
        return EXIT_FAILURE;

    Vector3 ignored{};
    if (!Check(
        !TryNormalize({}, ignored),
        "Zero-length vectors must not normalize successfully."
    ))
        return EXIT_FAILURE;

    if (!Check(
        Normalize({}).x == 0.0F &&
        Normalize({}).y == 0.0F &&
        Normalize({}).z == 0.0F,
        "Normalizing a zero vector should return zero."
    ))
        return EXIT_FAILURE;

    const float halfPi = std::numbers::pi_v<float> * 0.5F;
    const Quaternion quarterTurn =
        Quaternion::FromAxisAngle(zAxis, halfPi);

    const Vector3 rotated = quarterTurn.Rotate(xAxis);

    if (!Check(
        NearlyEqual(rotated.x, 0.0F) &&
        NearlyEqual(rotated.y, 1.0F) &&
        NearlyEqual(rotated.z, 0.0F),
        "Quaternion rotation should rotate the X axis onto the Y axis."
    ))
        return EXIT_FAILURE;

    const Quaternion eulerRotation =
        Quaternion::FromEulerRadians({0.0F, halfPi, 0.0F});

    if (!Check(
        eulerRotation.IsValid() &&
        NearlyEqual(
            Length(eulerRotation.Rotate({0.0F, 0.0F, -1.0F})),
            1.0F
        ),
        "Euler quaternion construction should produce a valid rotation."
    ))
        return EXIT_FAILURE;

    const Matrix4 identity = Matrix4::Identity();
    const Matrix4 translation =
        Matrix4::Translation({3.0F, 4.0F, 5.0F});

    if (!Check(
        (identity * translation).TransformPoint({1.0F, 2.0F, 3.0F}) ==
            Vector3{4.0F, 6.0F, 8.0F},
        "Identity multiplication and translation should be correct."
    ))
        return EXIT_FAILURE;

    Transform3D transform;
    transform.position = {3.0F, 4.0F, 5.0F};
    transform.rotation = quarterTurn;
    transform.scale = {2.0F, 2.0F, 2.0F};

    const Vector3 transformedPoint =
        transform.GetMatrix().TransformPoint({1.0F, 0.0F, 0.0F});

    if (!Check(
        NearlyEqual(transformedPoint.x, 3.0F) &&
        NearlyEqual(transformedPoint.y, 6.0F) &&
        NearlyEqual(transformedPoint.z, 5.0F),
        "Transform matrix should apply scale, rotation, then translation."
    ))
        return EXIT_FAILURE;

    if (!Check(
        transform.IsValid(),
        "A finite transform with a valid quaternion should be valid."
    ))
        return EXIT_FAILURE;

    Transform3D invalidTransform;
    invalidTransform.rotation = {0.0F, 0.0F, 0.0F, 0.0F};

    if (!Check(
        !invalidTransform.IsValid(),
        "A zero-length quaternion must make a transform invalid."
    ))
        return EXIT_FAILURE;

    const Matrix4 perspective = Matrix4::PerspectiveRH_ZO(
        halfPi,
        1.0F,
        0.1F,
        100.0F
    );

    const auto nearClip = perspective.Transform({
        0.0F, 0.0F, -0.1F, 1.0F
    });

    const auto farClip = perspective.Transform({
        0.0F, 0.0F, -100.0F, 1.0F
    });

    if (!Check(
        NearlyEqual(nearClip.z / nearClip.w, 0.0F) &&
        NearlyEqual(farClip.z / farClip.w, 1.0F),
        "Perspective depth should map near and far planes to zero and one."
    ))
        return EXIT_FAILURE;

    const Matrix4 orthographic = Matrix4::OrthographicRH_ZO(
        10.0F,
        10.0F,
        0.1F,
        100.0F
    );

    const auto orthoNear = orthographic.Transform({
        0.0F, 0.0F, -0.1F, 1.0F
    });

    const auto orthoFar = orthographic.Transform({
        0.0F, 0.0F, -100.0F, 1.0F
    });

    if (!Check(
        NearlyEqual(orthoNear.z, 0.0F) &&
        NearlyEqual(orthoFar.z, 1.0F),
        "Orthographic depth should map near and far planes to zero and one."
    ))
        return EXIT_FAILURE;

    // Camera creation, view, projection, and frustum validation.
    Katz::Math::CameraDesc cameraDesc;
    cameraDesc.transform.position = {0.0F, 0.0F, 5.0F};
    cameraDesc.verticalFovRadians = halfPi;
    cameraDesc.aspectRatio = 1.0F;
    cameraDesc.nearPlane = 0.1F;
    cameraDesc.farPlane = 100.0F;

    std::string cameraError;
    auto camera = Katz::Math::Camera::Create(
        cameraDesc,
        cameraError
    );

    if (!Check(
        camera.has_value() && camera->IsValid(),
        "A valid perspective camera should be created."
    ))
        return EXIT_FAILURE;

    const auto cameraOrigin =
        camera->GetViewMatrix().TransformPoint({0.0F, 0.0F, 0.0F});

    if (!Check(
        NearlyEqual(cameraOrigin.x, 0.0F) &&
        NearlyEqual(cameraOrigin.y, 0.0F) &&
        NearlyEqual(cameraOrigin.z, -5.0F),
        "Camera view matrix should transform world origin into camera space."
    ))
        return EXIT_FAILURE;

    if (!Check(
        camera->GetForward() == Vector3{0.0F, 0.0F, -1.0F} &&
        camera->GetRight() == Vector3{1.0F, 0.0F, 0.0F} &&
        camera->GetUp() == Vector3{0.0F, 1.0F, 0.0F},
        "Identity camera rotation should use right-handed camera axes."
    ))
        return EXIT_FAILURE;

    if (!Check(
        camera->GetViewProjectionMatrix().IsFinite(),
        "Camera view-projection matrix should be finite."
    ))
        return EXIT_FAILURE;

    Katz::Math::CameraDesc invalidCameraDesc = cameraDesc;
    invalidCameraDesc.verticalFovRadians = 0.0F;

    if (!Check(
        !Katz::Math::Camera::Create(
            invalidCameraDesc,
            cameraError
        ).has_value(),
        "Perspective cameras must reject zero field of view."
    ))
        return EXIT_FAILURE;

    invalidCameraDesc = cameraDesc;
    invalidCameraDesc.aspectRatio = 0.0F;

    if (!Check(
        !Katz::Math::Camera::Create(
            invalidCameraDesc,
            cameraError
        ).has_value(),
        "Perspective cameras must reject zero aspect ratio."
    ))
        return EXIT_FAILURE;

    invalidCameraDesc = cameraDesc;
    invalidCameraDesc.nearPlane = invalidCameraDesc.farPlane;

    if (!Check(
        !Katz::Math::Camera::Create(
            invalidCameraDesc,
            cameraError
        ).has_value(),
        "Cameras must reject an invalid near/far plane range."
    ))
        return EXIT_FAILURE;

    invalidCameraDesc = cameraDesc;
    invalidCameraDesc.projectionType =
        static_cast<Katz::Math::CameraProjectionType>(255U);

    if (!Check(
        !Katz::Math::Camera::Create(
            invalidCameraDesc,
            cameraError
        ).has_value(),
        "Unsupported camera projection modes must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !camera->SetPerspective(
            0.0F, 1.0F, 0.1F, 100.0F, cameraError
        ) &&
        camera->GetDesc().verticalFovRadians == halfPi,
        "Invalid perspective updates must preserve camera state."
    ))
        return EXIT_FAILURE;

    if (!Check(
        camera->SetOrthographic(
            20.0F, 10.0F, 0.1F, 100.0F, cameraError
        ) &&
        camera->GetDesc().projectionType ==
            Katz::Math::CameraProjectionType::Orthographic,
        "A valid orthographic camera update should succeed."
    ))
        return EXIT_FAILURE;

    const auto orthoViewProjection =
        camera->GetViewProjectionMatrix();

    if (!Check(
        orthoViewProjection.IsFinite(),
        "Orthographic camera view-projection should be finite."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !camera->SetOrthographic(
            0.0F, 10.0F, 0.1F, 100.0F, cameraError
        ) &&
        camera->GetDesc().orthographicWidth == 20.0F,
        "Invalid orthographic updates must preserve camera state."
    ))
        return EXIT_FAILURE;

    Katz::Math::Transform3D invalidCameraTransform;
    invalidCameraTransform.rotation = {0.0F, 0.0F, 0.0F, 0.0F};

    if (!Check(
        !camera->SetTransform(invalidCameraTransform, cameraError),
        "Camera must reject invalid transform rotations."
    ))
        return EXIT_FAILURE;

    if (!Check(
        perspective.IsFinite() &&
        orthographic.IsFinite(),
        "Projection matrices should contain only finite values."
    ))
        return EXIT_FAILURE;

    // Delta-time-aware camera movement and look controls.
    Katz::Math::CameraDesc controlledCameraDesc{};
    auto controlledCamera = Katz::Math::Camera::Create(
        controlledCameraDesc,
        cameraError
    );

    if (!Check(
        controlledCamera.has_value(),
        "Camera controller test camera should be valid."
    ))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerSettings controllerSettings{};
    controllerSettings.movementSpeed = 2.0F;
    controllerSettings.lookSensitivity = 0.1F;
    controllerSettings.maximumPitchRadians = 1.4F;
    controllerSettings.maximumDeltaSeconds = 0.25F;

    Katz::Math::CameraController cameraController(controllerSettings);

    if (!Check(
        cameraController.IsValid(),
        "Camera controller should accept valid settings."
    ))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerInput forwardInput{};
    forwardInput.movement.z = 1.0F;

    if (!Check(
        cameraController.Update(
            *controlledCamera,
            forwardInput,
            0.25F,
            cameraError
        ) &&
        NearlyEqual(controlledCamera->GetPosition().z, -0.5F),
        "Camera forward movement should scale with delta time."
    ))
        return EXIT_FAILURE;

    if (!Check(
        cameraController.Update(
            *controlledCamera,
            forwardInput,
            1.0F,
            cameraError
        ) &&
        NearlyEqual(controlledCamera->GetPosition().z, -1.0F),
        "Camera movement should clamp unusually long frame deltas."
    ))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerInput lookInput{};
    lookInput.lookDeltaX = -1.0F;
    lookInput.lookDeltaY = -1.0F;

    if (!Check(
        cameraController.Update(
            *controlledCamera,
            lookInput,
            0.0F,
            cameraError
        ) &&
        controlledCamera->GetForward().x < -0.05F &&
        controlledCamera->GetForward().y > 0.05F,
        "Camera look input should apply yaw and pitch without frame-time scaling."
    ))
        return EXIT_FAILURE;

    // Editor flight mode must allow vertical rotations beyond 180 degrees.
    Katz::Math::CameraControllerSettings fullPitchSettings =
        controllerSettings;
    fullPitchSettings.lookSensitivity = 1.57079632679F;
    fullPitchSettings.allowFullPitchRotation = true;

    Katz::Math::CameraController fullPitchController(fullPitchSettings);

    Katz::Math::CameraDesc fullPitchDesc{};
    auto fullPitchCamera = Katz::Math::Camera::Create(
        fullPitchDesc,
        cameraError
    );

    if (!Check(
        fullPitchController.IsValid() && fullPitchCamera.has_value(),
        "Full-pitch camera controller and test camera should be valid."
    ))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerInput fullPitchInput{};
    fullPitchInput.lookDeltaY = -1.0F;

    bool completedHalfTurn = true;
    for (int step = 0; step < 2; ++step)
    {
        completedHalfTurn =
            completedHalfTurn &&
            fullPitchController.Update(
                *fullPitchCamera,
                fullPitchInput,
                0.0F,
                cameraError
            );
    }

    if (!Check(
        completedHalfTurn &&
        fullPitchCamera->GetForward().z > 0.99F,
        "Editor camera should rotate through 180 degrees vertically."
    ))
        return EXIT_FAILURE;

    bool completedFullTurn = true;
    for (int step = 0; step < 2; ++step)
    {
        completedFullTurn =
            completedFullTurn &&
            fullPitchController.Update(
                *fullPitchCamera,
                fullPitchInput,
                0.0F,
                cameraError
            );
    }

    if (!Check(
        completedFullTurn &&
        fullPitchCamera->GetForward().z < -0.99F,
        "Editor camera should complete a full 360-degree vertical rotation."
    ))
        return EXIT_FAILURE;

    const Katz::Math::Transform3D transformBeforeInvalidDelta =
        controlledCamera->GetDesc().transform;

    if (!Check(
        !cameraController.Update(
            *controlledCamera,
            forwardInput,
            -0.1F,
            cameraError
        ) &&
        controlledCamera->GetDesc().transform.position ==
            transformBeforeInvalidDelta.position &&
        controlledCamera->GetDesc().transform.rotation ==
            transformBeforeInvalidDelta.rotation,
        "Negative camera delta time must be rejected without changing the camera."
    ))
        return EXIT_FAILURE;


    // Simulated mouse-look tests: no physical mouse is required.
    Katz::Math::CameraDesc horizontalDesc{};
    auto horizontalCamera = Katz::Math::Camera::Create(horizontalDesc, cameraError);

    if (!Check(horizontalCamera.has_value(), "Horizontal look camera should be valid."))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerInput mouseRight{};
    mouseRight.lookDeltaX = 10.0F;

    if (!Check(
        cameraController.Update(*horizontalCamera, mouseRight, 0.0F, cameraError) &&
        horizontalCamera->GetForward().x > 0.05F,
        "Moving the mouse right should turn the camera toward +X."
    ))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerInput mouseLeft{};
    mouseLeft.lookDeltaX = -20.0F;

    if (!Check(
        cameraController.Update(*horizontalCamera, mouseLeft, 0.0F, cameraError) &&
        horizontalCamera->GetForward().x < -0.05F,
        "Moving the mouse left should turn the camera toward -X."
    ))
        return EXIT_FAILURE;

    Katz::Math::CameraDesc verticalDesc{};
    auto verticalCamera = Katz::Math::Camera::Create(verticalDesc, cameraError);

    if (!Check(verticalCamera.has_value(), "Vertical look camera should be valid."))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerInput mouseDown{};
    mouseDown.lookDeltaY = 10.0F;

    if (!Check(
        cameraController.Update(*verticalCamera, mouseDown, 0.0F, cameraError) &&
        verticalCamera->GetForward().y < -0.05F,
        "Moving the mouse down should turn the camera downward."
    ))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerInput mouseUp{};
    mouseUp.lookDeltaY = -20.0F;

    if (!Check(
        cameraController.Update(*verticalCamera, mouseUp, 0.0F, cameraError) &&
        verticalCamera->GetForward().y > 0.05F,
        "Moving the mouse up should turn the camera upward."
    ))
        return EXIT_FAILURE;

    // Simulated WASD and vertical movement.
    Katz::Math::CameraDesc movementDesc{};
    auto movementCamera = Katz::Math::Camera::Create(movementDesc, cameraError);

    if (!Check(movementCamera.has_value(), "Movement camera should be valid."))
        return EXIT_FAILURE;

    Katz::Math::CameraControllerInput movement{};
    movement.movement.z = 1.0F;

    if (!Check(
        cameraController.Update(*movementCamera, movement, 0.25F, cameraError) &&
        NearlyEqual(movementCamera->GetPosition().z, -0.5F),
        "W should move the camera forward."
    ))
        return EXIT_FAILURE;

    movement = {};
    movement.movement.z = -1.0F;

    if (!Check(
        cameraController.Update(*movementCamera, movement, 0.25F, cameraError) &&
        NearlyEqual(movementCamera->GetPosition().z, 0.0F),
        "S should move the camera backward."
    ))
        return EXIT_FAILURE;

    movement = {};
    movement.movement.x = 1.0F;

    if (!Check(
        cameraController.Update(*movementCamera, movement, 0.25F, cameraError) &&
        NearlyEqual(movementCamera->GetPosition().x, 0.5F),
        "D should move the camera right."
    ))
        return EXIT_FAILURE;

    movement = {};
    movement.movement.x = -1.0F;

    if (!Check(
        cameraController.Update(*movementCamera, movement, 0.25F, cameraError) &&
        NearlyEqual(movementCamera->GetPosition().x, 0.0F),
        "A should move the camera left."
    ))
        return EXIT_FAILURE;

    movement = {};
    movement.movement.y = 1.0F;

    if (!Check(
        cameraController.Update(*movementCamera, movement, 0.25F, cameraError) &&
        NearlyEqual(movementCamera->GetPosition().y, 0.5F),
        "Space should move the camera upward."
    ))
        return EXIT_FAILURE;

    movement = {};
    movement.movement.y = -1.0F;

    if (!Check(
        cameraController.Update(*movementCamera, movement, 0.25F, cameraError) &&
        NearlyEqual(movementCamera->GetPosition().y, 0.0F),
        "Shift should move the camera downward."
    ))
        return EXIT_FAILURE;

    std::cout << "[PASS] Math vector, quaternion, transform, camera and matrix tests.\n";
    return EXIT_SUCCESS;
}
