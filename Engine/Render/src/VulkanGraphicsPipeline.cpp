#include <Katz/Render/VulkanGraphicsPipeline.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace Katz::Render
{
    namespace
    {
        bool MapTopology(
            PrimitiveTopology topology,
            VkPrimitiveTopology& output
        )
        {
            switch (topology)
            {
            case PrimitiveTopology::PointList:
                output = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
                return true;

            case PrimitiveTopology::LineList:
                output = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
                return true;

            case PrimitiveTopology::LineStrip:
                output = VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
                return true;

            case PrimitiveTopology::TriangleList:
                output = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
                return true;

            case PrimitiveTopology::TriangleStrip:
                output = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
                return true;
            }

            return false;
        }

        bool MapVertexFormat(
            VertexAttributeFormat format,
            VkFormat& output,
            std::uint32_t& byteSize
        )
        {
            switch (format)
            {
            case VertexAttributeFormat::Float32:
                output = VK_FORMAT_R32_SFLOAT;
                byteSize = 4U;
                return true;

            case VertexAttributeFormat::Float32x2:
                output = VK_FORMAT_R32G32_SFLOAT;
                byteSize = 8U;
                return true;

            case VertexAttributeFormat::Float32x3:
                output = VK_FORMAT_R32G32B32_SFLOAT;
                byteSize = 12U;
                return true;

            case VertexAttributeFormat::Float32x4:
                output = VK_FORMAT_R32G32B32A32_SFLOAT;
                byteSize = 16U;
                return true;

            case VertexAttributeFormat::UNorm8x4:
                output = VK_FORMAT_R8G8B8A8_UNORM;
                byteSize = 4U;
                return true;
            }

            return false;
        }

        bool MapPolygonMode(
            PolygonMode mode,
            VkPolygonMode& output
        )
        {
            switch (mode)
            {
            case PolygonMode::Fill:
                output = VK_POLYGON_MODE_FILL;
                return true;

            case PolygonMode::Line:
                output = VK_POLYGON_MODE_LINE;
                return true;

            case PolygonMode::Point:
                output = VK_POLYGON_MODE_POINT;
                return true;
            }

            return false;
        }

        bool MapCullMode(
            CullMode mode,
            VkCullModeFlags& output
        )
        {
            switch (mode)
            {
            case CullMode::None:
                output = VK_CULL_MODE_NONE;
                return true;

            case CullMode::Front:
                output = VK_CULL_MODE_FRONT_BIT;
                return true;

            case CullMode::Back:
                output = VK_CULL_MODE_BACK_BIT;
                return true;

            case CullMode::FrontAndBack:
                output = VK_CULL_MODE_FRONT_AND_BACK;
                return true;
            }

            return false;
        }

        bool MapFrontFace(
            FrontFace face,
            VkFrontFace& output
        )
        {
            switch (face)
            {
            case FrontFace::CounterClockwise:
                output = VK_FRONT_FACE_COUNTER_CLOCKWISE;
                return true;

            case FrontFace::Clockwise:
                output = VK_FRONT_FACE_CLOCKWISE;
                return true;
            }

            return false;
        }

        bool MapCompareOperation(
            CompareOperation operation,
            VkCompareOp& output
        )
        {
            switch (operation)
            {
            case CompareOperation::Never:
                output = VK_COMPARE_OP_NEVER;
                return true;

            case CompareOperation::Less:
                output = VK_COMPARE_OP_LESS;
                return true;

            case CompareOperation::Equal:
                output = VK_COMPARE_OP_EQUAL;
                return true;

            case CompareOperation::LessOrEqual:
                output = VK_COMPARE_OP_LESS_OR_EQUAL;
                return true;

            case CompareOperation::Greater:
                output = VK_COMPARE_OP_GREATER;
                return true;

            case CompareOperation::NotEqual:
                output = VK_COMPARE_OP_NOT_EQUAL;
                return true;

            case CompareOperation::GreaterOrEqual:
                output = VK_COMPARE_OP_GREATER_OR_EQUAL;
                return true;

            case CompareOperation::Always:
                output = VK_COMPARE_OP_ALWAYS;
                return true;
            }

            return false;
        }

        bool MapBlendFactor(
            BlendFactor factor,
            VkBlendFactor& output
        )
        {
            switch (factor)
            {
            case BlendFactor::Zero:
                output = VK_BLEND_FACTOR_ZERO;
                return true;

            case BlendFactor::One:
                output = VK_BLEND_FACTOR_ONE;
                return true;

            case BlendFactor::SourceColor:
                output = VK_BLEND_FACTOR_SRC_COLOR;
                return true;

            case BlendFactor::OneMinusSourceColor:
                output = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
                return true;

            case BlendFactor::DestinationColor:
                output = VK_BLEND_FACTOR_DST_COLOR;
                return true;

            case BlendFactor::OneMinusDestinationColor:
                output = VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
                return true;

            case BlendFactor::SourceAlpha:
                output = VK_BLEND_FACTOR_SRC_ALPHA;
                return true;

            case BlendFactor::OneMinusSourceAlpha:
                output = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                return true;

            case BlendFactor::DestinationAlpha:
                output = VK_BLEND_FACTOR_DST_ALPHA;
                return true;

            case BlendFactor::OneMinusDestinationAlpha:
                output = VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
                return true;

            case BlendFactor::SourceAlphaSaturate:
                output = VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
                return true;
            }

            return false;
        }

        bool MapBlendOperation(
            BlendOperation operation,
            VkBlendOp& output
        )
        {
            switch (operation)
            {
            case BlendOperation::Add:
                output = VK_BLEND_OP_ADD;
                return true;

            case BlendOperation::Subtract:
                output = VK_BLEND_OP_SUBTRACT;
                return true;

            case BlendOperation::ReverseSubtract:
                output = VK_BLEND_OP_REVERSE_SUBTRACT;
                return true;

            case BlendOperation::Min:
                output = VK_BLEND_OP_MIN;
                return true;

            case BlendOperation::Max:
                output = VK_BLEND_OP_MAX;
                return true;
            }

            return false;
        }

        bool BuildVertexInput(
            const VulkanContext& context,
            const VertexInputLayout& layout,
            VkVertexInputBindingDescription& binding,
            std::vector<VkVertexInputAttributeDescription>& attributes,
            std::string& error
        )
        {
            const VkPhysicalDeviceLimits& limits =
                context.GetPhysicalDeviceProperties().limits;

            if (layout.attributes.empty())
            {
                if (layout.strideBytes != 0U)
                {
                    error = "An empty vertex input layout must have a zero stride.";
                    return false;
                }

                return true;
            }

            if (layout.strideBytes == 0U)
            {
                error = "A vertex input layout with attributes requires a nonzero stride.";
                return false;
            }

            if (layout.strideBytes > limits.maxVertexInputBindingStride)
            {
                error = "Vertex input stride exceeds maxVertexInputBindingStride.";
                return false;
            }

            if (layout.attributes.size() > limits.maxVertexInputAttributes)
            {
                error = "Vertex attribute count exceeds maxVertexInputAttributes.";
                return false;
            }

            binding.binding = 0U;
            binding.stride = layout.strideBytes;
            binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

            attributes.reserve(layout.attributes.size());

            for (std::size_t index = 0U;
                 index < layout.attributes.size();
                 ++index)
            {
                const VertexAttributeDesc& attribute =
                    layout.attributes[index];

                if (attribute.location >= limits.maxVertexInputAttributes)
                {
                    error = "Vertex attribute location exceeds the device limit.";
                    return false;
                }

                for (std::size_t previous = 0U;
                     previous < index;
                     ++previous)
                {
                    if (layout.attributes[previous].location ==
                        attribute.location)
                    {
                        error = "Vertex attribute locations must be unique.";
                        return false;
                    }
                }

                VkFormat format = VK_FORMAT_UNDEFINED;
                std::uint32_t byteSize = 0U;

                if (!MapVertexFormat(attribute.format, format, byteSize))
                {
                    error = "Vertex input contains an unsupported attribute format.";
                    return false;
                }

                if (attribute.offsetBytes > layout.strideBytes ||
                    byteSize > layout.strideBytes - attribute.offsetBytes)
                {
                    error = "Vertex attribute extends beyond the vertex stride.";
                    return false;
                }

                VkFormatProperties formatProperties{};
                vkGetPhysicalDeviceFormatProperties(
                    context.GetPhysicalDevice(),
                    format,
                    &formatProperties
                );

                if ((formatProperties.bufferFeatures &
                     VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) == 0U)
                {
                    error = "The physical device does not support a requested vertex attribute format.";
                    return false;
                }

                VkVertexInputAttributeDescription nativeAttribute{};
                nativeAttribute.location = attribute.location;
                nativeAttribute.binding = 0U;
                nativeAttribute.format = format;
                nativeAttribute.offset = attribute.offsetBytes;

                attributes.push_back(nativeAttribute);
            }

            return true;
        }

        bool BuildColorBlendAttachment(
            const ColorBlendState& state,
            VkPipelineColorBlendAttachmentState& output,
            std::string& error
        )
        {
            constexpr std::uint8_t validMask = 0x0FU;
            const auto writeMask = static_cast<std::uint8_t>(state.writeMask);

            if ((writeMask & static_cast<std::uint8_t>(~validMask)) != 0U)
            {
                error = "Color write mask contains unsupported bits.";
                return false;
            }

            if (!MapBlendFactor(state.sourceColorFactor, output.srcColorBlendFactor) ||
                !MapBlendFactor(state.destinationColorFactor, output.dstColorBlendFactor) ||
                !MapBlendOperation(state.colorOperation, output.colorBlendOp) ||
                !MapBlendFactor(state.sourceAlphaFactor, output.srcAlphaBlendFactor) ||
                !MapBlendFactor(state.destinationAlphaFactor, output.dstAlphaBlendFactor) ||
                !MapBlendOperation(state.alphaOperation, output.alphaBlendOp))
            {
                error = "Color blend state contains an unsupported factor or operation.";
                return false;
            }

            if (state.sourceAlphaFactor == BlendFactor::SourceAlphaSaturate ||
                state.destinationAlphaFactor == BlendFactor::SourceAlphaSaturate)
            {
                error = "SourceAlphaSaturate is only valid for a source color blend factor.";
                return false;
            }

            output.blendEnable = state.enabled ? VK_TRUE : VK_FALSE;
            output.colorWriteMask =
                static_cast<VkColorComponentFlags>(writeMask);

            return true;
        }
    }

    VulkanGraphicsPipeline::~VulkanGraphicsPipeline()
    {
        Shutdown();
    }

    VulkanGraphicsPipeline::VulkanGraphicsPipeline(
        VulkanGraphicsPipeline&& other
    ) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanGraphicsPipeline& VulkanGraphicsPipeline::operator=(
        VulkanGraphicsPipeline&& other
    ) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    bool VulkanGraphicsPipeline::Initialize(
        VulkanContext& context,
        const VulkanGraphicsPipelineDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan graphics pipeline is already initialized.";
            return false;
        }

        if (!context.IsInitialized())
        {
            error = "Cannot create a graphics pipeline from an uninitialized Vulkan context.";
            return false;
        }

        if (desc.vertexShader == nullptr ||
            desc.fragmentShader == nullptr ||
            desc.layout == nullptr ||
            desc.renderPass == nullptr)
        {
            error = "Graphics pipeline requires vertex and fragment shaders, a pipeline layout, and a render pass.";
            return false;
        }

        if (!desc.vertexShader->IsCompatibleWith(context) ||
            !desc.fragmentShader->IsCompatibleWith(context) ||
            !desc.layout->IsCompatibleWith(context) ||
            !desc.renderPass->IsInitialized() ||
            !desc.renderPass->IsCompatibleWith(context))
        {
            error = "All graphics pipeline dependencies must belong to the supplied initialized Vulkan context.";
            return false;
        }

        if (desc.vertexEntryPoint.empty() || desc.fragmentEntryPoint.empty())
        {
            error = "Graphics shader entry point names must not be empty.";
            return false;
        }

        if ((desc.depthState.testEnable || desc.depthState.writeEnable) &&
            !desc.renderPass->HasDepthAttachment())
        {
            error = "Depth testing or writing requires a depth attachment in the render pass.";
            return false;
        }

        VkPrimitiveTopology topology{};
        if (!MapTopology(desc.topology, topology))
        {
            error = "Graphics pipeline contains an unsupported primitive topology.";
            return false;
        }

        VkPolygonMode polygonMode{};
        if (!MapPolygonMode(desc.rasterization.polygonMode, polygonMode))
        {
            error = "Graphics pipeline contains an unsupported polygon mode.";
            return false;
        }

        if (polygonMode != VK_POLYGON_MODE_FILL &&
            !context.IsFillModeNonSolidEnabled())
        {
            error = "Wireframe and point polygon modes require the fillModeNonSolid device feature.";
            return false;
        }

        VkCullModeFlags cullMode = VK_CULL_MODE_NONE;
        if (!MapCullMode(desc.rasterization.cullMode, cullMode))
        {
            error = "Graphics pipeline contains an unsupported cull mode.";
            return false;
        }

        VkFrontFace frontFace{};
        if (!MapFrontFace(desc.rasterization.frontFace, frontFace))
        {
            error = "Graphics pipeline contains an unsupported front-face mode.";
            return false;
        }

        VkCompareOp depthCompare{};
        if (!MapCompareOperation(
            desc.depthState.compareOperation,
            depthCompare
        ))
        {
            error = "Graphics pipeline contains an unsupported depth comparison operation.";
            return false;
        }

        VkVertexInputBindingDescription vertexBinding{};
        std::vector<VkVertexInputAttributeDescription> vertexAttributes;

        if (!BuildVertexInput(
            context,
            desc.vertexInput,
            vertexBinding,
            vertexAttributes,
            error
        ))
        {
            return false;
        }

        VkPipelineColorBlendAttachmentState colorBlendAttachment{};
        if (!BuildColorBlendAttachment(
            desc.colorBlend,
            colorBlendAttachment,
            error
        ))
        {
            return false;
        }

        const std::array<VkPipelineShaderStageCreateInfo, 2U> shaderStages{{
            {
                VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr,
                0U,
                VK_SHADER_STAGE_VERTEX_BIT,
                desc.vertexShader->GetHandle(),
                desc.vertexEntryPoint.c_str(),
                nullptr
            },
            {
                VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr,
                0U,
                VK_SHADER_STAGE_FRAGMENT_BIT,
                desc.fragmentShader->GetHandle(),
                desc.fragmentEntryPoint.c_str(),
                nullptr
            }
        }};

        VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
        vertexInputInfo.sType =
            VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

        vertexInputInfo.vertexBindingDescriptionCount =
            desc.vertexInput.attributes.empty() ? 0U : 1U;
        vertexInputInfo.pVertexBindingDescriptions =
            desc.vertexInput.attributes.empty() ? nullptr : &vertexBinding;

        vertexInputInfo.vertexAttributeDescriptionCount =
            static_cast<std::uint32_t>(vertexAttributes.size());
        vertexInputInfo.pVertexAttributeDescriptions =
            vertexAttributes.empty() ? nullptr : vertexAttributes.data();

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType =
            VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = topology;
        inputAssembly.primitiveRestartEnable = VK_FALSE;

        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType =
            VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1U;
        viewportState.scissorCount = 1U;

        VkPipelineRasterizationStateCreateInfo rasterization{};
        rasterization.sType =
            VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterization.depthClampEnable = VK_FALSE;
        rasterization.rasterizerDiscardEnable = VK_FALSE;
        rasterization.polygonMode = polygonMode;
        rasterization.cullMode = cullMode;
        rasterization.frontFace = frontFace;
        rasterization.depthBiasEnable = VK_FALSE;
        rasterization.lineWidth = 1.0F;

        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType =
            VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        multisampling.sampleShadingEnable = VK_FALSE;

        VkPipelineDepthStencilStateCreateInfo depthStencil{};
        depthStencil.sType =
            VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthTestEnable =
            desc.depthState.testEnable ? VK_TRUE : VK_FALSE;
        depthStencil.depthWriteEnable =
            desc.depthState.writeEnable ? VK_TRUE : VK_FALSE;
        depthStencil.depthCompareOp = depthCompare;
        depthStencil.depthBoundsTestEnable = VK_FALSE;
        depthStencil.stencilTestEnable = VK_FALSE;

        VkPipelineColorBlendStateCreateInfo colorBlend{};
        colorBlend.sType =
            VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlend.logicOpEnable = VK_FALSE;
        colorBlend.attachmentCount = 1U;
        colorBlend.pAttachments = &colorBlendAttachment;

        constexpr std::array<VkDynamicState, 2U> dynamicStates{
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR
        };

        VkPipelineDynamicStateCreateInfo dynamicState{};
        dynamicState.sType =
            VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamicState.dynamicStateCount =
            static_cast<std::uint32_t>(dynamicStates.size());
        dynamicState.pDynamicStates = dynamicStates.data();

        VkGraphicsPipelineCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        createInfo.stageCount =
            static_cast<std::uint32_t>(shaderStages.size());
        createInfo.pStages = shaderStages.data();
        createInfo.pVertexInputState = &vertexInputInfo;
        createInfo.pInputAssemblyState = &inputAssembly;
        createInfo.pViewportState = &viewportState;
        createInfo.pRasterizationState = &rasterization;
        createInfo.pMultisampleState = &multisampling;
        createInfo.pDepthStencilState = &depthStencil;
        createInfo.pColorBlendState = &colorBlend;
        createInfo.pDynamicState = &dynamicState;
        createInfo.layout = desc.layout->GetHandle();
        createInfo.renderPass = desc.renderPass->GetHandle();
        createInfo.subpass = 0U;
        createInfo.basePipelineHandle = VK_NULL_HANDLE;
        createInfo.basePipelineIndex = -1;

        VkPipeline pipeline = VK_NULL_HANDLE;

        const VkResult result = vkCreateGraphicsPipelines(
            context.GetDevice(),
            VK_NULL_HANDLE,
            1U,
            &createInfo,
            nullptr,
            &pipeline
        );

        if (result != VK_SUCCESS)
        {
            if (pipeline != VK_NULL_HANDLE)
            {
                vkDestroyPipeline(context.GetDevice(), pipeline, nullptr);
            }

            error = "vkCreateGraphicsPipelines failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
            return false;
        }

        m_context = &context;
        m_pipeline = pipeline;

        return true;
    }

    void VulkanGraphicsPipeline::Shutdown() noexcept
    {
        if (m_context != nullptr &&
            m_pipeline != VK_NULL_HANDLE &&
            m_context->GetDevice() != VK_NULL_HANDLE)
        {
            vkDestroyPipeline(
                m_context->GetDevice(),
                m_pipeline,
                nullptr
            );
        }

        m_context = nullptr;
        m_pipeline = VK_NULL_HANDLE;
    }

    bool VulkanGraphicsPipeline::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_pipeline != VK_NULL_HANDLE;
    }

    bool VulkanGraphicsPipeline::IsCompatibleWith(
        const VulkanContext& context
    ) const noexcept
    {
        return IsInitialized() && m_context == &context;
    }

    VkPipeline VulkanGraphicsPipeline::GetHandle() const noexcept
    {
        return m_pipeline;
    }

    void VulkanGraphicsPipeline::MoveFrom(
        VulkanGraphicsPipeline&& other
    ) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_pipeline = std::exchange(other.m_pipeline, VK_NULL_HANDLE);
    }
}
