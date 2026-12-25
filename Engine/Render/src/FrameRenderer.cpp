#include <Katz/Render/FrameRenderer.hpp>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] bool ValidateCameraBuffer(
            const IRenderDevice& device,
            BufferHandle buffer,
            std::uint64_t offset,
            std::string& error
        )
        {
            error.clear();

            if (!device.IsInitialized())
            {
                error = "Frame renderer requires an initialized render device.";
                return false;
            }

            if (!buffer.IsValid() || !device.IsBufferValid(buffer))
            {
                error = "Frame renderer camera buffer is invalid or stale.";
                return false;
            }

            const auto bufferDesc = device.GetBufferDesc(buffer);

            constexpr std::uint64_t requiredBytes =
                static_cast<std::uint64_t>(sizeof(CameraUniformData));

            if (!bufferDesc.has_value() ||
                bufferDesc->usage != BufferUsage::Uniform ||
                offset > bufferDesc->sizeBytes ||
                requiredBytes > bufferDesc->sizeBytes - offset)
            {
                error = "Frame renderer camera buffer has invalid usage or insufficient capacity.";
                return false;
            }

            return true;
        }
    }

    std::optional<FrameRenderer> FrameRenderer::Create(
        IRenderDevice& device,
        BufferHandle cameraUniformBuffer,
        std::uint64_t cameraUniformBufferOffset,
        std::string& error
    )
    {
        if (!ValidateCameraBuffer(
            device,
            cameraUniformBuffer,
            cameraUniformBufferOffset,
            error
        ))
        {
            return std::nullopt;
        }

        FrameRenderer renderer;
        renderer.m_device = &device;
        renderer.m_cameraUniformBuffer = cameraUniformBuffer;
        renderer.m_cameraUniformBufferOffset =
            cameraUniformBufferOffset;

        return renderer;
    }

    bool FrameRenderer::IsValid() const
    {
        if (m_device == nullptr)
        {
            return false;
        }

        std::string error;
        return ValidateCameraBuffer(
            *m_device,
            m_cameraUniformBuffer,
            m_cameraUniformBufferOffset,
            error
        );
    }

    bool FrameRenderer::Render(
        const Scene& scene,
        const Math::Camera& camera,
        const FrameRenderDesc& desc,
        std::string& error
    ) const
    {
        error.clear();

        if (!IsValid())
        {
            error = "Cannot render with an invalid frame renderer.";
            return false;
        }

        if (!scene.IsCompatibleWith(*m_device))
        {
            error = "Scene belongs to a different render device.";
            return false;
        }

        if (!camera.IsValid())
        {
            error = "Cannot render with an invalid camera.";
            return false;
        }

        if (!desc.renderTarget.IsValid() ||
            !m_device->IsRenderTargetValid(desc.renderTarget))
        {
            error = "Frame render target is invalid or stale.";
            return false;
        }

        const auto targetDesc =
            m_device->GetRenderTargetDesc(desc.renderTarget);

        if (!targetDesc.has_value() ||
            !targetDesc->colorAttachment.IsValid() ||
            !m_device->IsTextureValid(targetDesc->colorAttachment))
        {
            error = "Frame render target has no valid color attachment.";
            return false;
        }

        if (desc.clearDepthEnabled &&
            (!targetDesc->depthAttachment.IsValid() ||
             !m_device->IsTextureValid(targetDesc->depthAttachment)))
        {
            error = "Depth clearing requires a valid depth attachment.";
            return false;
        }

        // Camera data is written before BeginFrame. Object data is written
        // by Renderable::Draw while the queue executes.
        if (!WriteCameraUniformBuffer(
            *m_device,
            m_cameraUniformBuffer,
            m_cameraUniformBufferOffset,
            camera,
            error
        ))
        {
            return false;
        }

        if (!m_device->BeginFrame(error))
        {
            // A suspended surface is an expected skipped frame. No frame
            // commands have been recorded; the caller can retry later.
            return false;
        }

        // Preserve the original operation error while discarding all
        // commands recorded by this unsuccessful frame.
        const auto abortAfterFailure = [this, &error]() -> bool
        {
            const std::string operationError = error;
            std::string abortError;

            if (!m_device->AbortFrame(abortError))
            {
                error = operationError;
                if (!error.empty())
                {
                    error += " ";
                }
                error += "Frame abort failed: ";
                error += abortError;
            }
            else
            {
                error = operationError;
            }

            return false;
        };

        if (!m_device->BindRenderTarget(desc.renderTarget, error))
        {
            return abortAfterFailure();
        }

        if (!m_device->SetViewport(desc.viewport, error))
        {
            return abortAfterFailure();
        }

        if (!m_device->SetScissor(desc.scissor, error))
        {
            return abortAfterFailure();
        }

        if (desc.clearColorEnabled &&
            !m_device->ClearColor(desc.colorClearValue, error))
        {
            return abortAfterFailure();
        }

        if (desc.clearDepthEnabled &&
            !m_device->ClearDepth(desc.depthClearValue, error))
        {
            return abortAfterFailure();
        }

        if (!scene.Execute(error))
        {
            return abortAfterFailure();
        }

        if (!m_device->EndFrame(error))
        {
            return abortAfterFailure();
        }

        return true;
    }
}
