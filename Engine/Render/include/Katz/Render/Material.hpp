#pragma once

#include <Katz/Render/RenderDevice.hpp>

#include <optional>
#include <string>
#include <vector>

namespace Katz::Render
{
    // A material references existing render-device resources.
    // It does not own or destroy its pipeline or descriptor sets.
    struct MaterialDesc final
    {
        GraphicsPipelineHandle pipeline{};
        std::vector<DescriptorSetHandle> descriptorSets;
    };

    class Material final
    {
    public:
        Material() = default;

        // The render device must outlive every Material created from it.
        [[nodiscard]] static std::optional<Material> Create(
            IRenderDevice& device,
            const MaterialDesc& desc,
            std::string& error
        );

        // Rechecks the device, pipeline, descriptor set handles and layouts.
        [[nodiscard]] bool IsValid() const;

        [[nodiscard]] bool IsCompatibleWith(
            const IRenderDevice& device
        ) const noexcept;

        // Binds the graphics pipeline and descriptor sets in set-index order.
        // Must be called during an active render frame.
        [[nodiscard]] bool Bind(std::string& error) const;

        [[nodiscard]] const MaterialDesc& GetDesc() const noexcept;

    private:
        IRenderDevice* m_device{nullptr};
        MaterialDesc m_desc{};
    };
}
