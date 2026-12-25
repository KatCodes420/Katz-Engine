#pragma once

#include <Katz/Render/Material.hpp>
#include <Katz/Render/Mesh.hpp>
#include <Katz/Math/Transform3D.hpp>

#include <optional>
#include <string>

namespace Katz::Render
{
    // Compatibility aliases. The canonical transform types live in Katz::Math.
    using RenderVector3 = Math::Vector3;
    using Transform3D = Math::Transform3D;

    struct RenderableDesc final
    {
        Mesh mesh{};
        Material material{};
        Transform3D transform{};

        // Optional uniform buffer used for automatic model-matrix uploads.
        // This buffer must also be referenced by a compatible material
        // descriptor set and remain valid for the renderable's lifetime.
        std::optional<BufferHandle> objectUniformBuffer;
        std::uint64_t objectUniformBufferOffset{0U};
    };

    class Renderable final
    {
    public:
        Renderable() = default;

        // The device must outlive the renderable and its referenced resources.
        [[nodiscard]] static std::optional<Renderable> Create(
            IRenderDevice& device,
            const RenderableDesc& desc,
            std::string& error
        );

        [[nodiscard]] bool IsValid() const;

        [[nodiscard]] bool IsCompatibleWith(
            const IRenderDevice& device
        ) const noexcept;

        [[nodiscard]] bool SetTransform(
            const Transform3D& transform,
            std::string& error
        );

        // Binds the material and submits the mesh.
        // The render target, viewport and scissor must already be configured.
        [[nodiscard]] bool Draw(std::string& error) const;

        [[nodiscard]] const RenderableDesc& GetDesc() const noexcept;

    private:
        IRenderDevice* m_device{nullptr};
        RenderableDesc m_desc{};
    };
}
