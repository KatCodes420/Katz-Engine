#include <Katz/Render/VulkanBuffer.hpp>
#include <Katz/Render/VulkanDescriptor.hpp>
#include <Katz/Render/VulkanImage.hpp>
#include <Katz/Render/VulkanSampler.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <string>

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

    std::string error;

    VulkanContext context;
    VulkanContextDesc contextDesc;
    contextDesc.applicationName = "Katz Vulkan Descriptor Tests";
    contextDesc.engineName = "Katz Engine";

    if (!Check(
        context.Initialize(contextDesc, error),
        "Vulkan context initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Resources are declared before the descriptor pool so they outlive it.
    VulkanBufferDesc bufferDesc;
    bufferDesc.size = 256U;
    bufferDesc.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bufferDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    bufferDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    VulkanBuffer uniformBuffer;

    if (!Check(
        uniformBuffer.Initialize(context, bufferDesc, error),
        "Uniform buffer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanImageDesc imageDesc;
    imageDesc.extent = {4U, 4U, 1U};
    imageDesc.usage = VK_IMAGE_USAGE_SAMPLED_BIT |
        VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    VulkanImage image;

    if (!Check(
        image.Initialize(context, imageDesc, error),
        "Sampled image creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanSampler sampler;
    VulkanSamplerDesc samplerDesc;

    if (!Check(
        sampler.Initialize(context, samplerDesc, error),
        "Sampler creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    DescriptorSetLayoutDesc invalidLayoutDesc;
    invalidLayoutDesc.bindings = {
        {0U, DescriptorResourceType::UniformBuffer,
         ShaderStageFlags::Vertex, 1U},
        {0U, DescriptorResourceType::Sampler,
         ShaderStageFlags::Fragment, 1U}
    };

    VulkanDescriptorSetLayout invalidLayout;

    if (!Check(
        !invalidLayout.Initialize(context, invalidLayoutDesc, error),
        "Duplicate descriptor binding numbers must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    invalidLayoutDesc.bindings.clear();
    invalidLayoutDesc.bindings.push_back({
        0U,
        DescriptorResourceType::UniformBuffer,
        ShaderStageFlags::None,
        1U
    });

    if (!Check(
        !invalidLayout.Initialize(context, invalidLayoutDesc, error),
        "Empty shader-stage flags must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    DescriptorSetLayoutDesc layoutDesc;
    layoutDesc.bindings = {
        {
            0U,
            DescriptorResourceType::UniformBuffer,
            ShaderStageFlags::Vertex,
            1U
        },
        {
            1U,
            DescriptorResourceType::SampledTexture,
            ShaderStageFlags::Fragment,
            1U
        },
        {
            2U,
            DescriptorResourceType::Sampler,
            ShaderStageFlags::Fragment,
            1U
        }
    };

    VulkanDescriptorSetLayout layout;

    if (!Check(
        layout.Initialize(context, layoutDesc, error),
        "Valid descriptor set layout creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        layout.IsInitialized() &&
        layout.GetHandle() != VK_NULL_HANDLE &&
        layout.IsCompatibleWith(context),
        "Descriptor layout should expose a valid compatible handle."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        layout.GetBindingDesc(0U).has_value() &&
        layout.GetBindingDesc(1U).has_value() &&
        layout.GetBindingDesc(2U).has_value() &&
        !layout.GetBindingDesc(3U).has_value(),
        "Descriptor layout binding queries should work."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanDescriptorPoolDesc poolDesc;
    poolDesc.maxSets = 2U;
    poolDesc.sizes = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2U},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2U},
        {VK_DESCRIPTOR_TYPE_SAMPLER, 2U}
    };

    VulkanDescriptorPool pool;

    if (!Check(
        pool.Initialize(context, poolDesc, error),
        "Descriptor pool creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanDescriptorSet set;

    if (!Check(
        pool.Allocate(layout, set, error),
        "Descriptor set allocation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        set.IsInitialized() &&
        set.GetHandle() != VK_NULL_HANDLE,
        "Allocated descriptor set should expose a valid handle."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        set.WriteUniformBuffer(
            0U,
            0U,
            uniformBuffer,
            0U,
            64U,
            error
        ),
        "Uniform buffer descriptor write should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        set.WriteSampledImage(
            1U,
            0U,
            image,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            error
        ),
        "Sampled image descriptor write should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        set.WriteSampler(2U, 0U, sampler, error),
        "Sampler descriptor write should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        !set.WriteSampler(0U, 0U, sampler, error),
        "Writing a sampler to a uniform-buffer binding must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !set.WriteUniformBuffer(
            0U,
            1U,
            uniformBuffer,
            0U,
            64U,
            error
        ),
        "Out-of-range descriptor array elements must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !set.WriteUniformBuffer(
            0U,
            0U,
            uniformBuffer,
            224U,
            64U,
            error
        ),
        "Uniform descriptor ranges beyond the buffer must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !set.WriteSampledImage(
            1U,
            0U,
            image,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            error
        ),
        "Unsupported sampled image layouts must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanDescriptorSet secondSet;

    if (!Check(
        pool.Allocate(layout, secondSet, error),
        "Second descriptor set allocation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanDescriptorSet exhaustedSet;

    if (!Check(
        !pool.Allocate(layout, exhaustedSet, error) &&
        exhaustedSet.GetHandle() == VK_NULL_HANDLE,
        "Descriptor pool exhaustion must be reported without assigning a set."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanDescriptorPoolDesc invalidPoolDesc;
    invalidPoolDesc.maxSets = 0U;
    invalidPoolDesc.sizes = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1U}
    };

    VulkanDescriptorPool invalidPool;

    if (!Check(
        !invalidPool.Initialize(context, invalidPoolDesc, error),
        "Descriptor pools with zero maxSets must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Vulkan descriptor layouts, pools, allocation, "
                 "and typed resource writes.\n";

    return EXIT_SUCCESS;
}
