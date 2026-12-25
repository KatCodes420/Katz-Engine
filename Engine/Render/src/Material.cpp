#include <Katz/Render/Material.hpp>

#include <limits>

namespace Katz::Render
{
    std::optional<Material> Material::Create(
        IRenderDevice& device,
        const MaterialDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (!device.IsInitialized())
        {
            error = "Cannot create a material with an uninitialized render device.";
            return std::nullopt;
        }

        if (!desc.pipeline.IsValid() ||
            !device.IsGraphicsPipelineValid(desc.pipeline))
        {
            error = "Material references an invalid graphics pipeline.";
            return std::nullopt;
        }

        const auto pipelineDesc =
            device.GetGraphicsPipelineDesc(desc.pipeline);

        if (!pipelineDesc.has_value())
        {
            error = "Material graphics pipeline description is unavailable.";
            return std::nullopt;
        }

        if (pipelineDesc->descriptorSetLayouts.size() >
            static_cast<std::size_t>(
                std::numeric_limits<std::uint32_t>::max()
            ))
        {
            error = "Material descriptor set count exceeds the supported index range.";
            return std::nullopt;
        }

        if (desc.descriptorSets.size() !=
            pipelineDesc->descriptorSetLayouts.size())
        {
            error = "Material descriptor set count does not match its pipeline layout.";
            return std::nullopt;
        }

        for (std::size_t index = 0U;
             index < desc.descriptorSets.size();
             ++index)
        {
            const DescriptorSetHandle set = desc.descriptorSets[index];

            if (!set.IsValid() || !device.IsDescriptorSetValid(set))
            {
                error = "Material references an invalid descriptor set.";
                return std::nullopt;
            }

            if (!device.IsDescriptorSetComplete(set))
            {
                error = "Material references an incomplete descriptor set.";
                return std::nullopt;
            }

            const auto setLayout = device.GetDescriptorSetLayout(set);

            if (!setLayout.has_value() ||
                *setLayout != pipelineDesc->descriptorSetLayouts[index])
            {
                error = "Material descriptor set layout is incompatible with its pipeline.";
                return std::nullopt;
            }
        }

        Material material;
        material.m_device = &device;
        material.m_desc = desc;

        return material;
    }

    bool Material::IsValid() const
    {
        if (m_device == nullptr || !m_device->IsInitialized())
        {
            return false;
        }

        if (!m_desc.pipeline.IsValid() ||
            !m_device->IsGraphicsPipelineValid(m_desc.pipeline))
        {
            return false;
        }

        const auto pipelineDesc =
            m_device->GetGraphicsPipelineDesc(m_desc.pipeline);

        if (!pipelineDesc.has_value() ||
            pipelineDesc->descriptorSetLayouts.size() !=
                m_desc.descriptorSets.size())
        {
            return false;
        }

        for (std::size_t index = 0U;
             index < m_desc.descriptorSets.size();
             ++index)
        {
            const DescriptorSetHandle set = m_desc.descriptorSets[index];

            if (!set.IsValid() || !m_device->IsDescriptorSetValid(set))
            {
                return false;
            }

            if (!m_device->IsDescriptorSetComplete(set))
            {
                return false;
            }

            const auto setLayout = m_device->GetDescriptorSetLayout(set);

            if (!setLayout.has_value() ||
                *setLayout != pipelineDesc->descriptorSetLayouts[index])
            {
                return false;
            }
        }

        return true;
    }

    bool Material::IsCompatibleWith(
        const IRenderDevice& device
    ) const noexcept
    {
        return m_device == &device;
    }

    bool Material::Bind(std::string& error) const
    {
        error.clear();

        if (!IsValid())
        {
            error = "Cannot bind an invalid material or one with stale resources.";
            return false;
        }

        if (!m_device->BindGraphicsPipeline(m_desc.pipeline, error))
        {
            return false;
        }

        for (std::size_t index = 0U;
             index < m_desc.descriptorSets.size();
             ++index)
        {
            if (!m_device->BindDescriptorSet(
                static_cast<std::uint32_t>(index),
                m_desc.descriptorSets[index],
                error
            ))
            {
                return false;
            }
        }

        return true;
    }

    const MaterialDesc& Material::GetDesc() const noexcept
    {
        return m_desc;
    }
}
