#include <Katz/Render/RenderUniforms.hpp>

#include <span>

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
