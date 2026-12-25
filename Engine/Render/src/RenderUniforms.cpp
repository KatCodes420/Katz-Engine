#include <Katz/Render/RenderUniforms.hpp>

#include <span>
#include <cmath>

namespace Katz::Render
{
    namespace
    {
        template<typename T>
        [[nodiscard]] bool WriteUniformData(
            IRenderDevice& device,
            BufferHandle handle,
            std::uint64_t offset,
            const T& data,
            std::string& error
        )
        {
            error.clear();

            if (!device.IsInitialized())
            {
                error = "Render device is not initialized.";
                return false;
            }

            if (!handle.IsValid() || !device.IsBufferValid(handle))
            {
                error = "Invalid or stale uniform buffer handle.";
                return false;
            }

            const auto bufferDesc = device.GetBufferDesc(handle);

            if (!bufferDesc.has_value() ||
                bufferDesc->usage != BufferUsage::Uniform)
            {
                error = "Uniform data requires a buffer with uniform usage.";
                return false;
            }

            constexpr std::uint64_t dataSize =
                static_cast<std::uint64_t>(sizeof(T));

            if (offset > bufferDesc->sizeBytes ||
                dataSize > bufferDesc->sizeBytes - offset)
            {
                error = "Uniform data exceeds buffer capacity.";
                return false;
            }

            const auto bytes = std::as_bytes(
                std::span<const T>(&data, 1U)
            );

            return device.WriteBuffer(handle, offset, bytes, error);
        }
    }

    bool BuildCameraUniformData(
        const Math::Camera& camera,
        CameraUniformData& output,
        std::string& error
    )
    {
        error.clear();

        if (!camera.IsValid())
        {
            error = "Cannot build camera uniform data from an invalid camera.";
            return false;
        }

        const Math::Matrix4 viewProjection =
            camera.GetViewProjectionMatrix();

        if (!viewProjection.IsFinite())
        {
            error = "Camera view-projection matrix is not finite.";
            return false;
        }

        CameraUniformData candidate;
        candidate.viewProjection = viewProjection.Data();

        // Vulkan uses a top-left framebuffer origin with a positive-height
        // viewport. Flip clip-space Y so engine world-up appears upward.
        // Matrix4 is column-major, so row 1 occupies indices 1, 5, 9, 13.
        candidate.viewProjection[1U] = -candidate.viewProjection[1U];
        candidate.viewProjection[5U] = -candidate.viewProjection[5U];
        candidate.viewProjection[9U] = -candidate.viewProjection[9U];
        candidate.viewProjection[13U] = -candidate.viewProjection[13U];

        const Math::Vector3 position = camera.GetPosition();
        candidate.cameraPosition = {
            position.x,
            position.y,
            position.z,
            1.0F
        };

        output = candidate;
        return true;
    }

    bool BuildObjectUniformData(
        const Math::Transform3D& transform,
        ObjectUniformData& output,
        std::string& error
    )
    {
        error.clear();

        if (!transform.IsValid())
        {
            error = "Cannot build object uniform data from an invalid transform.";
            return false;
        }

        const Math::Matrix4 model = transform.GetMatrix();

        if (!model.IsFinite())
        {
            error = "Object model matrix is not finite.";
            return false;
        }

        ObjectUniformData candidate;
        candidate.model = model.Data();

        output = candidate;
        return true;
    }

    bool BuildLightingUniformData(
        const LightingSettings& settings,
        LightingUniformData& output,
        std::string& error
    )
    {
        error.clear();

        if (settings.pointLightCount > MaximumPointLights)
        {
            error = "Point light count exceeds the supported maximum.";
            return false;
        }

        if (settings.spotLightCount > MaximumSpotLights)
        {
            error = "Spotlight count exceeds the supported maximum.";
            return false;
        }

        const Math::Vector3& direction = settings.lightDirection;
        const Math::Vector3& color = settings.lightColor;

        if (!std::isfinite(direction.x) ||
            !std::isfinite(direction.y) ||
            !std::isfinite(direction.z) ||
            !std::isfinite(color.x) ||
            !std::isfinite(color.y) ||
            !std::isfinite(color.z) ||
            !std::isfinite(settings.lightIntensity) ||
            !std::isfinite(settings.ambientStrength) ||
            !std::isfinite(settings.diffuseStrength))
        {
            error = "Lighting settings must contain only finite values.";
            return false;
        }

        if (color.x < 0.0F || color.y < 0.0F || color.z < 0.0F ||
            settings.lightIntensity < 0.0F)
        {
            error = "Light color and intensity cannot be negative.";
            return false;
        }

        if (settings.ambientStrength < 0.0F ||
            settings.ambientStrength > 1.0F ||
            settings.diffuseStrength < 0.0F ||
            settings.diffuseStrength > 1.0F)
        {
            error = "Ambient and diffuse strengths must be in the range [0, 1].";
            return false;
        }

        for (std::size_t index = 0U;
             index < settings.pointLightCount;
             ++index)
        {
            const PointLightSettings& point = settings.pointLights[index];
            const Math::Vector3& position = point.position;
            const Math::Vector3& pointColor = point.color;

            if (!std::isfinite(position.x) ||
                !std::isfinite(position.y) ||
                !std::isfinite(position.z) ||
                !std::isfinite(pointColor.x) ||
                !std::isfinite(pointColor.y) ||
                !std::isfinite(pointColor.z) ||
                !std::isfinite(point.intensity) ||
                !std::isfinite(point.range) ||
                !std::isfinite(point.attenuationConstant) ||
                !std::isfinite(point.attenuationLinear) ||
                !std::isfinite(point.attenuationQuadratic))
            {
                error = "Point light settings must contain only finite values.";
                return false;
            }

            if (pointColor.x < 0.0F ||
                pointColor.y < 0.0F ||
                pointColor.z < 0.0F ||
                point.intensity < 0.0F ||
                point.range <= 0.0F)
            {
                error = "Point light color and intensity must be non-negative and range must be positive.";
                return false;
            }

            if (point.attenuationConstant < 0.0F ||
                point.attenuationLinear < 0.0F ||
                point.attenuationQuadratic < 0.0F ||
                (point.attenuationConstant == 0.0F &&
                 point.attenuationLinear == 0.0F &&
                 point.attenuationQuadratic == 0.0F))
            {
                error = "Point light attenuation must have non-negative coefficients and at least one positive coefficient.";
                return false;
            }
        }

        for (std::size_t index = 0U;
             index < settings.spotLightCount;
             ++index)
        {
            const SpotLightSettings& spot = settings.spotLights[index];
            const Math::Vector3& position = spot.position;
            const Math::Vector3& spotDirection = spot.direction;
            const Math::Vector3& spotColor = spot.color;

            if (!std::isfinite(position.x) ||
                !std::isfinite(position.y) ||
                !std::isfinite(position.z) ||
                !std::isfinite(spotDirection.x) ||
                !std::isfinite(spotDirection.y) ||
                !std::isfinite(spotDirection.z) ||
                !std::isfinite(spotColor.x) ||
                !std::isfinite(spotColor.y) ||
                !std::isfinite(spotColor.z) ||
                !std::isfinite(spot.intensity) ||
                !std::isfinite(spot.range) ||
                !std::isfinite(spot.innerConeAngleRadians) ||
                !std::isfinite(spot.outerConeAngleRadians) ||
                !std::isfinite(spot.attenuationConstant) ||
                !std::isfinite(spot.attenuationLinear) ||
                !std::isfinite(spot.attenuationQuadratic))
            {
                error = "Spotlight settings must contain only finite values.";
                return false;
            }

            if (spotColor.x < 0.0F ||
                spotColor.y < 0.0F ||
                spotColor.z < 0.0F ||
                spot.intensity < 0.0F ||
                spot.range <= 0.0F)
            {
                error = "Spotlight color and intensity must be non-negative and range must be positive.";
                return false;
            }

            constexpr float maximumConeAngleRadians = 1.57079632679F;

            if (spot.innerConeAngleRadians < 0.0F ||
                spot.outerConeAngleRadians <= spot.innerConeAngleRadians ||
                spot.outerConeAngleRadians > maximumConeAngleRadians)
            {
                error = "Spotlight cone angles must satisfy 0 <= inner < outer <= 90 degrees.";
                return false;
            }

            if (spot.attenuationConstant < 0.0F ||
                spot.attenuationLinear < 0.0F ||
                spot.attenuationQuadratic < 0.0F ||
                (spot.attenuationConstant == 0.0F &&
                 spot.attenuationLinear == 0.0F &&
                 spot.attenuationQuadratic == 0.0F))
            {
                error = "Spotlight attenuation must have non-negative coefficients and at least one positive coefficient.";
                return false;
            }

            const double spotDirectionLength = std::sqrt(
                static_cast<double>(spotDirection.x) * spotDirection.x +
                static_cast<double>(spotDirection.y) * spotDirection.y +
                static_cast<double>(spotDirection.z) * spotDirection.z
            );

            if (!std::isfinite(spotDirectionLength) || spotDirectionLength <= 1.0e-8)
            {
                error = "Spotlight direction must have a finite, non-zero length.";
                return false;
            }
        }

        const double directionLength = std::sqrt(
            static_cast<double>(direction.x) * direction.x +
            static_cast<double>(direction.y) * direction.y +
            static_cast<double>(direction.z) * direction.z
        );

        if (!std::isfinite(directionLength) || directionLength <= 1.0e-8)
        {
            error = "Light direction must have a finite, non-zero length.";
            return false;
        }

        const float inverseLength =
            static_cast<float>(1.0 / directionLength);

        LightingUniformData candidate;
        candidate.lightDirection = {
            direction.x * inverseLength,
            direction.y * inverseLength,
            direction.z * inverseLength,
            0.0F
        };

        candidate.lightColorIntensity = {
            color.x,
            color.y,
            color.z,
            settings.lightIntensity
        };

        candidate.surfaceResponse = {
            settings.ambientStrength,
            settings.diffuseStrength,
            static_cast<float>(settings.pointLightCount),
            0.0F
        };

        for (std::size_t index = 0U;
             index < settings.pointLightCount;
             ++index)
        {
            const PointLightSettings& point = settings.pointLights[index];
            PointLightUniformData& packed = candidate.pointLights[index];

            packed.positionRange = {
                point.position.x,
                point.position.y,
                point.position.z,
                point.range
            };

            packed.colorIntensity = {
                point.color.x,
                point.color.y,
                point.color.z,
                point.intensity
            };

            packed.attenuation = {
                point.attenuationConstant,
                point.attenuationLinear,
                point.attenuationQuadratic,
                0.0F
            };
        }

        for (std::size_t index = 0U;
             index < settings.spotLightCount;
             ++index)
        {
            const SpotLightSettings& spot = settings.spotLights[index];
            SpotLightUniformData& packed = candidate.spotLights[index];

            const double spotDirectionLength = std::sqrt(
                static_cast<double>(spot.direction.x) * spot.direction.x +
                static_cast<double>(spot.direction.y) * spot.direction.y +
                static_cast<double>(spot.direction.z) * spot.direction.z
            );

            const float spotInverseLength =
                static_cast<float>(1.0 / spotDirectionLength);

            packed.positionRange = {
                spot.position.x,
                spot.position.y,
                spot.position.z,
                spot.range
            };

            packed.directionOuterCos = {
                spot.direction.x * spotInverseLength,
                spot.direction.y * spotInverseLength,
                spot.direction.z * spotInverseLength,
                std::cos(spot.outerConeAngleRadians)
            };

            packed.colorIntensity = {
                spot.color.x,
                spot.color.y,
                spot.color.z,
                spot.intensity
            };

            packed.attenuationInnerCos = {
                spot.attenuationConstant,
                spot.attenuationLinear,
                spot.attenuationQuadratic,
                std::cos(spot.innerConeAngleRadians)
            };
        }

        candidate.surfaceResponse[3U] =
            static_cast<float>(settings.spotLightCount);

        output = candidate;
        return true;
    }

    bool WriteCameraUniformBuffer(
        IRenderDevice& device,
        BufferHandle buffer,
        std::uint64_t offset,
        const Math::Camera& camera,
        std::string& error
    )
    {
        CameraUniformData data;

        if (!BuildCameraUniformData(camera, data, error))
        {
            return false;
        }

        return WriteUniformData(device, buffer, offset, data, error);
    }

    bool WriteLightingUniformBuffer(
        IRenderDevice& device,
        BufferHandle buffer,
        std::uint64_t offset,
        const LightingSettings& settings,
        std::string& error
    )
    {
        LightingUniformData data;

        if (!BuildLightingUniformData(settings, data, error))
        {
            return false;
        }

        return WriteUniformData(device, buffer, offset, data, error);
    }

    bool WriteObjectUniformBuffer(
        IRenderDevice& device,
        BufferHandle buffer,
        std::uint64_t offset,
        const Math::Transform3D& transform,
        std::string& error
    )
    {
        ObjectUniformData data;

        if (!BuildObjectUniformData(transform, data, error))
        {
            return false;
        }

        return WriteUniformData(device, buffer, offset, data, error);
    }
}
