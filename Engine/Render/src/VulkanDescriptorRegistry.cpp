#include <Katz/Render/VulkanDescriptorRegistry.hpp>

#include <algorithm>
#include <exception>
#include <limits>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        bool GetNativeDescriptorType(
            DescriptorResourceType resourceType,
            VkDescriptorType& output
        ) noexcept
        {
            switch (resourceType)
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
            }

            return false;
        }
    }

    VulkanDescriptorRegistry::~VulkanDescriptorRegistry()
    {
        Shutdown();
    }

    bool VulkanDescriptorRegistry::Initialize(
        VulkanContext& context,
        VulkanBufferRegistry& buffers,
        VulkanTextureRegistry& textures,
        VulkanSamplerRegistry& samplers,
        std::uint32_t maximumLayoutCount,
        std::uint32_t maximumSetCount,
        std::uint32_t maximumBindingsPerSet,
        std::uint32_t maximumElementsPerSet,
        std::string& error
    )
    {
        error.clear();

        if (m_context != nullptr)
        {
            error = "Vulkan descriptor registry is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized() ||
            !buffers.IsInitialized() ||
            !textures.IsInitialized() ||
            !samplers.IsInitialized())
        {
            error = "Vulkan descriptor registry dependencies must be initialized first.";
            return false;
        }

        m_context = &context;
        m_buffers = &buffers;
        m_textures = &textures;
        m_samplers = &samplers;

        m_maximumLayoutCount = maximumLayoutCount;
        m_maximumSetCount = maximumSetCount;
        m_maximumBindingsPerSet = maximumBindingsPerSet;
        m_maximumElementsPerSet = maximumElementsPerSet;

        return true;
    }

    void VulkanDescriptorRegistry::Shutdown() noexcept
    {
        // Descriptor pools and sets must be destroyed before their layouts
        // and before the resources referenced by their descriptor elements.
        for (SetSlot& slot : m_setSlots)
        {
            if (!slot.active)
            {
                continue;
            }

            slot.native = {};
            slot.pool.reset();

            for (const DescriptorElement& element : slot.elements)
            {
                if (element.initialized &&
                    m_buffers != nullptr &&
                    m_textures != nullptr &&
                    m_samplers != nullptr)
                {
                    std::string ignoredError;
                    (void)ReleaseElementReference(element, ignoredError);
                }
            }

            if (slot.layout.IsValid() &&
                static_cast<std::size_t>(slot.layout.index) < m_layoutSlots.size())
            {
                LayoutSlot& layout = m_layoutSlots[slot.layout.index];

                if (layout.active &&
                    layout.generation == slot.layout.generation &&
                    layout.referenceCount != 0U)
                {
                    --layout.referenceCount;
                }
            }

            slot.elements.clear();
            slot.layout = {};
            slot.active = false;
        }

        m_setSlots.clear();
        m_freeSetSlots.clear();

        for (LayoutSlot& slot : m_layoutSlots)
        {
            if (slot.native != nullptr)
            {
                slot.native->Shutdown();
                slot.native.reset();
            }

            slot.desc = {};
            slot.referenceCount = 0U;
            slot.active = false;
        }

        m_layoutSlots.clear();
        m_freeLayoutSlots.clear();

        m_context = nullptr;
        m_buffers = nullptr;
        m_textures = nullptr;
        m_samplers = nullptr;

        m_maximumLayoutCount = 0U;
        m_maximumSetCount = 0U;
        m_maximumBindingsPerSet = 0U;
        m_maximumElementsPerSet = 0U;
    }

    bool VulkanDescriptorRegistry::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_buffers != nullptr &&
            m_buffers->IsInitialized() &&
            m_textures != nullptr &&
            m_textures->IsInitialized() &&
            m_samplers != nullptr &&
            m_samplers->IsInitialized();
    }

    std::uint32_t VulkanDescriptorRegistry::NextGeneration(
        std::uint32_t generation
    ) noexcept
    {
        ++generation;

        if (generation == 0U)
        {
            generation = 1U;
        }

        return generation;
    }

    bool VulkanDescriptorRegistry::IsLayoutHandleValid(
        DescriptorSetLayoutHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            static_cast<std::size_t>(handle.index) >= m_layoutSlots.size())
        {
            return false;
        }

        const LayoutSlot& slot = m_layoutSlots[handle.index];

        return slot.active &&
            slot.generation == handle.generation &&
            slot.native != nullptr &&
            slot.native->IsInitialized();
    }

    bool VulkanDescriptorRegistry::IsSetHandleValid(
        DescriptorSetHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            static_cast<std::size_t>(handle.index) >= m_setSlots.size())
        {
            return false;
        }

        const SetSlot& slot = m_setSlots[handle.index];

        return slot.active &&
            slot.generation == handle.generation &&
            slot.pool != nullptr &&
            slot.pool->IsInitialized() &&
            slot.native.IsInitialized() &&
            IsLayoutHandleValid(slot.layout);
    }

    DescriptorSetLayoutCreateResult
    VulkanDescriptorRegistry::CreateDescriptorSetLayout(
        const DescriptorSetLayoutDesc& desc
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Vulkan descriptor registry is not initialized."};
        }

        if (m_maximumBindingsPerSet != 0U &&
            desc.bindings.size() >
                static_cast<std::size_t>(m_maximumBindingsPerSet))
        {
            return {{}, "Descriptor set layout exceeds the configured binding limit."};
        }

        std::uint64_t totalElements = 0U;

        for (const DescriptorBindingDesc& binding : desc.bindings)
        {
            if (binding.descriptorCount == 0U)
            {
                return {{}, "Descriptor binding count must be greater than zero."};
            }

            if (totalElements >
                std::numeric_limits<std::uint64_t>::max() -
                    static_cast<std::uint64_t>(binding.descriptorCount))
            {
                return {{}, "Descriptor set layout element count overflowed."};
            }

            totalElements += binding.descriptorCount;
        }

        if (totalElements >
            static_cast<std::uint64_t>(
                std::numeric_limits<std::uint32_t>::max()
            ))
        {
            return {{}, "Descriptor set layout element count exceeds the supported range."};
        }

        if (m_maximumElementsPerSet != 0U &&
            totalElements > static_cast<std::uint64_t>(m_maximumElementsPerSet))
        {
            return {{}, "Descriptor set layout exceeds the configured element limit."};
        }

        const bool reusingSlot = !m_freeLayoutSlots.empty();

        if (!reusingSlot &&
            m_maximumLayoutCount != 0U &&
            m_layoutSlots.size() >=
                static_cast<std::size_t>(m_maximumLayoutCount))
        {
            return {{}, "Configured Vulkan descriptor-set layout capacity exhausted."};
        }

        if (!reusingSlot &&
            m_layoutSlots.size() >=
                static_cast<std::size_t>(DescriptorSetLayoutHandle::InvalidIndex))
        {
            return {{}, "Vulkan descriptor-set layout handle capacity exhausted."};
        }

        try
        {
            auto native = std::make_unique<VulkanDescriptorSetLayout>();
            std::string error;

            if (!native->Initialize(*m_context, desc, error))
            {
                return {{}, std::move(error)};
            }

            std::uint32_t index = 0U;

            if (reusingSlot)
            {
                index = m_freeLayoutSlots.back();
            }
            else
            {
                index = static_cast<std::uint32_t>(m_layoutSlots.size());
                m_layoutSlots.emplace_back();
            }

            LayoutSlot& slot = m_layoutSlots[index];
            slot.desc = desc;
            slot.referenceCount = 0U;
            slot.native = std::move(native);
            slot.active = true;

            if (reusingSlot)
            {
                m_freeLayoutSlots.pop_back();
            }

            return {
                DescriptorSetLayoutHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Vulkan descriptor-set layout creation failed: ") +
                    exception.what()
            };
        }
    }

    bool VulkanDescriptorRegistry::DestroyDescriptorSetLayout(
        DescriptorSetLayoutHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan descriptor registry is not initialized.";
            return false;
        }

        if (!IsLayoutHandleValid(handle))
        {
            error = "Invalid or stale Vulkan descriptor-set layout handle.";
            return false;
        }

        LayoutSlot& slot = m_layoutSlots[handle.index];

        if (slot.referenceCount != 0U)
        {
            error = "Cannot destroy a descriptor-set layout while descriptor sets or pipelines reference it.";
            return false;
        }

        try
        {
            m_freeLayoutSlots.reserve(m_freeLayoutSlots.size() + 1U);
        }
        catch (const std::exception& exception)
        {
            error = std::string("Failed to prepare descriptor-set layout slot release: ") +
                exception.what();
            return false;
        }

        slot.native->Shutdown();
        slot.native.reset();
        slot.desc = {};
        slot.referenceCount = 0U;
        slot.active = false;
        slot.generation = NextGeneration(slot.generation);

        m_freeLayoutSlots.push_back(handle.index);
        return true;
    }

    bool VulkanDescriptorRegistry::IsDescriptorSetLayoutValid(
        DescriptorSetLayoutHandle handle
    ) const noexcept
    {
        return IsInitialized() && IsLayoutHandleValid(handle);
    }

    std::optional<DescriptorSetLayoutDesc>
    VulkanDescriptorRegistry::GetDescriptorSetLayoutDesc(
        DescriptorSetLayoutHandle handle
    ) const
    {
        if (!IsInitialized() || !IsLayoutHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_layoutSlots[handle.index].desc;
    }

    DescriptorSetCreateResult VulkanDescriptorRegistry::CreateDescriptorSet(
        DescriptorSetLayoutHandle layoutHandle
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Vulkan descriptor registry is not initialized."};
        }

        if (!IsLayoutHandleValid(layoutHandle))
        {
            return {{}, "Invalid or stale Vulkan descriptor-set layout handle."};
        }

        const bool reusingSlot = !m_freeSetSlots.empty();

        if (!reusingSlot &&
            m_maximumSetCount != 0U &&
            m_setSlots.size() >= static_cast<std::size_t>(m_maximumSetCount))
        {
            return {{}, "Configured Vulkan descriptor-set capacity exhausted."};
        }

        if (!reusingSlot &&
            m_setSlots.size() >=
                static_cast<std::size_t>(DescriptorSetHandle::InvalidIndex))
        {
            return {{}, "Vulkan descriptor-set handle capacity exhausted."};
        }

        try
        {
            const LayoutSlot& layoutSlot = m_layoutSlots[layoutHandle.index];
            std::vector<VkDescriptorPoolSize> poolSizes;

            for (const DescriptorBindingDesc& binding : layoutSlot.desc.bindings)
            {
                VkDescriptorType nativeType{VK_DESCRIPTOR_TYPE_MAX_ENUM};

                if (!GetNativeDescriptorType(binding.resourceType, nativeType))
                {
                    return {{}, "Descriptor layout contains an unsupported resource type."};
                }

                auto existing = std::find_if(
                    poolSizes.begin(),
                    poolSizes.end(),
                    [nativeType](const VkDescriptorPoolSize& size)
                    {
                        return size.type == nativeType;
                    }
                );

                if (existing == poolSizes.end())
                {
                    poolSizes.push_back({
                        nativeType,
                        binding.descriptorCount
                    });
                }
                else
                {
                    if (existing->descriptorCount >
                        std::numeric_limits<std::uint32_t>::max() -
                            binding.descriptorCount)
                    {
                        return {{}, "Descriptor pool size count overflowed."};
                    }

                    existing->descriptorCount += binding.descriptorCount;
                }
            }

            // The low-level wrapper requires a nonempty pool-size list.
            // This unused entry supports layouts containing no bindings.
            if (poolSizes.empty())
            {
                poolSizes.push_back({
                    VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                    1U
                });
            }

            VulkanDescriptorPoolDesc poolDesc{};
            poolDesc.maxSets = 1U;
            poolDesc.sizes = std::move(poolSizes);

            auto pool = std::make_unique<VulkanDescriptorPool>();
            std::string error;

            if (!pool->Initialize(*m_context, poolDesc, error))
            {
                return {{}, std::move(error)};
            }

            VulkanDescriptorSet nativeSet;

            if (!pool->Allocate(
                *layoutSlot.native,
                nativeSet,
                error
            ))
            {
                return {{}, std::move(error)};
            }

            std::vector<DescriptorElement> elements;
            std::size_t elementCount = 0U;

            for (const DescriptorBindingDesc& binding : layoutSlot.desc.bindings)
            {
                elementCount += static_cast<std::size_t>(binding.descriptorCount);
            }

            elements.reserve(elementCount);

            for (const DescriptorBindingDesc& binding : layoutSlot.desc.bindings)
            {
                for (std::uint32_t arrayElement = 0U;
                    arrayElement < binding.descriptorCount;
                    ++arrayElement)
                {
                    DescriptorElement element{};
                    element.binding = binding.binding;
                    element.arrayElement = arrayElement;
                    element.resourceType = binding.resourceType;
                    elements.push_back(element);
                }
            }

            // Allocate any new registry slot before acquiring the layout
            // reference, so allocation failures cannot leak a reference.
            std::uint32_t index = 0U;

            if (reusingSlot)
            {
                index = m_freeSetSlots.back();
            }
            else
            {
                index = static_cast<std::uint32_t>(m_setSlots.size());
                m_setSlots.emplace_back();
            }

            LayoutSlot& mutableLayout = m_layoutSlots[layoutHandle.index];

            if (mutableLayout.referenceCount ==
                std::numeric_limits<std::uint32_t>::max())
            {
                if (!reusingSlot)
                {
                    m_setSlots.pop_back();
                }

                return {{}, "Descriptor-set layout reference count capacity exhausted."};
            }

            ++mutableLayout.referenceCount;

            SetSlot& slot = m_setSlots[index];
            slot.layout = layoutHandle;
            slot.elements = std::move(elements);
            slot.pool = std::move(pool);
            slot.native = nativeSet;
            slot.active = true;

            if (reusingSlot)
            {
                m_freeSetSlots.pop_back();
            }

            return {
                DescriptorSetHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Vulkan descriptor-set creation failed: ") +
                    exception.what()
            };
        }
    }

    bool VulkanDescriptorRegistry::DestroyDescriptorSet(
        DescriptorSetHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan descriptor registry is not initialized.";
            return false;
        }

        if (!IsSetHandleValid(handle))
        {
            error = "Invalid or stale Vulkan descriptor-set handle.";
            return false;
        }

        SetSlot& slot = m_setSlots[handle.index];

        try
        {
            m_freeSetSlots.reserve(m_freeSetSlots.size() + 1U);
        }
        catch (const std::exception& exception)
        {
            error = std::string("Failed to prepare descriptor-set slot release: ") +
                exception.what();
            return false;
        }

        // Verify all reference bookkeeping before destroying the native set.
        if (!IsLayoutHandleValid(slot.layout) ||
            m_layoutSlots[slot.layout.index].referenceCount == 0U)
        {
            error = "Descriptor set has an invalid layout reference.";
            return false;
        }

        for (const DescriptorElement& element : slot.elements)
        {
            if (!element.initialized)
            {
                continue;
            }

            bool validReference = false;

            switch (element.resourceType)
            {
            case DescriptorResourceType::UniformBuffer:
                validReference =
                    m_buffers->IsBufferValid(element.buffer) &&
                    m_buffers->GetReferenceCount(element.buffer) != 0U;
                break;

            case DescriptorResourceType::SampledTexture:
                validReference =
                    m_textures->IsTextureValid(element.texture) &&
                    m_textures->GetReferenceCount(element.texture) != 0U;
                break;

            case DescriptorResourceType::Sampler:
                validReference =
                    m_samplers->IsSamplerValid(element.sampler) &&
                    m_samplers->GetReferenceCount(element.sampler) != 0U;
                break;
            }

            if (!validReference)
            {
                error = "Descriptor set contains a stale resource reference.";
                return false;
            }
        }

        // Destroy the pool-owned native set before releasing its resources.
        slot.native = {};
        slot.pool.reset();

        for (const DescriptorElement& element : slot.elements)
        {
            if (element.initialized)
            {
                std::string releaseError;

                if (!ReleaseElementReference(element, releaseError))
                {
                    error = "Descriptor set was destroyed, but a resource reference "
                        "could not be released: " + releaseError;
                }
            }
        }

        --m_layoutSlots[slot.layout.index].referenceCount;

        slot.elements.clear();
        slot.layout = {};
        slot.active = false;
        slot.generation = NextGeneration(slot.generation);

        m_freeSetSlots.push_back(handle.index);
        return error.empty();
    }

    bool VulkanDescriptorRegistry::IsDescriptorSetValid(
        DescriptorSetHandle handle
    ) const noexcept
    {
        return IsInitialized() && IsSetHandleValid(handle);
    }

    std::optional<DescriptorSetLayoutHandle>
    VulkanDescriptorRegistry::GetDescriptorSetLayout(
        DescriptorSetHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsSetHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_setSlots[handle.index].layout;
    }
    std::optional<std::size_t> VulkanDescriptorRegistry::FindElement(
        const SetSlot& slot,
        std::uint32_t binding,
        std::uint32_t arrayElement
    ) const noexcept
    {
        for (std::size_t index = 0U; index < slot.elements.size(); ++index)
        {
            const DescriptorElement& element = slot.elements[index];

            if (element.binding == binding &&
                element.arrayElement == arrayElement)
            {
                return index;
            }
        }

        return std::nullopt;
    }

    bool VulkanDescriptorRegistry::ReleaseElementReference(
        const DescriptorElement& element,
        std::string& error
    )
    {
        error.clear();

        if (!element.initialized)
        {
            return true;
        }

        switch (element.resourceType)
        {
        case DescriptorResourceType::UniformBuffer:
            return m_buffers->ReleaseReference(element.buffer, error);

        case DescriptorResourceType::SampledTexture:
            return m_textures->ReleaseReference(element.texture, error);

        case DescriptorResourceType::Sampler:
            return m_samplers->ReleaseReference(element.sampler, error);
        }

        error = "Descriptor element has an unsupported resource type.";
        return false;
    }

    bool VulkanDescriptorRegistry::WriteDescriptorBuffer(
        DescriptorSetHandle setHandle,
        std::uint32_t binding,
        std::uint32_t arrayElement,
        BufferHandle bufferHandle,
        std::uint64_t offset,
        std::uint64_t range,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsSetHandleValid(setHandle))
        {
            error = "Invalid or stale Vulkan descriptor-set handle.";
            return false;
        }

        SetSlot& set = m_setSlots[setHandle.index];
        const auto elementIndex = FindElement(set, binding, arrayElement);

        if (!elementIndex.has_value())
        {
            error = "Descriptor binding or array element does not exist in this set.";
            return false;
        }

        DescriptorElement& element = set.elements[*elementIndex];

        if (element.resourceType != DescriptorResourceType::UniformBuffer)
        {
            error = "Descriptor binding is not a uniform buffer.";
            return false;
        }

        const auto bufferDesc = m_buffers->GetBufferDesc(bufferHandle);
        const VulkanBuffer* nativeBuffer =
            m_buffers->GetNativeBuffer(bufferHandle);

        if (!bufferDesc.has_value() ||
            nativeBuffer == nullptr ||
            bufferDesc->usage != BufferUsage::Uniform)
        {
            error = "Descriptor uniform buffer handle is invalid or has incompatible usage.";
            return false;
        }

        if (range == 0U ||
            offset > bufferDesc->sizeBytes ||
            range > bufferDesc->sizeBytes - offset)
        {
            error = "Descriptor uniform buffer range exceeds buffer capacity.";
            return false;
        }

        const bool sameResource =
            element.initialized && element.buffer == bufferHandle;

        if (!sameResource &&
            !m_buffers->AcquireReference(bufferHandle, error))
        {
            return false;
        }

        if (!set.native.WriteUniformBuffer(
            binding,
            arrayElement,
            *nativeBuffer,
            static_cast<VkDeviceSize>(offset),
            static_cast<VkDeviceSize>(range),
            error
        ))
        {
            if (!sameResource)
            {
                std::string ignoredError;
                (void)m_buffers->ReleaseReference(bufferHandle, ignoredError);
            }

            return false;
        }

        bool releasedOld = true;

        if (element.initialized && !sameResource)
        {
            std::string releaseError;
            releasedOld = ReleaseElementReference(element, releaseError);

            if (!releasedOld)
            {
                error = "Descriptor buffer was updated, but its previous resource "
                    "reference could not be released: " + releaseError;
            }
        }

        element.initialized = true;
        element.buffer = bufferHandle;
        element.texture = {};
        element.sampler = {};
        element.offset = offset;
        element.range = range;

        return releasedOld;
    }

    bool VulkanDescriptorRegistry::WriteDescriptorTexture(
        DescriptorSetHandle setHandle,
        std::uint32_t binding,
        std::uint32_t arrayElement,
        TextureHandle textureHandle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsSetHandleValid(setHandle))
        {
            error = "Invalid or stale Vulkan descriptor-set handle.";
            return false;
        }

        SetSlot& set = m_setSlots[setHandle.index];
        const auto elementIndex = FindElement(set, binding, arrayElement);

        if (!elementIndex.has_value())
        {
            error = "Descriptor binding or array element does not exist in this set.";
            return false;
        }

        DescriptorElement& element = set.elements[*elementIndex];

        if (element.resourceType != DescriptorResourceType::SampledTexture)
        {
            error = "Descriptor binding is not a sampled texture.";
            return false;
        }

        const VulkanImage* nativeImage =
            m_textures->GetNativeImage(textureHandle);

        if (nativeImage == nullptr)
        {
            error = "Invalid or stale Vulkan texture handle.";
            return false;
        }

        const bool sameResource =
            element.initialized && element.texture == textureHandle;

        if (!sameResource &&
            !m_textures->AcquireReference(textureHandle, error))
        {
            return false;
        }

        const VkImageLayout imageLayout =
            nativeImage->GetAspect() == VK_IMAGE_ASPECT_DEPTH_BIT
                ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                : m_textures->GetCurrentLayout(textureHandle);

        if (!set.native.WriteSampledImage(
            binding,
            arrayElement,
            *nativeImage,
            imageLayout,
            error
        ))
        {
            if (!sameResource)
            {
                std::string ignoredError;
                (void)m_textures->ReleaseReference(textureHandle, ignoredError);
            }

            return false;
        }

        bool releasedOld = true;

        if (element.initialized && !sameResource)
        {
            std::string releaseError;
            releasedOld = ReleaseElementReference(element, releaseError);

            if (!releasedOld)
            {
                error = "Descriptor texture was updated, but its previous resource "
                    "reference could not be released: " + releaseError;
            }
        }

        element.initialized = true;
        element.buffer = {};
        element.texture = textureHandle;
        element.sampler = {};
        element.offset = 0U;
        element.range = 0U;

        return releasedOld;
    }

    bool VulkanDescriptorRegistry::WriteDescriptorSampler(
        DescriptorSetHandle setHandle,
        std::uint32_t binding,
        std::uint32_t arrayElement,
        SamplerHandle samplerHandle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsSetHandleValid(setHandle))
        {
            error = "Invalid or stale Vulkan descriptor-set handle.";
            return false;
        }

        SetSlot& set = m_setSlots[setHandle.index];
        const auto elementIndex = FindElement(set, binding, arrayElement);

        if (!elementIndex.has_value())
        {
            error = "Descriptor binding or array element does not exist in this set.";
            return false;
        }

        DescriptorElement& element = set.elements[*elementIndex];

        if (element.resourceType != DescriptorResourceType::Sampler)
        {
            error = "Descriptor binding is not a sampler.";
            return false;
        }

        const VulkanSampler* nativeSampler =
            m_samplers->GetNativeSampler(samplerHandle);

        if (nativeSampler == nullptr)
        {
            error = "Invalid or stale Vulkan sampler handle.";
            return false;
        }

        const bool sameResource =
            element.initialized && element.sampler == samplerHandle;

        if (!sameResource &&
            !m_samplers->AcquireReference(samplerHandle, error))
        {
            return false;
        }

        if (!set.native.WriteSampler(
            binding,
            arrayElement,
            *nativeSampler,
            error
        ))
        {
            if (!sameResource)
            {
                std::string ignoredError;
                (void)m_samplers->ReleaseReference(samplerHandle, ignoredError);
            }

            return false;
        }

        bool releasedOld = true;

        if (element.initialized && !sameResource)
        {
            std::string releaseError;
            releasedOld = ReleaseElementReference(element, releaseError);

            if (!releasedOld)
            {
                error = "Descriptor sampler was updated, but its previous resource "
                    "reference could not be released: " + releaseError;
            }
        }

        element.initialized = true;
        element.buffer = {};
        element.texture = {};
        element.sampler = samplerHandle;
        element.offset = 0U;
        element.range = 0U;

        return releasedOld;
    }

    bool VulkanDescriptorRegistry::IsDescriptorSetComplete(
        DescriptorSetHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsSetHandleValid(handle))
        {
            return false;
        }

        const SetSlot& slot = m_setSlots[handle.index];

        for (const DescriptorElement& element : slot.elements)
        {
            if (!element.initialized)
            {
                return false;
            }

            switch (element.resourceType)
            {
            case DescriptorResourceType::UniformBuffer:
            {
                const auto desc = m_buffers->GetBufferDesc(element.buffer);

                if (!desc.has_value() ||
                    desc->usage != BufferUsage::Uniform ||
                    element.range == 0U ||
                    element.offset > desc->sizeBytes ||
                    element.range > desc->sizeBytes - element.offset)
                {
                    return false;
                }

                break;
            }

            case DescriptorResourceType::SampledTexture:
                if (!m_textures->IsTextureValid(element.texture))
                {
                    return false;
                }
                break;

            case DescriptorResourceType::Sampler:
                if (!m_samplers->IsSamplerValid(element.sampler))
                {
                    return false;
                }
                break;
            }
        }

        return true;
    }

    bool VulkanDescriptorRegistry::AcquireLayoutReference(
        DescriptorSetLayoutHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsLayoutHandleValid(handle))
        {
            error = "Cannot reference an invalid or stale descriptor-set layout.";
            return false;
        }

        LayoutSlot& slot = m_layoutSlots[handle.index];

        if (slot.referenceCount == std::numeric_limits<std::uint32_t>::max())
        {
            error = "Descriptor-set layout reference count capacity exhausted.";
            return false;
        }

        ++slot.referenceCount;
        return true;
    }

    bool VulkanDescriptorRegistry::ReleaseLayoutReference(
        DescriptorSetLayoutHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !IsLayoutHandleValid(handle))
        {
            error = "Cannot release a reference to an invalid or stale descriptor-set layout.";
            return false;
        }

        LayoutSlot& slot = m_layoutSlots[handle.index];

        if (slot.referenceCount == 0U)
        {
            error = "Descriptor-set layout has no external references to release.";
            return false;
        }

        --slot.referenceCount;
        return true;
    }

    std::uint32_t VulkanDescriptorRegistry::GetLayoutReferenceCount(
        DescriptorSetLayoutHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsLayoutHandleValid(handle))
        {
            return 0U;
        }

        return m_layoutSlots[handle.index].referenceCount;
    }

    const VulkanDescriptorSetLayout* VulkanDescriptorRegistry::GetNativeLayout(
        DescriptorSetLayoutHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsLayoutHandleValid(handle))
        {
            return nullptr;
        }

        return m_layoutSlots[handle.index].native.get();
    }

    const VulkanDescriptorSet* VulkanDescriptorRegistry::GetNativeSet(
        DescriptorSetHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsSetHandleValid(handle))
        {
            return nullptr;
        }

        return &m_setSlots[handle.index].native;
    }

    std::size_t VulkanDescriptorRegistry::GetActiveLayoutCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(
                m_layoutSlots.begin(),
                m_layoutSlots.end(),
                [](const LayoutSlot& slot)
                {
                    return slot.active;
                }
            )
        );
    }

    std::size_t VulkanDescriptorRegistry::GetActiveSetCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(
                m_setSlots.begin(),
                m_setSlots.end(),
                [](const SetSlot& slot)
                {
                    return slot.active;
                }
            )
        );
    }

}
