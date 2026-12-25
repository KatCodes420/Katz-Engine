#pragma once

#include <Katz/Render/RenderDevice.hpp>

#include <optional>
#include <string>

namespace Katz::Render
{
    // A mesh references existing buffers. It does not own or destroy them.
    struct MeshDesc final
    {
        BufferHandle vertexBuffer{};
        std::uint64_t vertexBufferOffset{0U};
        std::uint32_t vertexCount{0U};
        std::uint32_t vertexStrideBytes{0U};

        std::optional<BufferHandle> indexBuffer;
        std::uint64_t indexBufferOffset{0U};
        std::uint32_t indexCount{0U};
        IndexType indexType{IndexType::UInt16};
    };

    class Mesh final
    {
    public:
        Mesh() = default;

        // The render device must outlive every Mesh created from it.
        [[nodiscard]] static std::optional<Mesh> Create(
            IRenderDevice& device,
            const MeshDesc& desc,
            std::string& error
        );

        // Rechecks buffer handles, usage, and byte ranges.
        [[nodiscard]] bool IsValid() const;

        [[nodiscard]] bool IsCompatibleWith(
            const IRenderDevice& device
        ) const noexcept;

        // Binds the mesh buffers and submits one draw call.
        // A graphics pipeline, render target, viewport, scissor, and
        // required descriptor sets must already be bound.
        [[nodiscard]] bool Draw(std::string& error) const;

        [[nodiscard]] const MeshDesc& GetDesc() const noexcept;

    private:
        IRenderDevice* m_device{nullptr};
        MeshDesc m_desc{};
    };
}
