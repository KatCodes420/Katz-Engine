#include <Katz/Render/Mesh.hpp>

#include <limits>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] std::uint64_t GetIndexElementSize(
            IndexType type
        ) noexcept
        {
            switch (type)
            {
                case IndexType::UInt16:
                    return 2U;

                case IndexType::UInt32:
                    return 4U;

                default:
                    return 0U;
            }
        }

        [[nodiscard]] bool ValidateMeshDescription(
            const IRenderDevice& device,
            const MeshDesc& desc,
            std::string& error
        )
        {
            error.clear();

            if (!device.IsInitialized())
            {
                error = "Render device is not initialized.";
                return false;
            }

            if (desc.vertexCount == 0U ||
                desc.vertexStrideBytes == 0U)
            {
                error = "Mesh vertex count and stride must be greater than zero.";
                return false;
            }

            if (!desc.vertexBuffer.IsValid() ||
                !device.IsBufferValid(desc.vertexBuffer))
            {
                error = "Mesh references an invalid vertex buffer.";
                return false;
            }

            const auto vertexBufferDesc =
                device.GetBufferDesc(desc.vertexBuffer);

            if (!vertexBufferDesc.has_value() ||
                vertexBufferDesc->usage != BufferUsage::Vertex)
            {
                error = "Mesh vertex buffer must have vertex usage.";
                return false;
            }

            if (desc.vertexCount >
                std::numeric_limits<std::uint64_t>::max() /
                    desc.vertexStrideBytes)
            {
                error = "Mesh vertex byte range overflows.";
                return false;
            }

            const std::uint64_t requiredVertexBytes =
                static_cast<std::uint64_t>(desc.vertexCount) *
                desc.vertexStrideBytes;

            if (desc.vertexBufferOffset >
                    vertexBufferDesc->sizeBytes ||
                requiredVertexBytes >
                    vertexBufferDesc->sizeBytes - desc.vertexBufferOffset)
            {
                error = "Mesh vertex range exceeds its buffer capacity.";
                return false;
            }

            if (!desc.indexBuffer.has_value())
            {
                if (desc.indexCount != 0U ||
                    desc.indexBufferOffset != 0U)
                {
                    error = "Non-indexed meshes cannot specify index data.";
                    return false;
                }

                return true;
            }

            if (!desc.indexBuffer->IsValid() ||
                !device.IsBufferValid(*desc.indexBuffer))
            {
                error = "Mesh references an invalid index buffer.";
                return false;
            }

            if (desc.indexCount == 0U)
            {
                error = "Indexed meshes must have at least one index.";
                return false;
            }

            const auto indexBufferDesc =
                device.GetBufferDesc(*desc.indexBuffer);

            if (!indexBufferDesc.has_value() ||
                indexBufferDesc->usage != BufferUsage::Index)
            {
                error = "Mesh index buffer must have index usage.";
                return false;
            }

            const std::uint64_t indexElementSize =
                GetIndexElementSize(desc.indexType);

            if (indexElementSize == 0U)
            {
                error = "Mesh uses an unsupported index type.";
                return false;
            }

            if (desc.indexBufferOffset % indexElementSize != 0U)
            {
                error = "Mesh index buffer offset is not aligned.";
                return false;
            }

            if (desc.indexCount >
                std::numeric_limits<std::uint64_t>::max() /
                    indexElementSize)
            {
                error = "Mesh index byte range overflows.";
                return false;
            }

            const std::uint64_t requiredIndexBytes =
                static_cast<std::uint64_t>(desc.indexCount) *
                indexElementSize;

            if (desc.indexBufferOffset >
                    indexBufferDesc->sizeBytes ||
                requiredIndexBytes >
                    indexBufferDesc->sizeBytes - desc.indexBufferOffset)
            {
                error = "Mesh index range exceeds its buffer capacity.";
                return false;
            }

            return true;
        }
    }

    std::optional<Mesh> Mesh::Create(
        IRenderDevice& device,
        const MeshDesc& desc,
        std::string& error
    )
    {
        if (!ValidateMeshDescription(device, desc, error))
        {
            return std::nullopt;
        }

        Mesh mesh;
        mesh.m_device = &device;
        mesh.m_desc = desc;

        return mesh;
    }

    bool Mesh::IsValid() const
    {
        if (m_device == nullptr)
        {
            return false;
        }

        std::string error;
        return ValidateMeshDescription(*m_device, m_desc, error);
    }

    bool Mesh::IsCompatibleWith(
        const IRenderDevice& device
    ) const noexcept
    {
        return m_device == &device;
    }

    bool Mesh::Draw(std::string& error) const
    {
        error.clear();

        if (!IsValid())
        {
            error = "Cannot draw an invalid mesh or one with stale buffers.";
            return false;
        }

        if (!m_device->BindVertexBuffer(
            m_desc.vertexBuffer,
            m_desc.vertexBufferOffset,
            error
        ))
        {
            return false;
        }

        if (m_desc.indexBuffer.has_value())
        {
            if (!m_device->BindIndexBuffer(
                *m_desc.indexBuffer,
                m_desc.indexBufferOffset,
                m_desc.indexType,
                error
            ))
            {
                return false;
            }

            return m_device->DrawIndexed(
                m_desc.indexCount,
                1U,
                0U,
                0,
                0U,
                error
            );
        }

        return m_device->Draw(
            m_desc.vertexCount,
            1U,
            0U,
            0U,
            error
        );
    }

    const MeshDesc& Mesh::GetDesc() const noexcept
    {
        return m_desc;
    }
}
