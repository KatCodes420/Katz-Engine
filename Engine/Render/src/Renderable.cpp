#include <Katz/Render/Renderable.hpp>
#include <Katz/Render/RenderUniforms.hpp>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] bool ValidateRenderable(
            const IRenderDevice& device,
            const RenderableDesc& desc,
            std::string& error
        )
        {
            error.clear();

            if (!device.IsInitialized())
            {
                error = "Render device is not initialized.";
                return false;
            }

            if (!desc.mesh.IsCompatibleWith(device) ||
                !desc.material.IsCompatibleWith(device))
            {
                error = "Renderable mesh and material must belong to the supplied render device.";
                return false;
            }

            if (!desc.mesh.IsValid())
            {
                error = "Renderable references an invalid mesh.";
                return false;
            }

            if (!desc.material.IsValid())
            {
                error = "Renderable references an invalid material.";
                return false;
            }

            if (!desc.transform.IsValid())
            {
                error = "Renderable transform values must be finite.";
                return false;
            }

            if (desc.objectUniformBuffer.has_value())
            {
                if (!desc.objectUniformBuffer->IsValid() ||
                    !device.IsBufferValid(*desc.objectUniformBuffer))
                {
                    error = "Renderable references an invalid object uniform buffer.";
                    return false;
                }

                const auto bufferDesc =
                    device.GetBufferDesc(*desc.objectUniformBuffer);

                constexpr std::uint64_t objectDataSize =
                    static_cast<std::uint64_t>(sizeof(ObjectUniformData));

                if (!bufferDesc.has_value() ||
                    bufferDesc->usage != BufferUsage::Uniform ||
                    desc.objectUniformBufferOffset > bufferDesc->sizeBytes ||
                    objectDataSize >
                        bufferDesc->sizeBytes - desc.objectUniformBufferOffset)
                {
                    error = "Renderable object uniform buffer has invalid usage or insufficient capacity.";
                    return false;
                }
            }

            const auto pipelineDesc =
                device.GetGraphicsPipelineDesc(
                    desc.material.GetDesc().pipeline
                );

            if (!pipelineDesc.has_value())
            {
                error = "Renderable material pipeline description is unavailable.";
                return false;
            }

            const MeshDesc& meshDesc = desc.mesh.GetDesc();
            const VertexInputLayout& vertexInput =
                pipelineDesc->vertexInput;

            if (!vertexInput.attributes.empty() &&
                vertexInput.strideBytes != meshDesc.vertexStrideBytes)
            {
                error = "Renderable mesh stride does not match the material pipeline vertex layout.";
                return false;
            }

            return true;
        }
    }

    std::optional<Renderable> Renderable::Create(
        IRenderDevice& device,
        const RenderableDesc& desc,
        std::string& error
    )
    {
        if (!ValidateRenderable(device, desc, error))
        {
            return std::nullopt;
        }

        Renderable renderable;
        renderable.m_device = &device;
        renderable.m_desc = desc;

        return renderable;
    }

    bool Renderable::IsValid() const
    {
        if (m_device == nullptr)
        {
            return false;
        }

        std::string error;
        return ValidateRenderable(*m_device, m_desc, error);
    }

    bool Renderable::IsCompatibleWith(
        const IRenderDevice& device
    ) const noexcept
    {
        return m_device == &device;
    }

    bool Renderable::SetTransform(
        const Transform3D& transform,
        std::string& error
    )
    {
        error.clear();

        if (!IsValid())
        {
            error = "Cannot update an invalid renderable.";
            return false;
        }

        if (!transform.IsValid())
        {
            error = "Renderable transform values must be finite.";
            return false;
        }

        m_desc.transform = transform;
        return true;
    }

    bool Renderable::Draw(std::string& error) const
    {
        error.clear();

        if (!IsValid())
        {
            error = "Cannot draw an invalid renderable or one with stale resources.";
            return false;
        }

        if (m_desc.objectUniformBuffer.has_value())
        {
            if (!WriteObjectUniformBuffer(
                *m_device,
                *m_desc.objectUniformBuffer,
                m_desc.objectUniformBufferOffset,
                m_desc.transform,
                error
            ))
            {
                return false;
            }
        }

        if (!m_desc.material.Bind(error))
        {
            return false;
        }

        return m_desc.mesh.Draw(error);
    }

    const RenderableDesc& Renderable::GetDesc() const noexcept
    {
        return m_desc;
    }
}
