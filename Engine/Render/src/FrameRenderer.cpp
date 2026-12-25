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
        FrameRenderPass pass{};
        pass.scene = &scene;
        pass.camera = &camera;
        pass.frame = desc;
        pass.cameraUniformBuffer = m_cameraUniformBuffer;
        pass.cameraUniformBufferOffset = m_cameraUniformBufferOffset;

        return Render(
            std::span<const FrameRenderPass>{&pass, 1U},
            error
        );
    }

    bool FrameRenderer::Render(
        std::span<const FrameRenderPass> passes,
        std::string& error
    ) const
    {
        error.clear();

        if (!IsValid())
        {
            error = "Cannot render with an invalid frame renderer.";
            return false;
        }

        if (passes.empty())
        {
            error = "A frame must contain at least one render pass.";
            return false;
        }

        // Validate every pass before beginning the frame.
        for (const FrameRenderPass& pass : passes)
        {
            if (pass.scene == nullptr || pass.camera == nullptr)
            {
                error = "Frame render pass requires a scene and camera.";
                return false;
            }

            if (!pass.scene->IsCompatibleWith(*m_device))
            {
                error = "Frame render pass scene belongs to a different device.";
                return false;
            }

            if (!pass.camera->IsValid())
            {
                error = "Frame render pass camera is invalid.";
                return false;
            }

            if (!ValidateCameraBuffer(
                *m_device,
                pass.cameraUniformBuffer,
                pass.cameraUniformBufferOffset,
                error
            ))
            {
                return false;
            }

            if (!pass.frame.useCurrentBackbuffer)
            {
                if (!pass.frame.renderTarget.IsValid() ||
                    !m_device->IsRenderTargetValid(pass.frame.renderTarget))
                {
                    error = "Frame render pass target is invalid or stale.";
                    return false;
                }

                const auto targetDesc =
                    m_device->GetRenderTargetDesc(pass.frame.renderTarget);

                if (!targetDesc.has_value() ||
                    !targetDesc->colorAttachment.IsValid() ||
                    !m_device->IsTextureValid(targetDesc->colorAttachment))
                {
                    error = "Frame render pass target has no valid color attachment.";
                    return false;
                }

                if (pass.frame.clearDepthEnabled &&
                    (!targetDesc->depthAttachment.IsValid() ||
                     !m_device->IsTextureValid(targetDesc->depthAttachment)))
                {
                    error = "Frame render pass depth clearing requires a valid depth attachment.";
                    return false;
                }
            }
        }

        if (!m_device->BeginFrame(error))
        {
            return false;
        }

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

                error += "Frame abort failed: " + abortError;
            }
            else
            {
                error = operationError;
            }

            return false;
        };

        for (const FrameRenderPass& pass : passes)
        {
            const FrameRenderDesc& desc = pass.frame;

            RenderTargetHandle renderTarget = desc.renderTarget;
            std::optional<RenderTargetDesc> targetDesc;

            if (desc.useCurrentBackbuffer)
            {
                renderTarget = m_device->GetCurrentBackbufferRenderTarget();

                if (!renderTarget.IsValid() ||
                    !m_device->IsRenderTargetValid(renderTarget))
                {
                    error = "No valid backbuffer is available for the active frame.";
                    return abortAfterFailure();
                }
            }

            targetDesc = m_device->GetRenderTargetDesc(renderTarget);

            if (!targetDesc.has_value() ||
                !targetDesc->colorAttachment.IsValid() ||
                !m_device->IsTextureValid(targetDesc->colorAttachment))
            {
                error = "Frame render target has no valid color attachment.";
                return abortAfterFailure();
            }

            if (desc.clearDepthEnabled &&
                (!targetDesc->depthAttachment.IsValid() ||
                 !m_device->IsTextureValid(targetDesc->depthAttachment)))
            {
                error = "Depth clearing requires a valid depth attachment.";
                return abortAfterFailure();
            }

            RenderViewport viewport = desc.viewport;
            ScissorRect scissor = desc.scissor;
            Math::Camera frameCamera = *pass.camera;

            if (desc.useCurrentBackbuffer)
            {
                const auto colorDesc =
                    m_device->GetTextureDesc(targetDesc->colorAttachment);

                if (!colorDesc.has_value() ||
                    colorDesc->width == 0U ||
                    colorDesc->height == 0U)
                {
                    error = "Current backbuffer has an invalid texture extent.";
                    return abortAfterFailure();
                }

                viewport = {
                    0.0F,
                    0.0F,
                    static_cast<float>(colorDesc->width),
                    static_cast<float>(colorDesc->height),
                    0.0F,
                    1.0F
                };

                scissor = {
                    0,
                    0,
                    colorDesc->width,
                    colorDesc->height
                };

                if (frameCamera.GetDesc().projectionType ==
                    Math::CameraProjectionType::Perspective)
                {
                    const auto& cameraDesc = frameCamera.GetDesc();

                    const float aspectRatio =
                        static_cast<float>(colorDesc->width) /
                        static_cast<float>(colorDesc->height);

                    if (!frameCamera.SetPerspective(
                        cameraDesc.verticalFovRadians,
                        aspectRatio,
                        cameraDesc.nearPlane,
                        cameraDesc.farPlane,
                        error
                    ))
                    {
                        return abortAfterFailure();
                    }
                }
            }

            if (!WriteCameraUniformBuffer(
                *m_device,
                pass.cameraUniformBuffer,
                pass.cameraUniformBufferOffset,
                frameCamera,
                error
            ))
            {
                return abortAfterFailure();
            }

            if (!m_device->BindRenderTarget(renderTarget, error))
            {
                return abortAfterFailure();
            }

            if (!m_device->SetViewport(viewport, error))
            {
                return abortAfterFailure();
            }

            if (!m_device->SetScissor(scissor, error))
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

            if (!pass.scene->Execute(error))
            {
                return abortAfterFailure();
            }
        }

        if (!m_device->EndFrame(error))
        {
            return false;
        }

        return true;
    }

}
