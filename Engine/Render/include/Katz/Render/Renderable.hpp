#pragma once

#include <Katz/Render/Material.hpp>
#include <Katz/Render/Mesh.hpp>

#include <optional>
#include <string>

namespace Katz::Render
{
    struct RenderVector3 final
    {
        float x{0.0F};
        float y{0.0F};
        float z{0.0F};
    };

    // Rotation values are expressed in radians.
    // These values are currently renderable metadata; shader uploads
    // and model-matrix application will be added with the transform system.
    struct Transform3D final
    {
        RenderVector3 position{};
        RenderVector3 rotationRadians{};
        RenderVector3 scale{1.0F, 1.0F, 1.0F};
    };

    struct RenderableDesc final
    {
        Mesh mesh{};
        Material material{};
        Transform3D transform{};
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
