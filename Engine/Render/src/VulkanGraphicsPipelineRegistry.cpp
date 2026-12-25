#include <Katz/Render/VulkanGraphicsPipelineRegistry.hpp>

#include <algorithm>
#include <cstring>
#include <exception>
#include <limits>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        bool IsValidTopology(PrimitiveTopology value) noexcept
        {
            switch (value)
            {
            case PrimitiveTopology::PointList:
            case PrimitiveTopology::LineList:
            case PrimitiveTopology::LineStrip:
            case PrimitiveTopology::TriangleList:
            case PrimitiveTopology::TriangleStrip:
                return true;
            }

            return false;
        }

        bool IsValidPolygonMode(PolygonMode value) noexcept
        {
            switch (value)
            {
            case PolygonMode::Fill:
            case PolygonMode::Line:
            case PolygonMode::Point:
                return true;
            }

            return false;
        }

        bool IsValidCullMode(CullMode value) noexcept
        {
            switch (value)
            {
            case CullMode::None:
            case CullMode::Front:
            case CullMode::Back:
            case CullMode::FrontAndBack:
                return true;
            }

            return false;
        }

        bool IsValidFrontFace(FrontFace value) noexcept
        {
            switch (value)
            {
            case FrontFace::CounterClockwise:
            case FrontFace::Clockwise:
                return true;
            }

            return false;
        }

        bool IsValidCompareOperation(CompareOperation value) noexcept
        {
            switch (value)
            {
            case CompareOperation::Never:
            case CompareOperation::Less:
            case CompareOperation::Equal:
            case CompareOperation::LessOrEqual:
            case CompareOperation::Greater:
            case CompareOperation::NotEqual:
            case CompareOperation::GreaterOrEqual:
            case CompareOperation::Always:
                return true;
            }

            return false;
        }

        bool IsValidBlendFactor(BlendFactor value) noexcept
        {
            switch (value)
            {
            case BlendFactor::Zero:
            case BlendFactor::One:
            case BlendFactor::SourceColor:
            case BlendFactor::OneMinusSourceColor:
            case BlendFactor::DestinationColor:
            case BlendFactor::OneMinusDestinationColor:
            case BlendFactor::SourceAlpha:
            case BlendFactor::OneMinusSourceAlpha:
            case BlendFactor::DestinationAlpha:
            case BlendFactor::OneMinusDestinationAlpha:
            case BlendFactor::SourceAlphaSaturate:
                return true;
            }

            return false;
        }

        bool IsValidBlendOperation(BlendOperation value) noexcept
        {
            switch (value)
            {
            case BlendOperation::Add:
            case BlendOperation::Subtract:
            case BlendOperation::ReverseSubtract:
            case BlendOperation::Min:
            case BlendOperation::Max:
                return true;
            }

            return false;
        }

        bool IsValidColorWriteMask(ColorWriteMask value) noexcept
        {
            constexpr std::uint8_t validBits = 0x0FU;
            const auto bits = static_cast<std::uint8_t>(value);
            return (bits & static_cast<std::uint8_t>(~validBits)) == 0U;
        }

        std::uint32_t GetAttributeSize(VertexAttributeFormat format) noexcept
        {
            switch (format)
            {
            case VertexAttributeFormat::Float32:
                return 4U;
            case VertexAttributeFormat::Float32x2:
                return 8U;
            case VertexAttributeFormat::Float32x3:
                return 12U;
            case VertexAttributeFormat::Float32x4:
                return 16U;
            case VertexAttributeFormat::UNorm8x4:
                return 4U;
            }

            return 0U;
        }

        bool IsValidVertexInput(const VertexInputLayout& layout) noexcept
        {
            if (layout.attributes.empty())
            {
                return layout.strideBytes == 0U;
            }

            if (layout.strideBytes == 0U)
            {
                return false;
            }

            for (std::size_t i = 0U; i < layout.attributes.size(); ++i)
            {
                const VertexAttributeDesc& attribute = layout.attributes[i];
                const std::uint32_t size =
                    GetAttributeSize(attribute.format);

                if (size == 0U ||
                    attribute.offsetBytes > layout.strideBytes ||
                    size > layout.strideBytes - attribute.offsetBytes)
                {
                    return false;
                }

                for (std::size_t j = 0U; j < i; ++j)
                {
                    if (layout.attributes[j].location == attribute.location)
                    {
                        return false;
                    }
                }
            }

            return true;
        }

        bool IsValidPipelineDescription(
            const GraphicsPipelineDesc& desc,
            std::string& error
        )
        {
            if (!IsValidTopology(desc.topology))
            {
                error = "Unsupported graphics pipeline topology.";
                return false;
            }

            if (!IsValidPolygonMode(desc.rasterization.polygonMode) ||
                !IsValidCullMode(desc.rasterization.cullMode) ||
                !IsValidFrontFace(desc.rasterization.frontFace))
            {
                error = "Graphics pipeline contains invalid rasterization state.";
                return false;
            }

            if (!IsValidCompareOperation(desc.depthState.compareOperation))
            {
                error = "Graphics pipeline contains an invalid depth comparison operation.";
                return false;
            }

            const ColorBlendState& blend = desc.colorBlend;

            if (!IsValidBlendFactor(blend.sourceColorFactor) ||
                !IsValidBlendFactor(blend.destinationColorFactor) ||
                !IsValidBlendFactor(blend.sourceAlphaFactor) ||
                !IsValidBlendFactor(blend.destinationAlphaFactor) ||
                !IsValidBlendOperation(blend.colorOperation) ||
                !IsValidBlendOperation(blend.alphaOperation) ||
                !IsValidColorWriteMask(blend.writeMask))
            {
                error = "Graphics pipeline contains invalid color blend state.";
                return false;
            }

            if (!IsValidVertexInput(desc.vertexInput))
            {
                error = "Graphics pipeline contains an invalid vertex input layout.";
                return false;
            }

            return true;
        }
    }

    VulkanGraphicsPipelineRegistry::~VulkanGraphicsPipelineRegistry()
    {
        Shutdown();
    }

    bool VulkanGraphicsPipelineRegistry::Initialize(
        VulkanContext& context,
        VulkanShaderRegistry& shaders,
        VulkanRenderTargetRegistry& renderTargets,
        VulkanDescriptorRegistry& descriptors,
        std::uint32_t maximumPipelineCount,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan graphics pipeline registry is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized() ||
            !shaders.IsInitialized() ||
            !renderTargets.IsInitialized() ||
            !descriptors.IsInitialized())
        {
            error = "Graphics pipeline registry dependencies must be initialized.";
            return false;
        }

        m_context = &context;
        m_shaders = &shaders;
        m_renderTargets = &renderTargets;
        m_descriptors = &descriptors;
        m_maximumPipelineCount = maximumPipelineCount;

        return true;
    }

    void VulkanGraphicsPipelineRegistry::Shutdown() noexcept
    {
        for (PipelineSlot& slot : m_slots)
        {
            for (NativeVariant& variant : slot.variants)
            {
                variant.pipeline.Shutdown();
                variant.layout.Shutdown();
            }

            slot.variants.clear();

            if (m_descriptors != nullptr)
            {
                for (DescriptorSetLayoutHandle layout : slot.desc.descriptorSetLayouts)
                {
                    std::string ignoredError;
                    (void)m_descriptors->ReleaseLayoutReference(layout, ignoredError);
                }
            }

            slot.active = false;
            slot.desc = {};
            slot.vertexShaderDesc = {};
            slot.fragmentShaderDesc = {};
            slot.vertexBytecode.clear();
            slot.fragmentBytecode.clear();
        }

        m_slots.clear();
        m_freeSlots.clear();

        m_context = nullptr;
        m_shaders = nullptr;
        m_renderTargets = nullptr;
        m_descriptors = nullptr;
        m_maximumPipelineCount = 0U;
    }

    bool VulkanGraphicsPipelineRegistry::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_shaders != nullptr &&
            m_shaders->IsInitialized() &&
            m_renderTargets != nullptr &&
            m_renderTargets->IsInitialized() &&
            m_descriptors != nullptr &&
            m_descriptors->IsInitialized();
    }

    std::uint32_t VulkanGraphicsPipelineRegistry::NextGeneration(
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

    bool VulkanGraphicsPipelineRegistry::IsHandleValid(
        GraphicsPipelineHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            static_cast<std::size_t>(handle.index) >= m_slots.size())
        {
            return false;
        }

        const PipelineSlot& slot = m_slots[handle.index];

        return slot.active && slot.generation == handle.generation;
    }

    GraphicsPipelineCreateResult
    VulkanGraphicsPipelineRegistry::CreateGraphicsPipeline(
        const GraphicsPipelineDesc& desc
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Vulkan graphics pipeline registry is not initialized."};
        }

        std::string validationError;

        if (!IsValidPipelineDescription(desc, validationError))
        {
            return {{}, std::move(validationError)};
        }

        for (DescriptorSetLayoutHandle layout : desc.descriptorSetLayouts)
        {
            if (!m_descriptors->IsDescriptorSetLayoutValid(layout))
            {
                return {{}, "Graphics pipeline contains an invalid or stale descriptor-set layout handle."};
            }
        }

        const std::optional<ShaderDesc> vertexDesc =
            m_shaders->GetShaderDesc(desc.vertexShader);
        const std::optional<ShaderDesc> fragmentDesc =
            m_shaders->GetShaderDesc(desc.fragmentShader);

        if (!vertexDesc.has_value())
        {
            return {{}, "Invalid or stale vertex shader handle."};
        }

        if (!fragmentDesc.has_value())
        {
            return {{}, "Invalid or stale fragment shader handle."};
        }

        if (vertexDesc->stage != ShaderStage::Vertex)
        {
            return {{}, "Graphics pipeline vertex shader must use the vertex stage."};
        }

        if (fragmentDesc->stage != ShaderStage::Fragment)
        {
            return {{}, "Graphics pipeline fragment shader must use the fragment stage."};
        }

        const std::span<const std::byte> vertexBytes =
            m_shaders->GetShaderBytecode(desc.vertexShader);
        const std::span<const std::byte> fragmentBytes =
            m_shaders->GetShaderBytecode(desc.fragmentShader);

        if (vertexBytes.empty() || fragmentBytes.empty() ||
            vertexBytes.size() % sizeof(std::uint32_t) != 0U ||
            fragmentBytes.size() % sizeof(std::uint32_t) != 0U)
        {
            return {{}, "Graphics pipeline shader snapshots contain invalid SPIR-V bytecode."};
        }

        if (m_freeSlots.empty() &&
            m_maximumPipelineCount != 0U &&
            m_slots.size() >= static_cast<std::size_t>(m_maximumPipelineCount))
        {
            return {{}, "Configured Vulkan graphics pipeline capacity exhausted."};
        }

        if (m_freeSlots.empty() &&
            m_slots.size() >=
                static_cast<std::size_t>(GraphicsPipelineHandle::InvalidIndex))
        {
            return {{}, "Vulkan graphics pipeline handle capacity exhausted."};
        }

        std::vector<DescriptorSetLayoutHandle> acquiredLayouts;

        try
        {
            acquiredLayouts.reserve(desc.descriptorSetLayouts.size());

            // Copy aligned words so shader handles can be destroyed immediately
            // after pipeline creation without invalidating future variants.
            std::vector<std::uint32_t> vertexWords(
                vertexBytes.size() / sizeof(std::uint32_t)
            );
            std::vector<std::uint32_t> fragmentWords(
                fragmentBytes.size() / sizeof(std::uint32_t)
            );

            std::memcpy(
                vertexWords.data(),
                vertexBytes.data(),
                vertexBytes.size()
            );
            std::memcpy(
                fragmentWords.data(),
                fragmentBytes.data(),
                fragmentBytes.size()
            );

            GraphicsPipelineDesc storedDesc = desc;
            ShaderDesc storedVertexDesc = *vertexDesc;
            ShaderDesc storedFragmentDesc = *fragmentDesc;

            for (DescriptorSetLayoutHandle layout : desc.descriptorSetLayouts)
            {
                std::string referenceError;

                if (!m_descriptors->AcquireLayoutReference(layout, referenceError))
                {
                    for (DescriptorSetLayoutHandle acquired : acquiredLayouts)
                    {
                        std::string ignoredError;
                        (void)m_descriptors->ReleaseLayoutReference(acquired, ignoredError);
                    }

                    return {
                        {},
                        "Failed to retain a graphics pipeline descriptor-set layout: " +
                            referenceError
                    };
                }

                acquiredLayouts.push_back(layout);
            }

            const bool reusingSlot = !m_freeSlots.empty();
            const std::uint32_t index = reusingSlot
                ? m_freeSlots.back()
                : static_cast<std::uint32_t>(m_slots.size());

            if (!reusingSlot)
            {
                m_slots.emplace_back();
            }

            PipelineSlot& slot = m_slots[index];
            slot.desc = std::move(storedDesc);
            slot.vertexShaderDesc = std::move(storedVertexDesc);
            slot.fragmentShaderDesc = std::move(storedFragmentDesc);
            slot.vertexBytecode = std::move(vertexWords);
            slot.fragmentBytecode = std::move(fragmentWords);
            slot.active = true;

            if (reusingSlot)
            {
                m_freeSlots.pop_back();
            }

            return {
                GraphicsPipelineHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            for (DescriptorSetLayoutHandle acquired : acquiredLayouts)
            {
                std::string ignoredError;
                (void)m_descriptors->ReleaseLayoutReference(acquired, ignoredError);
            }

            return {
                {},
                std::string("Vulkan graphics pipeline creation failed: ") +
                    exception.what()
            };
        }
    }

    bool VulkanGraphicsPipelineRegistry::DestroyGraphicsPipeline(
        GraphicsPipelineHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan graphics pipeline registry is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale Vulkan graphics pipeline handle.";
            return false;
        }

        try
        {
            m_freeSlots.reserve(m_freeSlots.size() + 1U);
        }
        catch (const std::exception& exception)
        {
            error = std::string("Failed to prepare graphics pipeline slot release: ") +
                exception.what();
            return false;
        }

        PipelineSlot& slot = m_slots[handle.index];

        for (NativeVariant& variant : slot.variants)
        {
            variant.pipeline.Shutdown();
            variant.layout.Shutdown();
        }

        slot.variants.clear();

        for (DescriptorSetLayoutHandle layout : slot.desc.descriptorSetLayouts)
        {
            std::string ignoredError;
            (void)m_descriptors->ReleaseLayoutReference(layout, ignoredError);
        }

        slot.desc = {};
        slot.vertexShaderDesc = {};
        slot.fragmentShaderDesc = {};
        slot.vertexBytecode.clear();
        slot.fragmentBytecode.clear();
        slot.active = false;
        slot.generation = NextGeneration(slot.generation);

        m_freeSlots.push_back(handle.index);

        return true;
    }

    bool VulkanGraphicsPipelineRegistry::IsGraphicsPipelineValid(
        GraphicsPipelineHandle handle
    ) const noexcept
    {
        return IsInitialized() && IsHandleValid(handle);
    }

    std::optional<GraphicsPipelineDesc>
    VulkanGraphicsPipelineRegistry::GetGraphicsPipelineDesc(
        GraphicsPipelineHandle handle
    ) const
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_slots[handle.index].desc;
    }

    VkPipeline VulkanGraphicsPipelineRegistry::GetNativePipeline(
        GraphicsPipelineHandle handle,
        RenderTargetHandle target,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Vulkan graphics pipeline registry is not initialized.";
            return VK_NULL_HANDLE;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale Vulkan graphics pipeline handle.";
            return VK_NULL_HANDLE;
        }

        if (!m_renderTargets->IsRenderTargetValid(target))
        {
            error = "Invalid or stale render target handle for graphics pipeline creation.";
            return VK_NULL_HANDLE;
        }

        PipelineSlot& slot = m_slots[handle.index];

        for (const NativeVariant& variant : slot.variants)
        {
            if (variant.target.index == target.index &&
                variant.target.generation == target.generation)
            {
                return variant.pipeline.GetHandle();
            }
        }

        const std::optional<RenderTargetDesc> targetDesc =
            m_renderTargets->GetRenderTargetDesc(target);

        if (!targetDesc.has_value())
        {
            error = "Failed to retrieve graphics pipeline render target description.";
            return VK_NULL_HANDLE;
        }

        if ((slot.desc.depthState.testEnable ||
             slot.desc.depthState.writeEnable) &&
            !targetDesc->depthAttachment.IsValid())
        {
            error = "Depth-enabled pipeline requires a depth attachment.";
            return VK_NULL_HANDLE;
        }

        const VulkanRenderPass* renderPass =
            m_renderTargets->GetNativeRenderPass(target);

        if (renderPass == nullptr || !renderPass->IsInitialized())
        {
            error = "Render target does not expose an initialized Vulkan render pass.";
            return VK_NULL_HANDLE;
        }

        try
        {
            VulkanShaderModule vertexShader;
            VulkanShaderModule fragmentShader;

            if (!vertexShader.Initialize(
                *m_context,
                slot.vertexBytecode,
                error
            ))
            {
                return VK_NULL_HANDLE;
            }

            if (!fragmentShader.Initialize(
                *m_context,
                slot.fragmentBytecode,
                error
            ))
            {
                return VK_NULL_HANDLE;
            }

            NativeVariant variant;
            variant.target = target;

            VulkanPipelineLayoutDesc layoutDesc{};
            layoutDesc.setLayouts.reserve(slot.desc.descriptorSetLayouts.size());

            for (DescriptorSetLayoutHandle layoutHandle : slot.desc.descriptorSetLayouts)
            {
                const VulkanDescriptorSetLayout* nativeLayout =
                    m_descriptors->GetNativeLayout(layoutHandle);

                if (nativeLayout == nullptr)
                {
                    error = "Graphics pipeline descriptor-set layout became invalid.";
                    return VK_NULL_HANDLE;
                }

                layoutDesc.setLayouts.push_back(nativeLayout);
            }

            if (!variant.layout.Initialize(
                *m_context,
                layoutDesc,
                error
            ))
            {
                return VK_NULL_HANDLE;
            }

            VulkanGraphicsPipelineDesc nativeDesc{};
            nativeDesc.vertexShader = &vertexShader;
            nativeDesc.fragmentShader = &fragmentShader;
            nativeDesc.layout = &variant.layout;
            nativeDesc.renderPass = renderPass;
            nativeDesc.vertexEntryPoint = slot.vertexShaderDesc.entryPoint;
            nativeDesc.fragmentEntryPoint = slot.fragmentShaderDesc.entryPoint;
            nativeDesc.topology = slot.desc.topology;
            nativeDesc.vertexInput = slot.desc.vertexInput;
            nativeDesc.rasterization = slot.desc.rasterization;
            nativeDesc.depthState = slot.desc.depthState;
            nativeDesc.colorBlend = slot.desc.colorBlend;

            if (!variant.pipeline.Initialize(
                *m_context,
                nativeDesc,
                error
            ))
            {
                return VK_NULL_HANDLE;
            }

            slot.variants.emplace_back(std::move(variant));
            return slot.variants.back().pipeline.GetHandle();
        }
        catch (const std::exception& exception)
        {
            error = std::string("Vulkan native pipeline variant creation failed: ") +
                exception.what();
            return VK_NULL_HANDLE;
        }
    }

    VkPipelineLayout VulkanGraphicsPipelineRegistry::GetNativePipelineLayout(
        GraphicsPipelineHandle handle,
        RenderTargetHandle target,
        std::string& error
    )
    {
        error.clear();

        if (GetNativePipeline(handle, target, error) == VK_NULL_HANDLE)
        {
            return VK_NULL_HANDLE;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale graphics pipeline handle.";
            return VK_NULL_HANDLE;
        }

        const PipelineSlot& slot = m_slots[handle.index];

        for (const NativeVariant& variant : slot.variants)
        {
            if (variant.target.index == target.index &&
                variant.target.generation == target.generation)
            {
                return variant.layout.GetHandle();
            }
        }

        error = "Native graphics pipeline layout was not created.";
        return VK_NULL_HANDLE;
    }

    void VulkanGraphicsPipelineRegistry::ReleaseRenderTarget(
        RenderTargetHandle target
    ) noexcept
    {
        if (!IsInitialized() || !target.IsValid())
        {
            return;
        }

        for (PipelineSlot& slot : m_slots)
        {
            for (auto iterator = slot.variants.begin();
                 iterator != slot.variants.end();)
            {
                if (iterator->target.index == target.index &&
                    iterator->target.generation == target.generation)
                {
                    iterator->pipeline.Shutdown();
                    iterator->layout.Shutdown();
                    iterator = slot.variants.erase(iterator);
                }
                else
                {
                    ++iterator;
                }
            }
        }
    }

    std::size_t VulkanGraphicsPipelineRegistry::GetActivePipelineCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(
                m_slots.begin(),
                m_slots.end(),
                [](const PipelineSlot& slot)
                {
                    return slot.active;
                }
            )
        );
    }
}
