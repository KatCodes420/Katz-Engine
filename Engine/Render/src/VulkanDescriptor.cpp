#include <Katz/Render/VulkanDescriptor.hpp>

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace Katz::Render
{
    namespace
    {
        constexpr std::uint8_t KnownShaderStages =
            static_cast<std::uint8_t>(ShaderStageFlags::All);

        [[nodiscard]] std::string DescriptorVkError(
            const char* operation,
            VkResult result
        )
        {
            return std::string(operation) +
                " failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }

        [[nodiscard]] bool ConvertDescriptorType(
            DescriptorResourceType type,
            VkDescriptorType& output
        ) noexcept
        {
            switch (type)
            {
            case DescriptorResourceType::UniformBuffer:
                output = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                return true;

            case DescriptorResourceType::SampledTexture:
                output = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                return true;

            case DescriptorResourceType::Sampler:
                output = VK_DESCRIPTOR_TYPE_SAMPLER;
                return true;

            default:
                return false;
            }
        }

        [[nodiscard]] bool ConvertShaderStages(
            ShaderStageFlags stages,
            VkShaderStageFlags& output
        ) noexcept
        {
            const auto raw = static_cast<std::uint8_t>(stages);

            if (raw == 0U || (raw & ~KnownShaderStages) != 0U)
            {
                return false;
            }

            output = 0U;

            if ((raw & static_cast<std::uint8_t>(
                ShaderStageFlags::Vertex)) != 0U)
            {
                output |= VK_SHADER_STAGE_VERTEX_BIT;
            }

            if ((raw & static_cast<std::uint8_t>(
                ShaderStageFlags::Fragment)) != 0U)
            {
                output |= VK_SHADER_STAGE_FRAGMENT_BIT;
            }

            if ((raw & static_cast<std::uint8_t>(
                ShaderStageFlags::Compute)) != 0U)
            {
                output |= VK_SHADER_STAGE_COMPUTE_BIT;
            }

            return output != 0U;
        }

        [[nodiscard]] bool IsSupportedPoolDescriptorType(
            VkDescriptorType type
        ) noexcept
        {
            return type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ||
                type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE ||
                type == VK_DESCRIPTOR_TYPE_SAMPLER;
        }
    }

    // VulkanDescriptorSetLayout

    VulkanDescriptorSetLayout::~VulkanDescriptorSetLayout()
    {
        Shutdown();
    }

    VulkanDescriptorSetLayout::VulkanDescriptorSetLayout(
        VulkanDescriptorSetLayout&& other
    ) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanDescriptorSetLayout& VulkanDescriptorSetLayout::operator=(
        VulkanDescriptorSetLayout&& other
    ) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanDescriptorSetLayout::MoveFrom(
        VulkanDescriptorSetLayout&& other
    ) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_layout = std::exchange(other.m_layout, VK_NULL_HANDLE);
        m_desc = std::move(other.m_desc);
        other.m_desc = {};
    }

    bool VulkanDescriptorSetLayout::Initialize(
        VulkanContext& context,
        const DescriptorSetLayoutDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan descriptor set layout is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a descriptor layout from an uninitialized context.";
            return false;
        }

        std::vector<VkDescriptorSetLayoutBinding> bindings;
        bindings.reserve(desc.bindings.size());

        for (std::size_t index = 0U;
             index < desc.bindings.size();
             ++index)
        {
            const DescriptorBindingDesc& binding = desc.bindings[index];

            if (binding.descriptorCount == 0U)
            {
                error = "Descriptor binding count must be greater than zero.";
                return false;
            }

            for (std::size_t previous = 0U; previous < index; ++previous)
            {
                if (desc.bindings[previous].binding == binding.binding)
                {
                    error = "Duplicate descriptor binding numbers are not allowed.";
                    return false;
                }
            }

            VkDescriptorType descriptorType{};
            if (!ConvertDescriptorType(
                binding.resourceType,
                descriptorType
            ))
            {
                error = "Descriptor resource type is not supported by VulkanDescriptorSetLayout.";
                return false;
            }

            VkShaderStageFlags shaderStages{};
            if (!ConvertShaderStages(binding.shaderStages, shaderStages))
            {
                error = "Descriptor shader-stage flags are invalid or empty.";
                return false;
            }

            VkDescriptorSetLayoutBinding vkBinding{};
            vkBinding.binding = binding.binding;
            vkBinding.descriptorType = descriptorType;
            vkBinding.descriptorCount = binding.descriptorCount;
            vkBinding.stageFlags = shaderStages;
            vkBinding.pImmutableSamplers = nullptr;

            bindings.push_back(vkBinding);
        }

        // Copy before creating the Vulkan object so allocation exceptions
        // cannot leave an untracked Vulkan handle behind.
        DescriptorSetLayoutDesc storedDesc = desc;

        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = static_cast<std::uint32_t>(bindings.size());
        info.pBindings = bindings.empty() ? nullptr : bindings.data();

        VkDescriptorSetLayout layout = VK_NULL_HANDLE;
        const VkResult result = vkCreateDescriptorSetLayout(
            context.GetDevice(),
            &info,
            nullptr,
            &layout
        );

        if (result != VK_SUCCESS)
        {
            error = DescriptorVkError(
                "vkCreateDescriptorSetLayout",
                result
            );
            return false;
        }

        m_context = &context;
        m_layout = layout;
        m_desc = std::move(storedDesc);
        return true;
    }

    void VulkanDescriptorSetLayout::Shutdown() noexcept
    {
        if (m_layout != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroyDescriptorSetLayout(
                m_context->GetDevice(),
                m_layout,
                nullptr
            );
        }

        m_context = nullptr;
        m_layout = VK_NULL_HANDLE;
        m_desc = {};
    }

    bool VulkanDescriptorSetLayout::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_layout != VK_NULL_HANDLE;
    }

    bool VulkanDescriptorSetLayout::IsCompatibleWith(
        const VulkanContext& context
    ) const noexcept
    {
        return m_context == &context;
    }

    VkDescriptorSetLayout VulkanDescriptorSetLayout::GetHandle() const noexcept
    {
        return m_layout;
    }

    std::optional<DescriptorBindingDesc>
    VulkanDescriptorSetLayout::GetBindingDesc(
        std::uint32_t binding
    ) const noexcept
    {
        const auto iterator = std::find_if(
            m_desc.bindings.begin(),
            m_desc.bindings.end(),
            [binding](const DescriptorBindingDesc& candidate)
            {
                return candidate.binding == binding;
            }
        );

        if (iterator == m_desc.bindings.end())
        {
            return std::nullopt;
        }

        return *iterator;
    }

    // VulkanDescriptorPool

    VulkanDescriptorPool::~VulkanDescriptorPool()
    {
        Shutdown();
    }

    bool VulkanDescriptorPool::Initialize(
        VulkanContext& context,
        const VulkanDescriptorPoolDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan descriptor pool is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a descriptor pool from an uninitialized context.";
            return false;
        }

        if (desc.maxSets == 0U)
        {
            error = "Descriptor pool maxSets must be greater than zero.";
            return false;
        }

        if (desc.sizes.empty())
        {
            error = "Descriptor pool requires at least one pool size.";
            return false;
        }

        for (std::size_t index = 0U;
             index < desc.sizes.size();
             ++index)
        {
            const VkDescriptorPoolSize& size = desc.sizes[index];

            if (size.descriptorCount == 0U ||
                !IsSupportedPoolDescriptorType(size.type))
            {
                error = "Descriptor pool contains an unsupported type or zero descriptor count.";
                return false;
            }

            for (std::size_t previous = 0U;
                 previous < index;
                 ++previous)
            {
                if (desc.sizes[previous].type == size.type)
                {
                    error = "Descriptor pool contains duplicate descriptor types.";
                    return false;
                }
            }
        }

        VkDescriptorPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        info.flags = desc.flags;
        info.maxSets = desc.maxSets;
        info.poolSizeCount = static_cast<std::uint32_t>(desc.sizes.size());
        info.pPoolSizes = desc.sizes.data();

        VkDescriptorPool pool = VK_NULL_HANDLE;
        const VkResult result = vkCreateDescriptorPool(
            context.GetDevice(),
            &info,
            nullptr,
            &pool
        );

        if (result != VK_SUCCESS)
        {
            error = DescriptorVkError("vkCreateDescriptorPool", result);
            return false;
        }

        m_context = &context;
        m_pool = pool;
        m_maxSets = desc.maxSets;
        m_allocatedSetCount = 0U;
        return true;
    }

    void VulkanDescriptorPool::Shutdown() noexcept
    {
        if (m_pool != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroyDescriptorPool(
                m_context->GetDevice(),
                m_pool,
                nullptr
            );
        }

        m_context = nullptr;
        m_pool = VK_NULL_HANDLE;
        m_maxSets = 0U;
        m_allocatedSetCount = 0U;
    }

    bool VulkanDescriptorPool::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_pool != VK_NULL_HANDLE;
    }

    VkDescriptorPool VulkanDescriptorPool::GetHandle() const noexcept
    {
        return m_pool;
    }

    bool VulkanDescriptorPool::Allocate(
        const VulkanDescriptorSetLayout& layout,
        VulkanDescriptorSet& output,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() ||
            !layout.IsInitialized() ||
            !layout.IsCompatibleWith(*m_context))
        {
            error = "Descriptor allocation requires a compatible initialized pool and layout.";
            return false;
        }

        if (m_allocatedSetCount >= m_maxSets)
        {
            error = "Descriptor pool has reached its configured maxSets capacity.";
            return false;
        }

        if (output.m_set != VK_NULL_HANDLE)
        {
            error = "Output descriptor set view is already assigned.";
            return false;
        }

        const VkDescriptorSetLayout layoutHandle = layout.GetHandle();

        VkDescriptorSetAllocateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        info.descriptorPool = m_pool;
        info.descriptorSetCount = 1U;
        info.pSetLayouts = &layoutHandle;

        VkDescriptorSet set = VK_NULL_HANDLE;
        const VkResult result = vkAllocateDescriptorSets(
            m_context->GetDevice(),
            &info,
            &set
        );

        if (result != VK_SUCCESS)
        {
            error = DescriptorVkError("vkAllocateDescriptorSets", result);
            return false;
        }

        output.Set(*this, layout, set);
        ++m_allocatedSetCount;
        return true;
    }

    // VulkanDescriptorSet

    void VulkanDescriptorSet::Set(
        VulkanDescriptorPool& pool,
        const VulkanDescriptorSetLayout& layout,
        VkDescriptorSet handle
    ) noexcept
    {
        m_pool = &pool;
        m_layout = &layout;
        m_set = handle;
    }

    bool VulkanDescriptorSet::IsInitialized() const noexcept
    {
        return m_pool != nullptr &&
            m_layout != nullptr &&
            m_pool->IsInitialized() &&
            m_layout->IsInitialized() &&
            m_set != VK_NULL_HANDLE &&
            m_layout->IsCompatibleWith(*m_pool->m_context);
    }

    VkDescriptorSet VulkanDescriptorSet::GetHandle() const noexcept
    {
        return m_set;
    }

    bool VulkanDescriptorSet::ValidateBinding(
        std::uint32_t binding,
        std::uint32_t arrayElement,
        DescriptorResourceType expectedType,
        std::string& error
    ) const
    {
        if (!IsInitialized())
        {
            error = "Vulkan descriptor set view is invalid or its pool/layout has expired.";
            return false;
        }

        const auto desc = m_layout->GetBindingDesc(binding);

        if (!desc.has_value())
        {
            error = "Descriptor set layout does not contain the requested binding.";
            return false;
        }

        if (desc->resourceType != expectedType)
        {
            error = "Descriptor binding resource type does not match the requested write.";
            return false;
        }

        if (arrayElement >= desc->descriptorCount)
        {
            error = "Descriptor array element is outside the binding range.";
            return false;
        }

        return true;
    }

    bool VulkanDescriptorSet::WriteUniformBuffer(
        std::uint32_t binding,
        std::uint32_t arrayElement,
        const VulkanBuffer& buffer,
        VkDeviceSize offset,
        VkDeviceSize range,
        std::string& error
    ) const
    {
        error.clear();

        if (!ValidateBinding(
            binding,
            arrayElement,
            DescriptorResourceType::UniformBuffer,
            error
        ))
        {
            return false;
        }

        if (!buffer.IsInitialized() ||
            !buffer.IsCompatibleWith(*m_pool->m_context) ||
            (buffer.GetUsage() & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) == 0U)
        {
            error = "Uniform descriptor requires a compatible buffer with uniform-buffer usage.";
            return false;
        }

        if (range == 0U ||
            offset > buffer.GetSize() ||
            range > buffer.GetSize() - offset)
        {
            error = "Uniform descriptor offset or range exceeds buffer capacity.";
            return false;
        }

        const VkPhysicalDeviceLimits& limits =
            m_pool->m_context->GetPhysicalDeviceProperties().limits;

        if (range > limits.maxUniformBufferRange ||
            (limits.minUniformBufferOffsetAlignment > 0U &&
             (offset % limits.minUniformBufferOffsetAlignment) != 0U))
        {
            error = "Uniform descriptor range or offset violates physical-device limits.";
            return false;
        }

        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = buffer.GetHandle();
        bufferInfo.offset = offset;
        bufferInfo.range = range;

        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = m_set;
        write.dstBinding = binding;
        write.dstArrayElement = arrayElement;
        write.descriptorCount = 1U;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.pBufferInfo = &bufferInfo;

        vkUpdateDescriptorSets(
            m_pool->m_context->GetDevice(),
            1U,
            &write,
            0U,
            nullptr
        );

        return true;
    }

    bool VulkanDescriptorSet::WriteSampledImage(
        std::uint32_t binding,
        std::uint32_t arrayElement,
        const VulkanImage& image,
        VkImageLayout imageLayout,
        std::string& error
    ) const
    {
        error.clear();

        if (!ValidateBinding(
            binding,
            arrayElement,
            DescriptorResourceType::SampledTexture,
            error
        ))
        {
            return false;
        }

        if (!image.IsInitialized() ||
            !image.IsCompatibleWith(*m_pool->m_context) ||
            (image.GetUsage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0U)
        {
            error = "Sampled-image descriptor requires a compatible image with sampled usage.";
            return false;
        }

        if (imageLayout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
            imageLayout != VK_IMAGE_LAYOUT_GENERAL &&
            imageLayout != VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL)
        {
            error = "Sampled-image descriptor layout must be shader-read-only, depth-read-only, or general.";
            return false;
        }

        VkDescriptorImageInfo imageInfo{};
        imageInfo.imageView = image.GetView();
        imageInfo.imageLayout = imageLayout;
        imageInfo.sampler = VK_NULL_HANDLE;

        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = m_set;
        write.dstBinding = binding;
        write.dstArrayElement = arrayElement;
        write.descriptorCount = 1U;
        write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        write.pImageInfo = &imageInfo;

        vkUpdateDescriptorSets(
            m_pool->m_context->GetDevice(),
            1U,
            &write,
            0U,
            nullptr
        );

        return true;
    }

    bool VulkanDescriptorSet::WriteSampler(
        std::uint32_t binding,
        std::uint32_t arrayElement,
        const VulkanSampler& sampler,
        std::string& error
    ) const
    {
        error.clear();

        if (!ValidateBinding(
            binding,
            arrayElement,
            DescriptorResourceType::Sampler,
            error
        ))
        {
            return false;
        }

        if (!sampler.IsInitialized() ||
            !sampler.IsCompatibleWith(*m_pool->m_context))
        {
            error = "Sampler descriptor requires a compatible initialized Vulkan sampler.";
            return false;
        }

        VkDescriptorImageInfo imageInfo{};
        imageInfo.sampler = sampler.GetHandle();

        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = m_set;
        write.dstBinding = binding;
        write.dstArrayElement = arrayElement;
        write.descriptorCount = 1U;
        write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        write.pImageInfo = &imageInfo;

        vkUpdateDescriptorSets(
            m_pool->m_context->GetDevice(),
            1U,
            &write,
            0U,
            nullptr
        );

        return true;
    }
}
