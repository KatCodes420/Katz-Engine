#include <Katz/Render/NullRenderDevice.hpp>

#include <algorithm>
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

        RecordedCommand command;
        command.type = RecordedCommandType::BindGraphicsPipeline;
        command.pipeline = handle;

        if (!RecordCommand(command, error))
        {
            return false;
        }

        m_boundGraphicsPipeline = handle;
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
    ) const noexcept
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
