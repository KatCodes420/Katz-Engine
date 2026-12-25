#include <Katz/Render/VulkanPipelineLayout.hpp>

#include <array>
#include <iostream>
#include <string>
#include <utility>

namespace
{
    bool Check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::cerr << "[FAIL] " << message << '\n';
            return false;
        }

        return true;
    }
}

int main()
{
    using namespace Katz::Render;

    VulkanContext context;
    VulkanContextDesc contextDesc{};

    std::string error;

    if (!Check(
        context.Initialize(contextDesc, error),
        error.c_str()
    ))
    {
        return 1;
    }

    DescriptorSetLayoutDesc uniformDesc{};
    uniformDesc.bindings.push_back({
        0U,
        DescriptorResourceType::UniformBuffer,
        ShaderStageFlags::Vertex,
        1U
    });

    DescriptorSetLayoutDesc textureDesc{};
    textureDesc.bindings.push_back({
        0U,
        DescriptorResourceType::SampledTexture,
        ShaderStageFlags::Fragment,
        1U
    });

    VulkanDescriptorSetLayout uniformLayout;
    VulkanDescriptorSetLayout textureLayout;

    if (!Check(
        uniformLayout.Initialize(context, uniformDesc, error),
        error.c_str()
    ))
    {
        return 1;
    }

    if (!Check(
        textureLayout.Initialize(context, textureDesc, error),
        error.c_str()
    ))
    {
        return 1;
    }

    // An empty pipeline layout is valid.
    VulkanPipelineLayout emptyLayout;
    VulkanPipelineLayoutDesc emptyDesc{};

    if (!Check(
        emptyLayout.Initialize(context, emptyDesc, error),
        error.c_str()
    ))
    {
        return 1;
    }

    if (!Check(
        emptyLayout.IsInitialized() &&
        emptyLayout.GetSetLayoutCount() == 0U &&
        emptyLayout.GetPushConstantRangeCount() == 0U,
        "Empty pipeline layout must initialize."
    ))
    {
        return 1;
    }

    // Overlapping byte ranges are valid when they target different stages.
    const std::array<const VulkanDescriptorSetLayout*, 2> layouts{
        &uniformLayout,
        &textureLayout
    };

    const std::array<VkPushConstantRange, 2> ranges{{
        {VK_SHADER_STAGE_VERTEX_BIT, 0U, 16U},
        {VK_SHADER_STAGE_FRAGMENT_BIT, 0U, 16U}
    }};

    VulkanPipelineLayoutDesc desc{};
    desc.setLayouts.assign(layouts.begin(), layouts.end());
    desc.pushConstantRanges.assign(ranges.begin(), ranges.end());

    VulkanPipelineLayout pipelineLayout;

    if (!Check(
        pipelineLayout.Initialize(context, desc, error),
        error.c_str()
    ))
    {
        return 1;
    }

    if (!Check(
        pipelineLayout.IsInitialized() &&
        pipelineLayout.IsCompatibleWith(context) &&
        pipelineLayout.GetHandle() != VK_NULL_HANDLE &&
        pipelineLayout.GetSetLayoutCount() == 2U &&
        pipelineLayout.GetPushConstantRangeCount() == 2U,
        "Pipeline layout must retain its descriptor layouts and push constants."
    ))
    {
        return 1;
    }

    // Check move construction and move assignment.
    VulkanPipelineLayout movedLayout(std::move(pipelineLayout));

    if (!Check(
        movedLayout.IsInitialized() &&
        !pipelineLayout.IsInitialized(),
        "Move construction must transfer pipeline layout ownership."
    ))
    {
        return 1;
    }

    VulkanPipelineLayout assignedLayout;
    assignedLayout = std::move(movedLayout);

    if (!Check(
        assignedLayout.IsInitialized() &&
        !movedLayout.IsInitialized(),
        "Move assignment must transfer pipeline layout ownership."
    ))
    {
        return 1;
    }

    // A null descriptor set layout must be rejected.
    {
        VulkanPipelineLayoutDesc invalidDesc{};
        invalidDesc.setLayouts.push_back(nullptr);

        VulkanPipelineLayout invalidLayout;
        error.clear();

        if (!Check(
            !invalidLayout.Initialize(context, invalidDesc, error) &&
            !invalidLayout.IsInitialized(),
            "Null descriptor set layouts must be rejected."
        ))
        {
            return 1;
        }
    }

    // An unaligned offset must be rejected.
    {
        VulkanPipelineLayoutDesc invalidDesc{};
        invalidDesc.pushConstantRanges.push_back({
            VK_SHADER_STAGE_VERTEX_BIT,
            1U,
            16U
        });

        VulkanPipelineLayout invalidLayout;
        error.clear();

        if (!Check(
            !invalidLayout.Initialize(context, invalidDesc, error),
            "Unaligned push constant offsets must be rejected."
        ))
        {
            return 1;
        }
    }

    // A zero-size push constant range must be rejected.
    {
        VulkanPipelineLayoutDesc invalidDesc{};
        invalidDesc.pushConstantRanges.push_back({
            VK_SHADER_STAGE_VERTEX_BIT,
            0U,
            0U
        });

        VulkanPipelineLayout invalidLayout;
        error.clear();

        if (!Check(
            !invalidLayout.Initialize(context, invalidDesc, error),
            "Zero-sized push constant ranges must be rejected."
        ))
        {
            return 1;
        }
    }

    // A range larger than the device limit must be rejected.
    {
        VulkanPipelineLayoutDesc invalidDesc{};

        const std::uint32_t maxSize =
            context.GetPhysicalDeviceProperties().limits.maxPushConstantsSize;

        invalidDesc.pushConstantRanges.push_back({
            VK_SHADER_STAGE_VERTEX_BIT,
            0U,
            maxSize + 4U
        });

        VulkanPipelineLayout invalidLayout;
        error.clear();

        if (!Check(
            !invalidLayout.Initialize(context, invalidDesc, error),
            "Push constant ranges beyond the physical device limit must be rejected."
        ))
        {
            return 1;
        }
    }

    // Ranges that overlap for the same shader stage must be rejected.
    {
        VulkanPipelineLayoutDesc invalidDesc{};
        invalidDesc.pushConstantRanges = {
            {VK_SHADER_STAGE_VERTEX_BIT, 0U, 16U},
            {VK_SHADER_STAGE_VERTEX_BIT, 8U, 16U}
        };

        VulkanPipelineLayout invalidLayout;
        error.clear();

        if (!Check(
            !invalidLayout.Initialize(context, invalidDesc, error),
            "Overlapping push constant ranges for the same stage must be rejected."
        ))
        {
            return 1;
        }
    }

    // Unknown stage bits must be rejected.
    {
        VulkanPipelineLayoutDesc invalidDesc{};
        invalidDesc.pushConstantRanges.push_back({
            static_cast<VkShaderStageFlags>(0x80000000U),
            0U,
            16U
        });

        VulkanPipelineLayout invalidLayout;
        error.clear();

        if (!Check(
            !invalidLayout.Initialize(context, invalidDesc, error),
            "Unknown push constant shader stages must be rejected."
        ))
        {
            return 1;
        }
    }

    assignedLayout.Shutdown();
    emptyLayout.Shutdown();

    textureLayout.Shutdown();
    uniformLayout.Shutdown();

    std::cout << "[PASS] Vulkan pipeline layouts, descriptor layout references, "
                 "push constant validation, and move ownership.\n";

    return 0;
}
