#include <Katz/Render/NullRenderDevice.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <stdexcept>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        std::uint64_t GetIndexTypeSize(IndexType type) noexcept
        {
            switch (type)
            {
                case IndexType::UInt16:
                    return 2U;

                case IndexType::UInt32:
                    return 4U;
            }

            return 0U;
        }

        bool IsValidPrimitiveTopology(
            PrimitiveTopology topology
        ) noexcept
        {
            switch (topology)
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

        bool IsValidPolygonMode(PolygonMode mode) noexcept
        {
            switch (mode)
            {
                case PolygonMode::Fill:
                case PolygonMode::Line:
                case PolygonMode::Point:
                    return true;
            }

            return false;
        }

        bool IsValidCullMode(CullMode mode) noexcept
        {
            switch (mode)
            {
                case CullMode::None:
                case CullMode::Front:
                case CullMode::Back:
                case CullMode::FrontAndBack:
                    return true;
            }

            return false;
        }

        bool IsValidFrontFace(FrontFace frontFace) noexcept
        {
            switch (frontFace)
            {
                case FrontFace::CounterClockwise:
                case FrontFace::Clockwise:
                    return true;
            }

            return false;
        }

        bool IsValidCompareOperation(
            CompareOperation operation
        ) noexcept
        {
            switch (operation)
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

        bool IsValidBlendFactor(BlendFactor factor) noexcept
        {
            switch (factor)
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

        bool IsValidBlendOperation(
            BlendOperation operation
        ) noexcept
        {
            switch (operation)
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

        bool IsValidColorWriteMask(ColorWriteMask mask) noexcept
        {
            constexpr std::uint8_t validBits = 0x0FU;

            const auto value = static_cast<std::uint8_t>(mask);
            return (value & static_cast<std::uint8_t>(~validBits)) == 0U;
        }

        bool IsValidDescriptorResourceType(
            DescriptorResourceType type
        ) noexcept
        {
            switch (type)
            {
                case DescriptorResourceType::UniformBuffer:
                case DescriptorResourceType::SampledTexture:
                case DescriptorResourceType::Sampler:
                    return true;
            }

            return false;
        }

        bool IsValidShaderStageFlags(ShaderStageFlags flags) noexcept
        {
            const std::uint8_t value =
                static_cast<std::uint8_t>(flags);

            constexpr std::uint8_t validBits =
                static_cast<std::uint8_t>(ShaderStageFlags::All);

            return value != 0U &&
                   (value & static_cast<std::uint8_t>(~validBits)) == 0U;
        }

        bool IsValidShaderStage(ShaderStage stage) noexcept
        {
            switch (stage)
            {
                case ShaderStage::Vertex:
                case ShaderStage::Fragment:
                case ShaderStage::Compute:
                    return true;
            }

            return false;
        }

        bool IsValidShaderBinaryFormat(
            ShaderBinaryFormat format
        ) noexcept
        {
            switch (format)
            {
                case ShaderBinaryFormat::SPIRV:
                case ShaderBinaryFormat::DXIL:
                    return true;
            }

            return false;
        }

        bool IsValidSamplerFilter(SamplerFilter filter) noexcept
        {
            switch (filter)
            {
                case SamplerFilter::Nearest:
                case SamplerFilter::Linear:
                    return true;
            }

            return false;
        }

        bool IsValidSamplerAddressMode(
            SamplerAddressMode mode
        ) noexcept
        {
            switch (mode)
            {
                case SamplerAddressMode::Repeat:
                case SamplerAddressMode::MirroredRepeat:
                case SamplerAddressMode::ClampToEdge:
                case SamplerAddressMode::ClampToBorder:
                    return true;
            }

            return false;
        }

        std::uint32_t GetVertexAttributeFormatSize(
            VertexAttributeFormat format
        ) noexcept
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

        bool IsVertexFetchRangeValid(
            const VertexInputLayout& layout,
            std::uint64_t bufferSizeBytes,
            std::uint64_t bufferOffsetBytes,
            std::uint64_t firstVertex,
            std::uint64_t vertexCount
        ) noexcept
        {
            if (layout.attributes.empty())
            {
                return true;
            }

            if (layout.strideBytes == 0U ||
                vertexCount == 0U ||
                bufferOffsetBytes > bufferSizeBytes)
            {
                return false;
            }

            std::uint64_t maximumAttributeEnd = 0U;

            for (const VertexAttributeDesc& attribute : layout.attributes)
            {
                const std::uint32_t attributeSize =
                    GetVertexAttributeFormatSize(attribute.format);

                if (attributeSize == 0U ||
                    attribute.offsetBytes > layout.strideBytes ||
                    attributeSize >
                        layout.strideBytes - attribute.offsetBytes)
                {
                    return false;
                }

                const std::uint64_t attributeEnd =
                    static_cast<std::uint64_t>(attribute.offsetBytes) +
                    attributeSize;

                maximumAttributeEnd =
                    std::max(maximumAttributeEnd, attributeEnd);
            }

            const std::uint64_t availableBytes =
                bufferSizeBytes - bufferOffsetBytes;

            if (maximumAttributeEnd > availableBytes)
            {
                return false;
            }

            const std::uint64_t lastVertexOffset =
                vertexCount - 1U;

            if (firstVertex >
                std::numeric_limits<std::uint64_t>::max() -
                    lastVertexOffset)
            {
                return false;
            }

            const std::uint64_t lastVertex =
                firstVertex + lastVertexOffset;

            const std::uint64_t remainingBytes =
                availableBytes - maximumAttributeEnd;

            return lastVertex <=
                remainingBytes / layout.strideBytes;
        }

        bool IsValidVertexInputLayout(
            const VertexInputLayout& layout
        ) noexcept
        {
            if (layout.attributes.empty())
            {
                return layout.strideBytes == 0U;
            }

            if (layout.strideBytes == 0U)
            {
                return false;
            }

            for (std::size_t i = 0; i < layout.attributes.size(); ++i)
            {
                const VertexAttributeDesc& attribute =
                    layout.attributes[i];

                const std::uint32_t attributeSize =
                    GetVertexAttributeFormatSize(attribute.format);

                if (attributeSize == 0U ||
                    attribute.offsetBytes > layout.strideBytes ||
                    attributeSize >
                        layout.strideBytes - attribute.offsetBytes)
                {
                    return false;
                }

                const std::uint32_t requiredAlignment =
                    attribute.format == VertexAttributeFormat::UNorm8x4
                        ? 1U
                        : 4U;

                if (attribute.offsetBytes % requiredAlignment != 0U)
                {
                    return false;
                }

                for (std::size_t j = 0; j < i; ++j)
                {
                    if (layout.attributes[j].location == attribute.location)
                    {
                        return false;
                    }
                }
            }

            return true;
        }

        std::uint32_t GetBytesPerPixel(TextureFormat format) noexcept
        {
            switch (format)
            {
                case TextureFormat::R8_UNorm:
                    return 1U;

                case TextureFormat::RG8_UNorm:
                    return 2U;

                case TextureFormat::RGBA8_UNorm:
                case TextureFormat::BGRA8_UNorm:
                case TextureFormat::RGBA8_SRGB:
                case TextureFormat::BGRA8_SRGB:
                case TextureFormat::Depth32_Float:
                    return 4U;
            }

            return 0U;
        }
    }
    NullRenderDevice::~NullRenderDevice()
    {
        Shutdown();
    }

    std::uint32_t NullRenderDevice::NextGeneration(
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

    bool NullRenderDevice::Initialize(
        const RenderDeviceDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (m_initialized)
        {
            error = "Render device is already initialized.";
            return false;
        }

        if (desc.applicationName.empty())
        {
            error = "Render device application name cannot be empty.";
            return false;
        }

        m_desc = desc;
        m_frameIndex = 0U;
        m_frameActive = false;

        m_recordingCommands.clear();
        m_lastSubmittedCommands.clear();
        m_recordingStats = {};
        m_lastFrameStats = {};
        ResetCommandState();

        m_initialized = true;

        return true;
    }

    void NullRenderDevice::Shutdown()
    {
        if (!m_initialized)
        {
            return;
        }

        m_frameActive = false;

        for (std::size_t index = 0;
             index < m_descriptorSets.size();
             ++index)
        {
            if (m_descriptorSets[index].active)
            {
                ReleaseDescriptorSetSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_buffers.size();
             ++index)
        {
            if (m_buffers[index].active)
            {
                ReleaseBufferSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_renderTargets.size();
             ++index)
        {
            if (m_renderTargets[index].active)
            {
                ReleaseRenderTargetSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_textures.size();
             ++index)
        {
            if (m_textures[index].active)
            {
                ReleaseTextureSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_samplers.size();
             ++index)
        {
            if (m_samplers[index].active)
            {
                ReleaseSamplerSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_graphicsPipelines.size();
             ++index)
        {
            if (m_graphicsPipelines[index].active)
            {
                ReleaseGraphicsPipelineSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_descriptorSetLayouts.size();
             ++index)
        {
            if (m_descriptorSetLayouts[index].active)
            {
                ReleaseDescriptorSetLayoutSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        for (std::size_t index = 0;
             index < m_shaders.size();
             ++index)
        {
            if (m_shaders[index].active)
            {
                ReleaseShaderSlot(
                    static_cast<std::uint32_t>(index)
                );
            }
        }

        m_recordingCommands.clear();
        m_lastSubmittedCommands.clear();

        m_recordingStats = {};
        m_lastFrameStats = {};

        ResetCommandState();

        m_initialized = false;
        m_frameIndex = 0U;
    }

    bool NullRenderDevice::IsInitialized() const noexcept
    {
        return m_initialized;
    }

    RenderBackend NullRenderDevice::GetBackend() const noexcept
    {
        return RenderBackend::Null;
    }

    bool NullRenderDevice::BeginFrame(std::string& error)
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Cannot begin a frame before initialization.";
            return false;
        }

        if (m_frameActive)
        {
            error = "A render frame is already active.";
            return false;
        }

        m_recordingCommands.clear();
        m_recordingStats = {};
        ResetCommandState();

        m_frameActive = true;
        ++m_frameIndex;

        return true;
    }

    bool NullRenderDevice::IsFrameSuspended() const noexcept
    {
        return false;
    }

    bool NullRenderDevice::EndFrame(std::string& error)
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Cannot end a frame before initialization.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "No render frame is currently active.";
            return false;
        }

        m_lastSubmittedCommands = std::move(m_recordingCommands);
        m_lastFrameStats = m_recordingStats;

        m_recordingCommands.clear();
        m_frameActive = false;
        ResetCommandState();

        return true;
    }

    bool NullRenderDevice::AbortFrame(std::string& error)
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Cannot abort a frame before initialization.";
            return false;
        }

        // Idempotent: there is nothing to discard if no frame is active.
        if (!m_frameActive)
        {
            return true;
        }

        m_recordingCommands.clear();
        m_recordingStats = {};
        m_frameActive = false;
        ResetCommandState();

        return true;
    }

    std::uint64_t NullRenderDevice::FrameIndex() const noexcept
    {
        return m_frameIndex;
    }


    RenderFrameStats NullRenderDevice::GetLastFrameStats() const noexcept
    {
        return m_lastFrameStats;
    }

    void NullRenderDevice::ResetCommandState() noexcept
    {
        m_boundGraphicsPipeline = {};
        m_boundRenderTarget = {};
        m_boundDescriptorSets.clear();

        m_viewport = {};
        m_scissor = {};
        m_hasViewport = false;
        m_hasScissor = false;

        m_boundVertexBuffer = {};
        m_boundVertexBufferOffset = 0U;

        m_boundIndexBuffer = {};
        m_boundIndexBufferOffset = 0U;
        m_boundIndexType = IndexType::UInt16;
    }

    bool NullRenderDevice::RecordCommand(
        const RecordedCommand& command,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Commands can only be recorded inside an active frame.";
            return false;
        }

        if (m_recordingStats.commandCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Render command counter exhausted.";
            return false;
        }

        try
        {
            m_recordingCommands.push_back(command);
            ++m_recordingStats.commandCount;
            return true;
        }
        catch (const std::exception& exception)
        {
            error = std::string("Command recording failed: ") +
                exception.what();
            return false;
        }
    }

    bool NullRenderDevice::BindGraphicsPipeline(
        GraphicsPipelineHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Pipeline binding requires an active render frame.";
            return false;
        }

        if (!IsGraphicsPipelineHandleValid(handle))
        {
            error = "Invalid or stale graphics pipeline handle.";
            return false;
        }

        std::vector<DescriptorSetHandle> newBoundSets;

        try
        {
            newBoundSets.resize(
                m_graphicsPipelines[handle.index].desc.descriptorSetLayouts.size()
            );
        }
        catch (const std::exception& exception)
        {
            error = std::string("Descriptor binding state allocation failed: ") +
                exception.what();
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::BindGraphicsPipeline;
        command.pipeline = handle;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        m_boundGraphicsPipeline = handle;
        m_boundDescriptorSets = std::move(newBoundSets);
        return true;
    }

    bool NullRenderDevice::BindVertexBuffer(
        BufferHandle handle,
        std::uint64_t offset,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Vertex buffer binding requires an active render frame.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale vertex buffer handle.";
            return false;
        }

        const BufferSlot& slot = m_buffers[handle.index];

        if (slot.desc.usage != BufferUsage::Vertex)
        {
            error = "Bound buffer does not have vertex usage.";
            return false;
        }

        if (offset >= slot.desc.sizeBytes)
        {
            error = "Vertex buffer offset must be inside the buffer.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::BindVertexBuffer;
        command.buffer = handle;
        command.offset = offset;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        m_boundVertexBuffer = handle;
        m_boundVertexBufferOffset = offset;

        return true;
    }

    bool NullRenderDevice::BindIndexBuffer(
        BufferHandle handle,
        std::uint64_t offset,
        IndexType indexType,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Index buffer binding requires an active render frame.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale index buffer handle.";
            return false;
        }

        const std::uint64_t indexSize = GetIndexTypeSize(indexType);

        if (indexSize == 0U)
        {
            error = "Unsupported index type.";
            return false;
        }

        const BufferSlot& slot = m_buffers[handle.index];

        if (slot.desc.usage != BufferUsage::Index)
        {
            error = "Bound buffer does not have index usage.";
            return false;
        }

        if (offset >= slot.desc.sizeBytes)
        {
            error = "Index buffer offset must be inside the buffer.";
            return false;
        }

        if (offset % indexSize != 0U)
        {
            error = "Index buffer offset is not aligned to the index type.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::BindIndexBuffer;
        command.buffer = handle;
        command.offset = offset;
        command.indexType = indexType;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        m_boundIndexBuffer = handle;
        m_boundIndexBufferOffset = offset;
        m_boundIndexType = indexType;

        return true;
    }

    bool NullRenderDevice::Draw(
        std::uint32_t vertexCount,
        std::uint32_t instanceCount,
        std::uint32_t firstVertex,
        std::uint32_t firstInstance,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Draw requires an active render frame.";
            return false;
        }

        if (vertexCount == 0U || instanceCount == 0U)
        {
            error = "Draw vertex and instance counts must be greater than zero.";
            return false;
        }

        if (!IsGraphicsPipelineHandleValid(m_boundGraphicsPipeline))
        {
            error = "Draw requires a valid bound graphics pipeline.";
            return false;
        }

        if (!IsRenderTargetHandleValid(m_boundRenderTarget) ||
            !m_hasViewport || !m_hasScissor)
        {
            error = "Draw requires a bound render target, viewport and scissor.";
            return false;
        }

        const GraphicsPipelineDesc& activePipelineDesc =
            m_graphicsPipelines[m_boundGraphicsPipeline.index].desc;

        if (!AreDescriptorSetsBoundForPipeline(m_boundGraphicsPipeline))
        {
            error = "Draw requires all pipeline descriptor sets to be bound and complete.";
            return false;
        }

        const RenderTargetDesc& activeTargetDesc =
            m_renderTargets[m_boundRenderTarget.index].desc;

        if ((activePipelineDesc.depthState.testEnable ||
             activePipelineDesc.depthState.writeEnable) &&
            !activeTargetDesc.depthAttachment.IsValid())
        {
            error = "Depth-enabled pipeline requires a depth attachment.";
            return false;
        }

        if (!IsHandleValid(m_boundVertexBuffer))
        {
            error = "Draw requires a valid bound vertex buffer.";
            return false;
        }

        const BufferSlot& vertexSlot =
            m_buffers[m_boundVertexBuffer.index];

        if (vertexSlot.desc.usage != BufferUsage::Vertex ||
            m_boundVertexBufferOffset >= vertexSlot.desc.sizeBytes)
        {
            error = "Bound vertex buffer state is invalid.";
            return false;
        }

        const VertexInputLayout& vertexInput =
            m_graphicsPipelines[m_boundGraphicsPipeline.index].desc.vertexInput;

        if (!IsVertexFetchRangeValid(
            vertexInput,
            vertexSlot.desc.sizeBytes,
            m_boundVertexBufferOffset,
            firstVertex,
            vertexCount
        ))
        {
            error = "Draw exceeds the bound vertex buffer's attribute range.";
            return false;
        }

        constexpr std::uint32_t maxValue =
            std::numeric_limits<std::uint32_t>::max();

        if (firstVertex > maxValue - vertexCount ||
            firstInstance > maxValue - instanceCount)
        {
            error = "Draw range exceeds the supported integer range.";
            return false;
        }

        if (m_recordingStats.drawCallCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Draw call counter exhausted.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::Draw;
        command.pipeline = m_boundGraphicsPipeline;
        command.vertexBuffer = m_boundVertexBuffer;
        command.vertexBufferOffset = m_boundVertexBufferOffset;
        command.elementCount = vertexCount;
        command.instanceCount = instanceCount;
        command.firstElement = firstVertex;
        command.firstInstance = firstInstance;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        ++m_recordingStats.drawCallCount;
        return true;
    }

    bool NullRenderDevice::DrawIndexed(
        std::uint32_t indexCount,
        std::uint32_t instanceCount,
        std::uint32_t firstIndex,
        std::int32_t vertexOffset,
        std::uint32_t firstInstance,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Indexed draw requires an active render frame.";
            return false;
        }

        if (indexCount == 0U || instanceCount == 0U)
        {
            error = "Indexed draw index and instance counts must be greater than zero.";
            return false;
        }

        if (!IsGraphicsPipelineHandleValid(m_boundGraphicsPipeline))
        {
            error = "Indexed draw requires a valid bound graphics pipeline.";
            return false;
        }

        if (!IsRenderTargetHandleValid(m_boundRenderTarget) ||
            !m_hasViewport || !m_hasScissor)
        {
            error = "Indexed draw requires a bound render target, viewport and scissor.";
            return false;
        }

        const GraphicsPipelineDesc& activePipelineDesc =
            m_graphicsPipelines[m_boundGraphicsPipeline.index].desc;

        if (!AreDescriptorSetsBoundForPipeline(m_boundGraphicsPipeline))
        {
            error = "Draw requires all pipeline descriptor sets to be bound and complete.";
            return false;
        }

        const RenderTargetDesc& activeTargetDesc =
            m_renderTargets[m_boundRenderTarget.index].desc;

        if ((activePipelineDesc.depthState.testEnable ||
             activePipelineDesc.depthState.writeEnable) &&
            !activeTargetDesc.depthAttachment.IsValid())
        {
            error = "Depth-enabled pipeline requires a depth attachment.";
            return false;
        }

        if (!IsHandleValid(m_boundVertexBuffer))
        {
            error = "Indexed draw requires a valid bound vertex buffer.";
            return false;
        }

        if (!IsHandleValid(m_boundIndexBuffer))
        {
            error = "Indexed draw requires a valid bound index buffer.";
            return false;
        }

        const BufferSlot& vertexSlot =
            m_buffers[m_boundVertexBuffer.index];

        const BufferSlot& indexSlot =
            m_buffers[m_boundIndexBuffer.index];

        if (vertexSlot.desc.usage != BufferUsage::Vertex ||
            m_boundVertexBufferOffset >= vertexSlot.desc.sizeBytes)
        {
            error = "Bound vertex buffer state is invalid.";
            return false;
        }

        if (indexSlot.desc.usage != BufferUsage::Index)
        {
            error = "Bound index buffer state is invalid.";
            return false;
        }

        const std::uint64_t indexSize =
            GetIndexTypeSize(m_boundIndexType);

        if (indexSize == 0U ||
            m_boundIndexBufferOffset % indexSize != 0U)
        {
            error = "Bound index type or offset is invalid.";
            return false;
        }

        const std::uint64_t availableBytes =
            indexSlot.desc.sizeBytes - m_boundIndexBufferOffset;

        if (firstIndex > availableBytes / indexSize)
        {
            error = "Indexed draw start exceeds index buffer capacity.";
            return false;
        }

        const std::uint64_t firstIndexBytes =
            static_cast<std::uint64_t>(firstIndex) * indexSize;

        const std::uint64_t remainingBytes =
            availableBytes - firstIndexBytes;

        if (indexCount > remainingBytes / indexSize)
        {
            error = "Indexed draw exceeds index buffer capacity.";
            return false;
        }

        constexpr std::uint32_t maxValue =
            std::numeric_limits<std::uint32_t>::max();

        if (firstInstance > maxValue - instanceCount ||
            firstIndex > maxValue - indexCount)
        {
            error = "Indexed draw range exceeds the supported integer range.";
            return false;
        }

        const VertexInputLayout& vertexInput =
            m_graphicsPipelines[m_boundGraphicsPipeline.index].desc.vertexInput;

        if (!vertexInput.attributes.empty())
        {
            std::uint64_t maximumVertexIndex = 0U;

            for (std::uint32_t i = 0U; i < indexCount; ++i)
            {
                const std::uint64_t indexByteOffset =
                    m_boundIndexBufferOffset +
                    firstIndexBytes +
                    static_cast<std::uint64_t>(i) * indexSize;

                const std::byte* indexData =
                    indexSlot.data.data() +
                    static_cast<std::size_t>(indexByteOffset);

                std::uint32_t rawIndex = 0U;

                if (m_boundIndexType == IndexType::UInt16)
                {
                    std::uint16_t value = 0U;
                    std::memcpy(&value, indexData, sizeof(value));
                    rawIndex = value;
                }
                else
                {
                    std::memcpy(
                        &rawIndex,
                        indexData,
                        sizeof(rawIndex)
                    );
                }

                const std::int64_t effectiveVertexIndex =
                    static_cast<std::int64_t>(rawIndex) +
                    static_cast<std::int64_t>(vertexOffset);

                if (effectiveVertexIndex < 0)
                {
                    error = "Indexed draw produces a negative vertex index.";
                    return false;
                }

                maximumVertexIndex = std::max(
                    maximumVertexIndex,
                    static_cast<std::uint64_t>(effectiveVertexIndex)
                );
            }

            if (!IsVertexFetchRangeValid(
                vertexInput,
                vertexSlot.desc.sizeBytes,
                m_boundVertexBufferOffset,
                maximumVertexIndex,
                1U
            ))
            {
                error = "Indexed draw exceeds the bound vertex buffer's attribute range.";
                return false;
            }
        }

        if (m_recordingStats.indexedDrawCallCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Indexed draw call counter exhausted.";
            return false;
        }

        if (m_recordingStats.drawCallCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Draw call counter exhausted.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::DrawIndexed;
        command.pipeline = m_boundGraphicsPipeline;
        command.vertexBuffer = m_boundVertexBuffer;
        command.indexBuffer = m_boundIndexBuffer;
        command.vertexBufferOffset = m_boundVertexBufferOffset;
        command.indexBufferOffset = m_boundIndexBufferOffset;
        command.indexType = m_boundIndexType;
        command.elementCount = indexCount;
        command.instanceCount = instanceCount;
        command.firstElement = firstIndex;
        command.firstInstance = firstInstance;
        command.vertexOffset = vertexOffset;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        ++m_recordingStats.drawCallCount;
        ++m_recordingStats.indexedDrawCallCount;

        return true;
    }

    bool NullRenderDevice::IsRenderTargetHandleValid(
        RenderTargetHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_renderTargets.size())
        {
            return false;
        }

        const RenderTargetSlot& slot =
            m_renderTargets[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    bool NullRenderDevice::IsGraphicsPipelineHandleValid(
        GraphicsPipelineHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_graphicsPipelines.size())
        {
            return false;
        }

        const GraphicsPipelineSlot& slot =
            m_graphicsPipelines[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    bool NullRenderDevice::IsShaderHandleValid(
        ShaderHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_shaders.size())
        {
            return false;
        }

        const ShaderSlot& slot = m_shaders[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    bool NullRenderDevice::IsHandleValid(
        BufferHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_buffers.size())
        {
            return false;
        }

        const BufferSlot& slot = m_buffers[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    bool NullRenderDevice::IsSamplerHandleValid(
        SamplerHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_samplers.size())
        {
            return false;
        }

        const SamplerSlot& slot = m_samplers[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    bool NullRenderDevice::IsTextureHandleValid(
        TextureHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_textures.size())
        {
            return false;
        }

        const TextureSlot& slot = m_textures[handle.index];

        return slot.active &&
               slot.generation == handle.generation;
    }

    BufferCreateResult NullRenderDevice::CreateBuffer(
        const BufferDesc& desc,
        std::span<const std::byte> initialData
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (desc.sizeBytes == 0U)
        {
            return {{}, "Buffer size must be greater than zero."};
        }

        if (desc.sizeBytes >
            static_cast<std::uint64_t>(
                std::numeric_limits<std::size_t>::max()
            ))
        {
            return {{}, "Buffer size exceeds the platform size limit."};
        }

        if (m_desc.maximumBufferBytes != 0U &&
            desc.sizeBytes > m_desc.maximumBufferBytes)
        {
            return {{}, "Buffer exceeds the configured device limit."};
        }

        if (initialData.size() > desc.sizeBytes)
        {
            return {{}, "Initial buffer data exceeds buffer capacity."};
        }

        try
        {
            std::vector<std::byte> storage(
                static_cast<std::size_t>(desc.sizeBytes),
                std::byte{0}
            );

            std::copy(
                initialData.begin(),
                initialData.end(),
                storage.begin()
            );

            std::uint32_t index = BufferHandle::InvalidIndex;

            if (!m_freeSlots.empty())
            {
                index = m_freeSlots.back();
                m_freeSlots.pop_back();
            }
            else
            {
                if (m_buffers.size() >=
                    static_cast<std::size_t>(
                        BufferHandle::InvalidIndex
                    ))
                {
                    return {{}, "Render buffer handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(m_buffers.size());
                m_buffers.emplace_back();
            }

            BufferSlot& slot = m_buffers[index];

            slot.desc = desc;
            slot.data = std::move(storage);
            slot.active = true;

            return {
                BufferHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Buffer creation failed: ") + exception.what()
            };
        }
    }

    bool NullRenderDevice::WriteBuffer(
        BufferHandle handle,
        std::uint64_t offset,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale render buffer handle.";
            return false;
        }

        BufferSlot& slot = m_buffers[handle.index];

        if (offset > slot.desc.sizeBytes ||
            data.size() > slot.desc.sizeBytes - offset)
        {
            error = "Buffer write exceeds buffer capacity.";
            return false;
        }

        const auto start = slot.data.begin() +
            static_cast<std::ptrdiff_t>(offset);

        std::copy(data.begin(), data.end(), start);

        return true;
    }

    void NullRenderDevice::ReleaseBufferSlot(std::uint32_t index)
    {
        BufferSlot& slot = m_buffers[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.data.clear();
        slot.desc = {};

        slot.generation = NextGeneration(slot.generation);

        m_freeSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyBuffer(
        BufferHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale render buffer handle.";
            return false;
        }

        for (const DescriptorSetSlot& set : m_descriptorSets)
        {
            if (!set.active)
            {
                continue;
            }

            for (const DescriptorElementValue& element : set.elements)
            {
                if (element.initialized &&
                    element.resourceType ==
                        DescriptorResourceType::UniformBuffer &&
                    element.buffer == handle)
                {
                    error = "Cannot destroy a buffer referenced by a descriptor set.";
                    return false;
                }
            }
        }

        ReleaseBufferSlot(handle.index);

        return true;
    }

    bool NullRenderDevice::IsBufferValid(
        BufferHandle handle
    ) const noexcept
    {
        return m_initialized && IsHandleValid(handle);
    }

    std::optional<BufferDesc> NullRenderDevice::GetBufferDesc(
        BufferHandle handle
    ) const noexcept
    {
        if (!m_initialized || !IsHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_buffers[handle.index].desc;
    }





    RenderTargetCreateResult NullRenderDevice::CreateRenderTarget(
        const RenderTargetDesc& desc
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (!IsTextureHandleValid(desc.colorAttachment))
        {
            return {{}, "Render target requires a valid color attachment."};
        }

        const TextureDesc& colorDesc =
            m_textures[desc.colorAttachment.index].desc;

        if (colorDesc.format == TextureFormat::Depth32_Float)
        {
            return {
                {},
                "Color attachment must use a color texture format."
            };
        }

        if (desc.sampledDepthAttachment &&
            !desc.depthAttachment.IsValid())
        {
            return {
                {},
                "A sampled depth attachment requires a valid depth texture."
            };
        }

        if (desc.depthAttachment.IsValid())
        {
            if (!IsTextureHandleValid(desc.depthAttachment))
            {
                return {
                    {},
                    "Render target depth attachment handle is invalid."
                };
            }

            const TextureDesc& depthDesc =
                m_textures[desc.depthAttachment.index].desc;

            if (depthDesc.format != TextureFormat::Depth32_Float)
            {
                return {
                    {},
                    "Depth attachment must use Depth32_Float format."
                };
            }

            if (depthDesc.width != colorDesc.width ||
                depthDesc.height != colorDesc.height)
            {
                return {
                    {},
                    "Color and depth attachments must have matching dimensions."
                };
            }
        }
        else if (desc.depthAttachment != TextureHandle{})
        {
            return {
                {},
                "Render target depth attachment handle is malformed."
            };
        }

        try
        {
            std::uint32_t index = RenderTargetHandle::InvalidIndex;

            if (!m_freeRenderTargetSlots.empty())
            {
                index = m_freeRenderTargetSlots.back();
                m_freeRenderTargetSlots.pop_back();
            }
            else
            {
                if (m_desc.maximumRenderTargetCount != 0U &&
                    m_renderTargets.size() >=
                        static_cast<std::size_t>(
                            m_desc.maximumRenderTargetCount
                        ))
                {
                    return {
                        {},
                        "Configured render target capacity exhausted."
                    };
                }

                if (m_renderTargets.size() >=
                    static_cast<std::size_t>(
                        RenderTargetHandle::InvalidIndex
                    ))
                {
                    return {
                        {},
                        "Render target handle capacity exhausted."
                    };
                }

                index = static_cast<std::uint32_t>(
                    m_renderTargets.size()
                );

                m_renderTargets.emplace_back();
            }

            RenderTargetSlot& slot = m_renderTargets[index];
            slot.desc = desc;
            slot.active = true;

            return {
                RenderTargetHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Render target creation failed: ") +
                    exception.what()
            };
        }
    }

    void NullRenderDevice::ReleaseRenderTargetSlot(
        std::uint32_t index
    )
    {
        RenderTargetSlot& slot = m_renderTargets[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.desc = {};
        slot.generation = NextGeneration(slot.generation);

        m_freeRenderTargetSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyRenderTarget(
        RenderTargetHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsRenderTargetHandleValid(handle))
        {
            error = "Invalid or stale render target handle.";
            return false;
        }

        if (m_frameActive && m_boundRenderTarget == handle)
        {
            error = "Cannot destroy the render target while it is bound.";
            return false;
        }

        ReleaseRenderTargetSlot(handle.index);
        return true;
    }

    bool NullRenderDevice::IsRenderTargetValid(
        RenderTargetHandle handle
    ) const noexcept
    {
        return m_initialized && IsRenderTargetHandleValid(handle);
    }

    std::optional<RenderTargetDesc>
    NullRenderDevice::GetRenderTargetDesc(
        RenderTargetHandle handle
    ) const noexcept
    {
        if (!m_initialized ||
            !IsRenderTargetHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_renderTargets[handle.index].desc;
    }

    RenderTargetHandle
    NullRenderDevice::GetCurrentBackbufferRenderTarget() const noexcept
    {
        return {};
    }

    bool NullRenderDevice::BindRenderTarget(
        RenderTargetHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Render target binding requires an active frame.";
            return false;
        }

        if (!IsRenderTargetHandleValid(handle))
        {
            error = "Invalid or stale render target handle.";
            return false;
        }

        const RenderTargetDesc& desc =
            m_renderTargets[handle.index].desc;

        if (!IsTextureHandleValid(desc.colorAttachment))
        {
            error = "Render target color attachment is no longer valid.";
            return false;
        }

        const TextureDesc& colorDesc =
            m_textures[desc.colorAttachment.index].desc;

        if (desc.depthAttachment.IsValid() &&
            !IsTextureHandleValid(desc.depthAttachment))
        {
            error = "Render target depth attachment is no longer valid.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::BindRenderTarget;
        command.renderTarget = handle;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        m_boundRenderTarget = handle;

        // A newly bound target starts with full-size viewport and scissor.
        m_viewport = RenderViewport{
            0.0F,
            0.0F,
            static_cast<float>(colorDesc.width),
            static_cast<float>(colorDesc.height),
            0.0F,
            1.0F
        };

        m_scissor = ScissorRect{
            0,
            0,
            colorDesc.width,
            colorDesc.height
        };

        m_hasViewport = true;
        m_hasScissor = true;

        return true;
    }

    bool NullRenderDevice::SetViewport(
        const RenderViewport& viewport,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Viewport changes require an active frame.";
            return false;
        }

        if (!IsRenderTargetHandleValid(m_boundRenderTarget))
        {
            error = "Viewport changes require a bound render target.";
            return false;
        }

        if (!std::isfinite(viewport.x) ||
            !std::isfinite(viewport.y) ||
            !std::isfinite(viewport.width) ||
            !std::isfinite(viewport.height) ||
            !std::isfinite(viewport.minDepth) ||
            !std::isfinite(viewport.maxDepth))
        {
            error = "Viewport values must be finite.";
            return false;
        }

        if (viewport.x < 0.0F ||
            viewport.y < 0.0F ||
            viewport.width <= 0.0F ||
            viewport.height <= 0.0F ||
            viewport.minDepth < 0.0F ||
            viewport.maxDepth > 1.0F ||
            viewport.minDepth > viewport.maxDepth)
        {
            error = "Viewport dimensions or depth range are invalid.";
            return false;
        }

        const RenderTargetDesc& targetDesc =
            m_renderTargets[m_boundRenderTarget.index].desc;

        const TextureDesc& colorDesc =
            m_textures[targetDesc.colorAttachment.index].desc;

        const double right =
            static_cast<double>(viewport.x) + viewport.width;

        const double bottom =
            static_cast<double>(viewport.y) + viewport.height;

        if (right > colorDesc.width || bottom > colorDesc.height)
        {
            error = "Viewport exceeds render target dimensions.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::SetViewport;
        command.viewport = viewport;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        m_viewport = viewport;
        m_hasViewport = true;

        return true;
    }

    bool NullRenderDevice::SetScissor(
        const ScissorRect& scissor,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Scissor changes require an active frame.";
            return false;
        }

        if (!IsRenderTargetHandleValid(m_boundRenderTarget))
        {
            error = "Scissor changes require a bound render target.";
            return false;
        }

        if (scissor.x < 0 || scissor.y < 0 ||
            scissor.width == 0U || scissor.height == 0U)
        {
            error = "Scissor rectangle dimensions or origin are invalid.";
            return false;
        }

        const RenderTargetDesc& targetDesc =
            m_renderTargets[m_boundRenderTarget.index].desc;

        const TextureDesc& colorDesc =
            m_textures[targetDesc.colorAttachment.index].desc;

        const std::uint64_t right =
            static_cast<std::uint64_t>(scissor.x) + scissor.width;

        const std::uint64_t bottom =
            static_cast<std::uint64_t>(scissor.y) + scissor.height;

        if (right > colorDesc.width || bottom > colorDesc.height)
        {
            error = "Scissor rectangle exceeds render target dimensions.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::SetScissor;
        command.scissor = scissor;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        m_scissor = scissor;
        m_hasScissor = true;

        return true;
    }

    bool NullRenderDevice::ClearColor(
        const ClearColorValue& color,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive ||
            !IsRenderTargetHandleValid(m_boundRenderTarget))
        {
            error = "Color clear requires an active frame and bound render target.";
            return false;
        }

        if (!std::isfinite(color.r) ||
            !std::isfinite(color.g) ||
            !std::isfinite(color.b) ||
            !std::isfinite(color.a) ||
            color.r < 0.0F || color.r > 1.0F ||
            color.g < 0.0F || color.g > 1.0F ||
            color.b < 0.0F || color.b > 1.0F ||
            color.a < 0.0F || color.a > 1.0F)
        {
            error = "Color clear values must be finite and within [0, 1].";
            return false;
        }

        if (m_recordingStats.clearCallCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Clear call counter exhausted.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::ClearColor;
        command.renderTarget = m_boundRenderTarget;
        command.clearColor = color;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        ++m_recordingStats.clearCallCount;
        return true;
    }

    bool NullRenderDevice::ClearDepth(
        float depth,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive ||
            !IsRenderTargetHandleValid(m_boundRenderTarget))
        {
            error = "Depth clear requires an active frame and bound render target.";
            return false;
        }

        const RenderTargetDesc& desc =
            m_renderTargets[m_boundRenderTarget.index].desc;

        if (!desc.depthAttachment.IsValid() ||
            !IsTextureHandleValid(desc.depthAttachment))
        {
            error = "Bound render target has no valid depth attachment.";
            return false;
        }

        if (!std::isfinite(depth) || depth < 0.0F || depth > 1.0F)
        {
            error = "Depth clear value must be finite and within [0, 1].";
            return false;
        }

        if (m_recordingStats.clearCallCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Clear call counter exhausted.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::ClearDepth;
        command.renderTarget = m_boundRenderTarget;
        command.clearDepth = depth;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        ++m_recordingStats.clearCallCount;
        return true;
    }

    DescriptorSetLayoutCreateResult
    NullRenderDevice::CreateDescriptorSetLayout(
        const DescriptorSetLayoutDesc& desc
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (m_desc.maximumDescriptorBindingsPerSet != 0U &&
            desc.bindings.size() >
                m_desc.maximumDescriptorBindingsPerSet)
        {
            return {{}, "Descriptor layout exceeds the binding limit."};
        }

        std::uint64_t totalElements = 0U;

        for (std::size_t i = 0; i < desc.bindings.size(); ++i)
        {
            const DescriptorBindingDesc& binding = desc.bindings[i];

            if (!IsValidDescriptorResourceType(binding.resourceType))
            {
                return {{}, "Descriptor layout contains an invalid resource type."};
            }

            if (!IsValidShaderStageFlags(binding.shaderStages))
            {
                return {{}, "Descriptor layout contains invalid shader visibility."};
            }

            if (binding.descriptorCount == 0U)
            {
                return {{}, "Descriptor binding count must be greater than zero."};
            }

            totalElements += binding.descriptorCount;

            if (totalElements >
                std::numeric_limits<std::uint32_t>::max())
            {
                return {{}, "Descriptor layout element count exceeds the supported range."};
            }

            for (std::size_t j = 0; j < i; ++j)
            {
                if (desc.bindings[j].binding == binding.binding)
                {
                    return {{}, "Descriptor layout contains duplicate binding numbers."};
                }
            }
        }

        if (m_desc.maximumDescriptorElementsPerSet != 0U &&
            totalElements > m_desc.maximumDescriptorElementsPerSet)
        {
            return {{}, "Descriptor layout exceeds the descriptor element limit."};
        }

        try
        {
            DescriptorSetLayoutDesc storedDesc = desc;

            std::uint32_t index =
                DescriptorSetLayoutHandle::InvalidIndex;

            if (!m_freeDescriptorSetLayoutSlots.empty())
            {
                index = m_freeDescriptorSetLayoutSlots.back();
                m_freeDescriptorSetLayoutSlots.pop_back();
            }
            else
            {
                if (m_desc.maximumDescriptorSetLayoutCount != 0U &&
                    m_descriptorSetLayouts.size() >=
                        m_desc.maximumDescriptorSetLayoutCount)
                {
                    return {{}, "Configured descriptor layout capacity exhausted."};
                }

                if (m_descriptorSetLayouts.size() >=
                    static_cast<std::size_t>(
                        DescriptorSetLayoutHandle::InvalidIndex
                    ))
                {
                    return {{}, "Descriptor layout handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(
                    m_descriptorSetLayouts.size()
                );
                m_descriptorSetLayouts.emplace_back();
            }

            DescriptorSetLayoutSlot& slot =
                m_descriptorSetLayouts[index];

            slot.desc = std::move(storedDesc);
            slot.active = true;

            return {
                DescriptorSetLayoutHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Descriptor layout creation failed: ") +
                    exception.what()
            };
        }
    }

    bool NullRenderDevice::IsDescriptorSetLayoutHandleValid(
        DescriptorSetLayoutHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_descriptorSetLayouts.size())
        {
            return false;
        }

        const DescriptorSetLayoutSlot& slot =
            m_descriptorSetLayouts[handle.index];

        return slot.active && slot.generation == handle.generation;
    }

    void NullRenderDevice::ReleaseDescriptorSetLayoutSlot(
        std::uint32_t index
    )
    {
        DescriptorSetLayoutSlot& slot =
            m_descriptorSetLayouts[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.desc = {};
        slot.generation = NextGeneration(slot.generation);

        m_freeDescriptorSetLayoutSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyDescriptorSetLayout(
        DescriptorSetLayoutHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsDescriptorSetLayoutHandleValid(handle))
        {
            error = "Invalid or stale descriptor set layout handle.";
            return false;
        }

        for (const DescriptorSetSlot& set : m_descriptorSets)
        {
            if (set.active && set.layout == handle)
            {
                error = "Cannot destroy a descriptor layout referenced by a descriptor set.";
                return false;
            }
        }

        for (const GraphicsPipelineSlot& pipeline : m_graphicsPipelines)
        {
            if (!pipeline.active)
            {
                continue;
            }

            for (const DescriptorSetLayoutHandle pipelineLayout :
                 pipeline.desc.descriptorSetLayouts)
            {
                if (pipelineLayout == handle)
                {
                    error = "Cannot destroy a descriptor layout referenced by a graphics pipeline.";
                    return false;
                }
            }
        }

        ReleaseDescriptorSetLayoutSlot(handle.index);
        return true;
    }

    bool NullRenderDevice::IsDescriptorSetLayoutValid(
        DescriptorSetLayoutHandle handle
    ) const noexcept
    {
        return m_initialized &&
               IsDescriptorSetLayoutHandleValid(handle);
    }

    std::optional<DescriptorSetLayoutDesc>
    NullRenderDevice::GetDescriptorSetLayoutDesc(
        DescriptorSetLayoutHandle handle
    ) const
    {
        if (!m_initialized ||
            !IsDescriptorSetLayoutHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_descriptorSetLayouts[handle.index].desc;
    }

    DescriptorSetCreateResult NullRenderDevice::CreateDescriptorSet(
        DescriptorSetLayoutHandle layout
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (!IsDescriptorSetLayoutHandleValid(layout))
        {
            return {{}, "Invalid or stale descriptor set layout handle."};
        }

        try
        {
            const DescriptorSetLayoutDesc& layoutDesc =
                m_descriptorSetLayouts[layout.index].desc;

            std::vector<DescriptorElementValue> elements;

            std::uint64_t totalElements = 0U;
            for (const DescriptorBindingDesc& binding : layoutDesc.bindings)
            {
                totalElements += binding.descriptorCount;
            }

            if (totalElements >
                static_cast<std::uint64_t>(
                    std::numeric_limits<std::size_t>::max()
                ))
            {
                return {{}, "Descriptor set element count exceeds the platform limit."};
            }

            elements.reserve(static_cast<std::size_t>(totalElements));

            for (const DescriptorBindingDesc& binding : layoutDesc.bindings)
            {
                for (std::uint32_t arrayElement = 0U;
                     arrayElement < binding.descriptorCount;
                     ++arrayElement)
                {
                    DescriptorElementValue element;
                    element.binding = binding.binding;
                    element.arrayElement = arrayElement;
                    element.resourceType = binding.resourceType;
                    elements.push_back(element);
                }
            }

            std::uint32_t index = DescriptorSetHandle::InvalidIndex;

            if (!m_freeDescriptorSetSlots.empty())
            {
                index = m_freeDescriptorSetSlots.back();
                m_freeDescriptorSetSlots.pop_back();
            }
            else
            {
                if (m_desc.maximumDescriptorSetCount != 0U &&
                    m_descriptorSets.size() >=
                        m_desc.maximumDescriptorSetCount)
                {
                    return {{}, "Configured descriptor set capacity exhausted."};
                }

                if (m_descriptorSets.size() >=
                    static_cast<std::size_t>(
                        DescriptorSetHandle::InvalidIndex
                    ))
                {
                    return {{}, "Descriptor set handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(
                    m_descriptorSets.size()
                );
                m_descriptorSets.emplace_back();
            }

            DescriptorSetSlot& slot = m_descriptorSets[index];
            slot.layout = layout;
            slot.elements = std::move(elements);
            slot.active = true;

            return {
                DescriptorSetHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Descriptor set creation failed: ") +
                    exception.what()
            };
        }
    }

    bool NullRenderDevice::IsDescriptorSetHandleValid(
        DescriptorSetHandle handle
    ) const noexcept
    {
        if (!handle.IsValid() ||
            handle.index >= m_descriptorSets.size())
        {
            return false;
        }

        const DescriptorSetSlot& slot =
            m_descriptorSets[handle.index];

        return slot.active && slot.generation == handle.generation;
    }

    void NullRenderDevice::ReleaseDescriptorSetSlot(
        std::uint32_t index
    )
    {
        DescriptorSetSlot& slot = m_descriptorSets[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.layout = {};
        slot.elements.clear();
        slot.generation = NextGeneration(slot.generation);

        m_freeDescriptorSetSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyDescriptorSet(
        DescriptorSetHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsDescriptorSetHandleValid(handle))
        {
            error = "Invalid or stale descriptor set handle.";
            return false;
        }

        if (m_frameActive)
        {
            error = "Cannot destroy descriptor sets during an active render frame.";
            return false;
        }

        ReleaseDescriptorSetSlot(handle.index);
        return true;
    }

    bool NullRenderDevice::IsDescriptorSetValid(
        DescriptorSetHandle handle
    ) const noexcept
    {
        return m_initialized && IsDescriptorSetHandleValid(handle);
    }

    std::optional<DescriptorSetLayoutHandle>
    NullRenderDevice::GetDescriptorSetLayout(
        DescriptorSetHandle handle
    ) const noexcept
    {
        if (!m_initialized || !IsDescriptorSetHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_descriptorSets[handle.index].layout;
    }

    bool NullRenderDevice::IsDescriptorSetComplete(
        DescriptorSetHandle handle
    ) const noexcept
    {
        if (!IsDescriptorSetHandleValid(handle))
        {
            return false;
        }

        const DescriptorSetSlot& set =
            m_descriptorSets[handle.index];

        if (!IsDescriptorSetLayoutHandleValid(set.layout))
        {
            return false;
        }

        for (const DescriptorElementValue& element : set.elements)
        {
            if (!element.initialized)
            {
                return false;
            }

            switch (element.resourceType)
            {
                case DescriptorResourceType::UniformBuffer:
                {
                    if (!IsHandleValid(element.buffer))
                    {
                        return false;
                    }

                    const BufferSlot& buffer =
                        m_buffers[element.buffer.index];

                    if (buffer.desc.usage != BufferUsage::Uniform ||
                        element.range == 0U ||
                        element.offset > buffer.desc.sizeBytes ||
                        element.range >
                            buffer.desc.sizeBytes - element.offset)
                    {
                        return false;
                    }

                    break;
                }

                case DescriptorResourceType::SampledTexture:
                    if (!IsTextureHandleValid(element.texture))
                    {
                        return false;
                    }
                    break;

                case DescriptorResourceType::Sampler:
                    if (!IsSamplerHandleValid(element.sampler))
                    {
                        return false;
                    }
                    break;
            }
        }

        return true;
    }

    bool NullRenderDevice::AreDescriptorSetsBoundForPipeline(
        GraphicsPipelineHandle pipeline
    ) const noexcept
    {
        if (!IsGraphicsPipelineHandleValid(pipeline))
        {
            return false;
        }

        const auto& expectedLayouts =
            m_graphicsPipelines[pipeline.index].desc.descriptorSetLayouts;

        if (m_boundDescriptorSets.size() != expectedLayouts.size())
        {
            return false;
        }

        for (std::size_t index = 0; index < expectedLayouts.size(); ++index)
        {
            const DescriptorSetHandle setHandle =
                m_boundDescriptorSets[index];

            if (!IsDescriptorSetHandleValid(setHandle))
            {
                return false;
            }

            const DescriptorSetSlot& set =
                m_descriptorSets[setHandle.index];

            if (set.layout != expectedLayouts[index] ||
                !IsDescriptorSetComplete(setHandle))
            {
                return false;
            }
        }

        return true;
    }

    bool NullRenderDevice::WriteDescriptorBuffer(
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

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (m_frameActive)
        {
            error = "Descriptor resources can only be updated outside a frame.";
            return false;
        }

        if (!IsDescriptorSetHandleValid(setHandle) ||
            !IsHandleValid(bufferHandle))
        {
            error = "Invalid or stale descriptor set or buffer handle.";
            return false;
        }

        DescriptorSetSlot& set = m_descriptorSets[setHandle.index];

        const DescriptorSetLayoutDesc& layout =
            m_descriptorSetLayouts[set.layout.index].desc;

        const auto bindingDesc = std::find_if(
            layout.bindings.begin(),
            layout.bindings.end(),
            [binding](const DescriptorBindingDesc& candidate)
            {
                return candidate.binding == binding;
            }
        );

        if (bindingDesc == layout.bindings.end() ||
            bindingDesc->resourceType !=
                DescriptorResourceType::UniformBuffer ||
            arrayElement >= bindingDesc->descriptorCount)
        {
            error = "Descriptor binding does not accept this buffer element.";
            return false;
        }

        const BufferSlot& buffer = m_buffers[bufferHandle.index];

        if (buffer.desc.usage != BufferUsage::Uniform)
        {
            error = "Descriptor buffer must have uniform usage.";
            return false;
        }

        if (range == 0U ||
            offset > buffer.desc.sizeBytes ||
            range > buffer.desc.sizeBytes - offset)
        {
            error = "Descriptor buffer offset or range exceeds buffer capacity.";
            return false;
        }

        const auto element = std::find_if(
            set.elements.begin(),
            set.elements.end(),
            [binding, arrayElement](const DescriptorElementValue& candidate)
            {
                return candidate.binding == binding &&
                       candidate.arrayElement == arrayElement;
            }
        );

        if (element == set.elements.end())
        {
            error = "Descriptor set element was not allocated.";
            return false;
        }

        element->buffer = bufferHandle;
        element->texture = {};
        element->sampler = {};
        element->offset = offset;
        element->range = range;
        element->initialized = true;

        return true;
    }

    bool NullRenderDevice::WriteDescriptorTexture(
        DescriptorSetHandle setHandle,
        std::uint32_t binding,
        std::uint32_t arrayElement,
        TextureHandle textureHandle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (m_frameActive)
        {
            error = "Descriptor resources can only be updated outside a frame.";
            return false;
        }

        if (!IsDescriptorSetHandleValid(setHandle) ||
            !IsTextureHandleValid(textureHandle))
        {
            error = "Invalid or stale descriptor set or texture handle.";
            return false;
        }

        DescriptorSetSlot& set = m_descriptorSets[setHandle.index];

        const DescriptorSetLayoutDesc& layout =
            m_descriptorSetLayouts[set.layout.index].desc;

        const auto bindingDesc = std::find_if(
            layout.bindings.begin(),
            layout.bindings.end(),
            [binding](const DescriptorBindingDesc& candidate)
            {
                return candidate.binding == binding;
            }
        );

        if (bindingDesc == layout.bindings.end() ||
            bindingDesc->resourceType !=
                DescriptorResourceType::SampledTexture ||
            arrayElement >= bindingDesc->descriptorCount)
        {
            error = "Descriptor binding does not accept this texture element.";
            return false;
        }

        const auto element = std::find_if(
            set.elements.begin(),
            set.elements.end(),
            [binding, arrayElement](const DescriptorElementValue& candidate)
            {
                return candidate.binding == binding &&
                       candidate.arrayElement == arrayElement;
            }
        );

        if (element == set.elements.end())
        {
            error = "Descriptor set element was not allocated.";
            return false;
        }

        element->buffer = {};
        element->texture = textureHandle;
        element->sampler = {};
        element->offset = 0U;
        element->range = 0U;
        element->initialized = true;

        return true;
    }

    bool NullRenderDevice::WriteDescriptorSampler(
        DescriptorSetHandle setHandle,
        std::uint32_t binding,
        std::uint32_t arrayElement,
        SamplerHandle samplerHandle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (m_frameActive)
        {
            error = "Descriptor resources can only be updated outside a frame.";
            return false;
        }

        if (!IsDescriptorSetHandleValid(setHandle) ||
            !IsSamplerHandleValid(samplerHandle))
        {
            error = "Invalid or stale descriptor set or sampler handle.";
            return false;
        }

        DescriptorSetSlot& set = m_descriptorSets[setHandle.index];

        const DescriptorSetLayoutDesc& layout =
            m_descriptorSetLayouts[set.layout.index].desc;

        const auto bindingDesc = std::find_if(
            layout.bindings.begin(),
            layout.bindings.end(),
            [binding](const DescriptorBindingDesc& candidate)
            {
                return candidate.binding == binding;
            }
        );

        if (bindingDesc == layout.bindings.end() ||
            bindingDesc->resourceType !=
                DescriptorResourceType::Sampler ||
            arrayElement >= bindingDesc->descriptorCount)
        {
            error = "Descriptor binding does not accept this sampler element.";
            return false;
        }

        const auto element = std::find_if(
            set.elements.begin(),
            set.elements.end(),
            [binding, arrayElement](const DescriptorElementValue& candidate)
            {
                return candidate.binding == binding &&
                       candidate.arrayElement == arrayElement;
            }
        );

        if (element == set.elements.end())
        {
            error = "Descriptor set element was not allocated.";
            return false;
        }

        element->buffer = {};
        element->texture = {};
        element->sampler = samplerHandle;
        element->offset = 0U;
        element->range = 0U;
        element->initialized = true;

        return true;
    }

    bool NullRenderDevice::BindDescriptorSet(
        std::uint32_t setIndex,
        DescriptorSetHandle setHandle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Descriptor set binding requires an active render frame.";
            return false;
        }

        if (!IsGraphicsPipelineHandleValid(m_boundGraphicsPipeline))
        {
            error = "Descriptor set binding requires a bound graphics pipeline.";
            return false;
        }

        if (!IsDescriptorSetHandleValid(setHandle))
        {
            error = "Invalid or stale descriptor set handle.";
            return false;
        }

        const GraphicsPipelineDesc& pipeline =
            m_graphicsPipelines[m_boundGraphicsPipeline.index].desc;

        if (setIndex >= pipeline.descriptorSetLayouts.size() ||
            setIndex >= m_boundDescriptorSets.size())
        {
            error = "Descriptor set index is not present in the pipeline layout.";
            return false;
        }

        const DescriptorSetSlot& set =
            m_descriptorSets[setHandle.index];

        if (set.layout != pipeline.descriptorSetLayouts[setIndex])
        {
            error = "Descriptor set layout is incompatible with the pipeline.";
            return false;
        }

        if (!IsDescriptorSetComplete(setHandle))
        {
            error = "Descriptor set contains uninitialized or invalid resources.";
            return false;
        }

        RecordedCommand command;
        command.type = RecordedCommandType::BindDescriptorSet;
        command.descriptorSet = setHandle;
        command.descriptorSetIndex = setIndex;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        m_boundDescriptorSets[setIndex] = setHandle;
        return true;
    }

    GraphicsPipelineCreateResult
    NullRenderDevice::CreateGraphicsPipeline(
        const GraphicsPipelineDesc& desc
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (!IsValidPrimitiveTopology(desc.topology))
        {
            return {{}, "Unsupported graphics pipeline topology."};
        }

        if (!IsValidPolygonMode(desc.rasterization.polygonMode) ||
            !IsValidCullMode(desc.rasterization.cullMode) ||
            !IsValidFrontFace(desc.rasterization.frontFace))
        {
            return {
                {},
                "Graphics pipeline contains invalid rasterization state."
            };
        }

        if (!IsValidCompareOperation(
            desc.depthState.compareOperation
        ))
        {
            return {
                {},
                "Graphics pipeline contains an invalid depth comparison operation."
            };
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
            return {
                {},
                "Graphics pipeline contains invalid color blend state."
            };
        }

        if (!IsValidVertexInputLayout(desc.vertexInput))
        {
            return {
                {},
                "Graphics pipeline contains an invalid vertex input layout."
            };
        }

        for (const DescriptorSetLayoutHandle layout :
             desc.descriptorSetLayouts)
        {
            if (!IsDescriptorSetLayoutHandleValid(layout))
            {
                return {
                    {},
                    "Graphics pipeline contains an invalid descriptor set layout."
                };
            }
        }

        if (!IsShaderHandleValid(desc.vertexShader))
        {
            return {{}, "Invalid or stale vertex shader handle."};
        }

        if (!IsShaderHandleValid(desc.fragmentShader))
        {
            return {{}, "Invalid or stale fragment shader handle."};
        }

        const ShaderSlot& vertexShader =
            m_shaders[desc.vertexShader.index];

        const ShaderSlot& fragmentShader =
            m_shaders[desc.fragmentShader.index];

        if (vertexShader.desc.stage != ShaderStage::Vertex)
        {
            return {
                {},
                "Graphics pipeline vertex shader must use the vertex stage."
            };
        }

        if (fragmentShader.desc.stage != ShaderStage::Fragment)
        {
            return {
                {},
                "Graphics pipeline fragment shader must use the fragment stage."
            };
        }

        try
        {
            // Copy shader inputs before allocating a pipeline slot.
            GraphicsPipelineDesc storedDescription = desc;
            ShaderDesc storedVertexDescription = vertexShader.desc;
            ShaderDesc storedFragmentDescription = fragmentShader.desc;

            std::vector<std::byte> storedVertexBytecode =
                vertexShader.bytecode;

            std::vector<std::byte> storedFragmentBytecode =
                fragmentShader.bytecode;

            std::uint32_t index =
                GraphicsPipelineHandle::InvalidIndex;

            if (!m_freeGraphicsPipelineSlots.empty())
            {
                index = m_freeGraphicsPipelineSlots.back();
                m_freeGraphicsPipelineSlots.pop_back();
            }
            else
            {
                if (m_desc.maximumGraphicsPipelineCount != 0U &&
                    m_graphicsPipelines.size() >=
                        static_cast<std::size_t>(
                            m_desc.maximumGraphicsPipelineCount
                        ))
                {
                    return {
                        {},
                        "Configured graphics pipeline capacity exhausted."
                    };
                }

                if (m_graphicsPipelines.size() >=
                    static_cast<std::size_t>(
                        GraphicsPipelineHandle::InvalidIndex
                    ))
                {
                    return {
                        {},
                        "Graphics pipeline handle capacity exhausted."
                    };
                }

                index = static_cast<std::uint32_t>(
                    m_graphicsPipelines.size()
                );

                m_graphicsPipelines.emplace_back();
            }

            GraphicsPipelineSlot& slot =
                m_graphicsPipelines[index];

            slot.desc = std::move(storedDescription);
            slot.vertexShaderDesc =
                std::move(storedVertexDescription);
            slot.fragmentShaderDesc =
                std::move(storedFragmentDescription);
            slot.vertexBytecode = std::move(storedVertexBytecode);
            slot.fragmentBytecode = std::move(storedFragmentBytecode);
            slot.active = true;

            return {
                GraphicsPipelineHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Graphics pipeline creation failed: ") +
                    exception.what()
            };
        }
    }

    void NullRenderDevice::ReleaseGraphicsPipelineSlot(
        std::uint32_t index
    )
    {
        GraphicsPipelineSlot& slot = m_graphicsPipelines[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.desc = {};
        slot.vertexShaderDesc = {};
        slot.fragmentShaderDesc = {};
        slot.vertexBytecode.clear();
        slot.fragmentBytecode.clear();

        slot.generation = NextGeneration(slot.generation);

        m_freeGraphicsPipelineSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyGraphicsPipeline(
        GraphicsPipelineHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsGraphicsPipelineHandleValid(handle))
        {
            error = "Invalid or stale graphics pipeline handle.";
            return false;
        }

        ReleaseGraphicsPipelineSlot(handle.index);

        return true;
    }

    bool NullRenderDevice::IsGraphicsPipelineValid(
        GraphicsPipelineHandle handle
    ) const noexcept
    {
        return m_initialized &&
               IsGraphicsPipelineHandleValid(handle);
    }

    std::optional<GraphicsPipelineDesc>
    NullRenderDevice::GetGraphicsPipelineDesc(
        GraphicsPipelineHandle handle
    ) const
    {
        if (!m_initialized ||
            !IsGraphicsPipelineHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_graphicsPipelines[handle.index].desc;
    }

    ShaderCreateResult NullRenderDevice::CreateShader(
        const ShaderDesc& desc,
        std::span<const std::byte> bytecode
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (!IsValidShaderStage(desc.stage))
        {
            return {{}, "Unsupported shader stage."};
        }

        if (!IsValidShaderBinaryFormat(desc.binaryFormat))
        {
            return {{}, "Unsupported shader binary format."};
        }

        if (desc.entryPoint.empty())
        {
            return {{}, "Shader entry point cannot be empty."};
        }

        if (bytecode.empty())
        {
            return {{}, "Shader bytecode cannot be empty."};
        }

        if (desc.binaryFormat == ShaderBinaryFormat::SPIRV &&
            bytecode.size() % sizeof(std::uint32_t) != 0U)
        {
            return {
                {},
                "SPIR-V bytecode size must be a multiple of four bytes."
            };
        }

        if (m_desc.maximumShaderBytes != 0U &&
            bytecode.size() > m_desc.maximumShaderBytes)
        {
            return {{}, "Shader exceeds the configured binary size limit."};
        }

        try
        {
            std::vector<std::byte> storage(
                bytecode.begin(),
                bytecode.end()
            );

            ShaderDesc storedDescription = desc;

            std::uint32_t index = ShaderHandle::InvalidIndex;

            if (!m_freeShaderSlots.empty())
            {
                index = m_freeShaderSlots.back();
                m_freeShaderSlots.pop_back();
            }
            else
            {
                if (m_desc.maximumShaderCount != 0U &&
                    m_shaders.size() >=
                        static_cast<std::size_t>(
                            m_desc.maximumShaderCount
                        ))
                {
                    return {{}, "Configured shader capacity exhausted."};
                }

                if (m_shaders.size() >=
                    static_cast<std::size_t>(
                        ShaderHandle::InvalidIndex
                    ))
                {
                    return {{}, "Render shader handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(m_shaders.size());
                m_shaders.emplace_back();
            }

            ShaderSlot& slot = m_shaders[index];

            slot.desc = std::move(storedDescription);
            slot.bytecode = std::move(storage);
            slot.active = true;

            return {
                ShaderHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Shader creation failed: ") + exception.what()
            };
        }
    }

    void NullRenderDevice::ReleaseShaderSlot(std::uint32_t index)
    {
        ShaderSlot& slot = m_shaders[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.bytecode.clear();
        slot.desc = {};

        slot.generation = NextGeneration(slot.generation);

        m_freeShaderSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyShader(
        ShaderHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsShaderHandleValid(handle))
        {
            error = "Invalid or stale render shader handle.";
            return false;
        }

        ReleaseShaderSlot(handle.index);

        return true;
    }

    bool NullRenderDevice::IsShaderValid(
        ShaderHandle handle
    ) const noexcept
    {
        return m_initialized && IsShaderHandleValid(handle);
    }

    std::optional<ShaderDesc> NullRenderDevice::GetShaderDesc(
        ShaderHandle handle
    ) const noexcept
    {
        if (!m_initialized || !IsShaderHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_shaders[handle.index].desc;
    }

    SamplerCreateResult NullRenderDevice::CreateSampler(
        const SamplerDesc& desc
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (!IsValidSamplerFilter(desc.minFilter) ||
            !IsValidSamplerFilter(desc.magFilter))
        {
            return {{}, "Sampler contains an unsupported filter mode."};
        }

        if (!IsValidSamplerAddressMode(desc.addressU) ||
            !IsValidSamplerAddressMode(desc.addressV))
        {
            return {{}, "Sampler contains an unsupported address mode."};
        }

        try
        {
            std::uint32_t index = SamplerHandle::InvalidIndex;

            if (!m_freeSamplerSlots.empty())
            {
                index = m_freeSamplerSlots.back();
                m_freeSamplerSlots.pop_back();
            }
            else
            {
                if (m_desc.maximumSamplerCount != 0U &&
                    m_samplers.size() >=
                        static_cast<std::size_t>(
                            m_desc.maximumSamplerCount
                        ))
                {
                    return {{}, "Configured sampler capacity exhausted."};
                }

                if (m_samplers.size() >=
                    static_cast<std::size_t>(
                        SamplerHandle::InvalidIndex
                    ))
                {
                    return {{}, "Render sampler handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(m_samplers.size());
                m_samplers.emplace_back();
            }

            SamplerSlot& slot = m_samplers[index];

            slot.desc = desc;
            slot.active = true;

            return {
                SamplerHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Sampler creation failed: ") + exception.what()
            };
        }
    }

    void NullRenderDevice::ReleaseSamplerSlot(std::uint32_t index)
    {
        SamplerSlot& slot = m_samplers[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.desc = {};
        slot.generation = NextGeneration(slot.generation);

        m_freeSamplerSlots.push_back(index);
    }

    bool NullRenderDevice::DestroySampler(
        SamplerHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsSamplerHandleValid(handle))
        {
            error = "Invalid or stale render sampler handle.";
            return false;
        }

        for (const DescriptorSetSlot& set : m_descriptorSets)
        {
            if (!set.active)
            {
                continue;
            }

            for (const DescriptorElementValue& element : set.elements)
            {
                if (element.initialized &&
                    element.resourceType == DescriptorResourceType::Sampler &&
                    element.sampler == handle)
                {
                    error = "Cannot destroy a sampler referenced by a descriptor set.";
                    return false;
                }
            }
        }

        ReleaseSamplerSlot(handle.index);

        return true;
    }

    bool NullRenderDevice::IsSamplerValid(
        SamplerHandle handle
    ) const noexcept
    {
        return m_initialized && IsSamplerHandleValid(handle);
    }

    std::optional<SamplerDesc> NullRenderDevice::GetSamplerDesc(
        SamplerHandle handle
    ) const noexcept
    {
        if (!m_initialized || !IsSamplerHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_samplers[handle.index].desc;
    }

    TextureCreateResult NullRenderDevice::CreateTexture(
        const TextureDesc& desc,
        std::span<const std::byte> initialData
    )
    {
        if (!m_initialized)
        {
            return {{}, "Render device is not initialized."};
        }

        if (desc.width == 0U || desc.height == 0U)
        {
            return {{}, "Texture dimensions must be greater than zero."};
        }

        if (m_desc.maximumTextureDimension2D != 0U &&
            (desc.width > m_desc.maximumTextureDimension2D ||
             desc.height > m_desc.maximumTextureDimension2D))
        {
            return {{}, "Texture exceeds the configured dimension limit."};
        }

        const std::uint32_t bytesPerPixel =
            GetBytesPerPixel(desc.format);

        if (bytesPerPixel == 0U)
        {
            return {{}, "Unsupported texture format."};
        }

        constexpr std::uint64_t maxValue =
            std::numeric_limits<std::uint64_t>::max();

        const std::uint64_t width = desc.width;
        const std::uint64_t height = desc.height;

        if (width > maxValue / height)
        {
            return {{}, "Texture pixel count exceeds the size limit."};
        }

        const std::uint64_t pixelCount = width * height;

        if (pixelCount > maxValue / bytesPerPixel)
        {
            return {{}, "Texture byte size exceeds the size limit."};
        }

        const std::uint64_t totalBytes =
            pixelCount * bytesPerPixel;

        if (totalBytes >
            static_cast<std::uint64_t>(
                std::numeric_limits<std::size_t>::max()
            ))
        {
            return {{}, "Texture exceeds the platform size limit."};
        }

        if (m_desc.maximumTextureBytes != 0U &&
            totalBytes > m_desc.maximumTextureBytes)
        {
            return {{}, "Texture exceeds the configured device byte limit."};
        }

        if (initialData.size() > static_cast<std::size_t>(totalBytes))
        {
            return {{}, "Initial texture data exceeds texture capacity."};
        }

        try
        {
            std::vector<std::byte> storage(
                static_cast<std::size_t>(totalBytes),
                std::byte{0}
            );

            std::copy(
                initialData.begin(),
                initialData.end(),
                storage.begin()
            );

            std::uint32_t index = TextureHandle::InvalidIndex;

            if (!m_freeTextureSlots.empty())
            {
                index = m_freeTextureSlots.back();
                m_freeTextureSlots.pop_back();
            }
            else
            {
                if (m_textures.size() >=
                    static_cast<std::size_t>(
                        TextureHandle::InvalidIndex
                    ))
                {
                    return {{}, "Render texture handle capacity exhausted."};
                }

                index = static_cast<std::uint32_t>(m_textures.size());
                m_textures.emplace_back();
            }

            TextureSlot& slot = m_textures[index];

            slot.desc = desc;
            slot.data = std::move(storage);
            slot.active = true;

            return {
                TextureHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            return {
                {},
                std::string("Texture creation failed: ") + exception.what()
            };
        }
    }

    bool NullRenderDevice::WriteTexture(
        TextureHandle handle,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsTextureHandleValid(handle))
        {
            error = "Invalid or stale render texture handle.";
            return false;
        }

        TextureSlot& slot = m_textures[handle.index];

        if (data.size() != slot.data.size())
        {
            error = "Texture update must provide exactly the texture data size.";
            return false;
        }

        std::copy(data.begin(), data.end(), slot.data.begin());

        return true;
    }

    bool NullRenderDevice::ReadTexture(
        TextureHandle handle,
        std::span<std::byte> output,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (m_frameActive)
        {
            error = "Texture readback requires no active render frame.";
            return false;
        }

        if (!IsTextureValid(handle))
        {
            error = "Invalid or stale render texture handle.";
            return false;
        }

        const TextureSlot& slot = m_textures[handle.index];

        if (output.size() != slot.data.size())
        {
            error = "Texture readback output must match the exact texture data size.";
            return false;
        }

        std::copy(slot.data.begin(), slot.data.end(), output.begin());
        return true;
    }

    void NullRenderDevice::ReleaseTextureSlot(std::uint32_t index)
    {
        TextureSlot& slot = m_textures[index];

        if (!slot.active)
        {
            return;
        }

        slot.active = false;
        slot.data.clear();
        slot.desc = {};

        slot.generation = NextGeneration(slot.generation);

        m_freeTextureSlots.push_back(index);
    }

    bool NullRenderDevice::DestroyTexture(
        TextureHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!m_initialized)
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!IsTextureHandleValid(handle))
        {
            error = "Invalid or stale render texture handle.";
            return false;
        }

        for (const RenderTargetSlot& target : m_renderTargets)
        {
            if (!target.active)
            {
                continue;
            }

            if (target.desc.colorAttachment == handle ||
                target.desc.depthAttachment == handle)
            {
                error = "Cannot destroy a texture while it is attached to a render target.";
                return false;
            }
        }

        for (const DescriptorSetSlot& set : m_descriptorSets)
        {
            if (!set.active)
            {
                continue;
            }

            for (const DescriptorElementValue& element : set.elements)
            {
                if (element.initialized &&
                    element.resourceType ==
                        DescriptorResourceType::SampledTexture &&
                    element.texture == handle)
                {
                    error = "Cannot destroy a texture referenced by a descriptor set.";
                    return false;
                }
            }
        }

        ReleaseTextureSlot(handle.index);

        return true;
    }

    bool NullRenderDevice::IsTextureValid(
        TextureHandle handle
    ) const noexcept
    {
        return m_initialized && IsTextureHandleValid(handle);
    }

    std::optional<TextureDesc> NullRenderDevice::GetTextureDesc(
        TextureHandle handle
    ) const noexcept
    {
        if (!m_initialized || !IsTextureHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_textures[handle.index].desc;
    }

}
