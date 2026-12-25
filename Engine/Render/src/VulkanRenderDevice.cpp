#include <Katz/Render/VulkanRenderDevice.hpp>

#include <array>
#include <vector>
#include <exception>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <string>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] std::string UnsupportedMessage(const char* operation)
        {
            return std::string("VulkanRenderDevice::") + operation +
                " is not implemented in the current Vulkan backend milestone.";
        }

        bool Unsupported(std::string& error, const char* operation)
        {
            error = UnsupportedMessage(operation);
            return false;
        }

        template<typename Result>
        [[nodiscard]] Result UnsupportedCreate(const char* operation)
        {
            return {{}, UnsupportedMessage(operation)};
        }

        std::uint64_t GetIndexTypeSize(IndexType type) noexcept
        {
            switch (type)
            {
            case IndexType::UInt16:
                return sizeof(std::uint16_t);
            case IndexType::UInt32:
                return sizeof(std::uint32_t);
            }

            return 0U;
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

            const std::uint64_t lastVertexOffset = vertexCount - 1U;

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

            return lastVertex <= remainingBytes / layout.strideBytes;
        }

    }

    VulkanRenderDevice::~VulkanRenderDevice()
    {
        Shutdown();
    }

    bool VulkanRenderDevice::Initialize(
        const RenderDeviceDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (m_initialized)
        {
            error = "Vulkan render device is already initialized.";
            return false;
        }

        if (desc.applicationName.empty())
        {
            error = "Vulkan render device application name cannot be empty.";
            return false;
        }

        VulkanContextDesc contextDesc{};
        contextDesc.applicationName = desc.applicationName;
        contextDesc.engineName = "Katz Engine";

        if (!m_context.Initialize(contextDesc, error))
        {
            Shutdown();
            return false;
        }

        if (!m_commandPool.Initialize(
            m_context,
            VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_commandPool.AllocatePrimary(1U, m_commandBuffers, error))
        {
            Shutdown();
            return false;
        }

        if (!m_frameFence.Initialize(m_context, true, error))
        {
            Shutdown();
            return false;
        }

        if (!m_buffers.Initialize(
            m_context,
            desc.maximumBufferBytes,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_samplers.Initialize(
            m_context,
            desc.maximumSamplerCount,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_shaders.Initialize(
            m_context,
            desc.maximumShaderBytes,
            desc.maximumShaderCount,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_textures.Initialize(
            m_context,
            desc.maximumTextureBytes,
            desc.maximumTextureDimension2D,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_renderTargets.Initialize(
            m_context,
            m_textures,
            desc.maximumRenderTargetCount,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_descriptors.Initialize(
            m_context,
            m_buffers,
            m_textures,
            m_samplers,
            desc.maximumDescriptorSetLayoutCount,
            desc.maximumDescriptorSetCount,
            desc.maximumDescriptorBindingsPerSet,
            desc.maximumDescriptorElementsPerSet,
            error
        ))
        {
            Shutdown();
            return false;
        }

        if (!m_graphicsPipelines.Initialize(
            m_context,
            m_shaders,
            m_renderTargets,
            m_descriptors,
            desc.maximumGraphicsPipelineCount,
            error
        ))
        {
            Shutdown();
            return false;
        }

        m_desc = desc;
        m_frameIndex = 0U;
        m_recordingStats = {};
        m_lastFrameStats = {};
        m_frameActive = false;
        m_submissionPending = false;
        m_initialized = true;

        return true;
    }

    void VulkanRenderDevice::Shutdown()
    {
        // Complete any previously submitted work before releasing resources.
        if (m_context.IsInitialized())
        {
            std::string ignoredError;
            (void)m_context.WaitGraphicsQueueIdle(ignoredError);
        }

        m_frameActive = false;
        m_submissionPending = false;

        // Command buffers must be released before buffers they reference.
        m_commandPool.Shutdown();
        m_commandBuffers.clear();

        m_frameFence.Shutdown();
        m_graphicsPipelines.Shutdown();
        m_renderTargets.Shutdown();
        m_descriptors.Shutdown();
        m_textures.Shutdown();
        m_shaders.Shutdown();
        m_samplers.Shutdown();
        m_buffers.Shutdown();
        m_context.Shutdown();

        m_desc = {};
        m_frameIndex = 0U;
        m_recordingStats = {};
        m_lastFrameStats = {};
        m_initialized = false;
    }

    bool VulkanRenderDevice::IsInitialized() const noexcept
    {
        return m_initialized &&
            m_context.IsInitialized() &&
            m_commandPool.IsInitialized() &&
            m_frameFence.IsInitialized() &&
            m_buffers.IsInitialized() &&
            m_samplers.IsInitialized() &&
            m_shaders.IsInitialized() &&
            m_textures.IsInitialized() &&
            m_renderTargets.IsInitialized() &&
            m_descriptors.IsInitialized() &&
            m_graphicsPipelines.IsInitialized();
    }

    RenderBackend VulkanRenderDevice::GetBackend() const noexcept
    {
        return RenderBackend::Vulkan;
    }

    bool VulkanRenderDevice::BeginFrame(std::string& error)
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot begin a frame before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive)
        {
            error = "A Vulkan render frame is already active.";
            return false;
        }

        if (m_frameIndex == std::numeric_limits<std::uint64_t>::max())
        {
            error = "Vulkan render frame index capacity exhausted.";
            return false;
        }

        // EndFrame normally waits synchronously. Recover safely if a previous
        // fence wait reported an error while submitted work was still pending.
        if (m_submissionPending)
        {
            if (!m_frameFence.Wait(
                std::numeric_limits<std::uint64_t>::max(),
                error
            ))
            {
                return false;
            }

            m_submissionPending = false;
        }

        if (!m_commandPool.Reset(0U, error))
        {
            return false;
        }

        if (m_commandBuffers.size() != 1U)
        {
            error = "Vulkan render device does not own exactly one frame command buffer.";
            return false;
        }

        if (!m_commandPool.Begin(
            m_commandBuffers.front(),
            0U,
            error
        ))
        {
            return false;
        }

        m_recordingStats = {};
        ResetRenderState();
        m_frameActive = true;
        ++m_frameIndex;

        return true;
    }

    bool VulkanRenderDevice::EndFrame(std::string& error)
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot end a frame before Vulkan device initialization.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "No Vulkan render frame is currently active.";
            return false;
        }

        if (m_renderPassActive)
        {
            vkCmdEndRenderPass(m_commandBuffers.front());
            m_renderPassActive = false;
        }

        if (!m_commandPool.End(m_commandBuffers.front(), error))
        {
            return false;
        }

        if (!m_frameFence.Reset(error))
        {
            std::string resetError;
            if (!m_commandPool.Reset(0U, resetError))
            {
                error += " Command-pool recovery also failed: " + resetError;
            }

            m_frameActive = false;
            m_recordingStats = {};
            ResetRenderState();
            return false;
        }

        const std::array<VkCommandBuffer, 1U> commandBuffers{
            m_commandBuffers.front()
        };

        if (!m_context.Submit(
            commandBuffers,
            std::span<const VkSemaphore>{},
            std::span<const VkPipelineStageFlags>{},
            std::span<const VkSemaphore>{},
            m_frameFence.GetHandle(),
            error
        ))
        {
            const std::string submitError = error;

            // A failed submission did not place work behind this fence.
            // Recreate it signaled so a later frame can start normally.
            m_frameFence.Shutdown();

            std::string recoveryError;
            const bool fenceRecovered =
                m_frameFence.Initialize(m_context, true, recoveryError);

            std::string resetError;
            const bool poolRecovered =
                m_commandPool.Reset(0U, resetError);

            m_frameActive = false;
            m_recordingStats = {};
            ResetRenderState();

            error = submitError;

            if (!fenceRecovered)
            {
                error += " Fence recovery failed: " + recoveryError;
            }

            if (!poolRecovered)
            {
                error += " Command-pool recovery failed: " + resetError;
            }

            return false;
        }

        m_frameActive = false;
        m_submissionPending = true;
        ResetRenderState();

        if (!m_frameFence.Wait(
            std::numeric_limits<std::uint64_t>::max(),
            error
        ))
        {
            // Keep m_submissionPending set. The next BeginFrame or Shutdown
            // will wait for queue completion before reusing or releasing data.
            return false;
        }

        m_submissionPending = false;
        m_lastFrameStats = m_recordingStats;
        m_recordingStats = {};

        return true;
    }

    bool VulkanRenderDevice::AbortFrame(std::string& error)
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot abort a frame before Vulkan device initialization.";
            return false;
        }

        if (m_submissionPending)
        {
            if (!m_frameFence.Wait(
                std::numeric_limits<std::uint64_t>::max(),
                error
            ))
            {
                return false;
            }

            m_submissionPending = false;
        }

        // Idempotent, matching the Null backend contract.
        if (!m_frameActive)
        {
            return true;
        }

        if (!m_commandPool.Reset(0U, error))
        {
            return false;
        }

        m_frameActive = false;
        m_recordingStats = {};
        ResetRenderState();

        return true;
    }

    std::uint64_t VulkanRenderDevice::FrameIndex() const noexcept
    {
        return m_frameIndex;
    }

    RenderFrameStats VulkanRenderDevice::GetLastFrameStats() const noexcept
    {
        return m_lastFrameStats;
    }

    bool VulkanRenderDevice::RecordCommandCount(std::string& error)
    {
        if (!m_frameActive)
        {
            error = "Vulkan commands can only be recorded inside an active frame.";
            return false;
        }

        if (m_recordingStats.commandCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Vulkan frame command counter capacity exhausted.";
            return false;
        }

        ++m_recordingStats.commandCount;
        return true;
    }

    bool VulkanRenderDevice::AreDescriptorSetsBoundForPipeline() const
    {
        if (!m_graphicsPipelines.IsGraphicsPipelineValid(
            m_boundGraphicsPipeline
        ))
        {
            return false;
        }

        const auto pipelineDesc =
            m_graphicsPipelines.GetGraphicsPipelineDesc(m_boundGraphicsPipeline);

        if (!pipelineDesc.has_value() ||
            m_boundDescriptorSets.size() != pipelineDesc->descriptorSetLayouts.size())
        {
            return false;
        }

        for (std::size_t index = 0U;
             index < pipelineDesc->descriptorSetLayouts.size();
             ++index)
        {
            const DescriptorSetHandle set = m_boundDescriptorSets[index];

            if (!m_descriptors.IsDescriptorSetValid(set) ||
                !m_descriptors.IsDescriptorSetComplete(set))
            {
                return false;
            }

            const auto actualLayout = m_descriptors.GetDescriptorSetLayout(set);

            if (!actualLayout.has_value() ||
                *actualLayout != pipelineDesc->descriptorSetLayouts[index])
            {
                return false;
            }
        }

        return true;
    }

    void VulkanRenderDevice::ResetRenderState() noexcept
    {
        m_boundRenderTarget = {};
        m_boundGraphicsPipeline = {};
        m_boundDescriptorSets.clear();

        m_boundVertexBuffer = {};
        m_boundVertexBufferOffset = 0U;

        m_boundIndexBuffer = {};
        m_boundIndexBufferOffset = 0U;
        m_boundIndexType = IndexType::UInt16;

        m_renderPassActive = false;
    }

    bool VulkanRenderDevice::BindVertexBuffer(
        BufferHandle handle,
        std::uint64_t offset,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !m_frameActive)
        {
            error = "Vertex buffer binding requires an initialized device and active frame.";
            return false;
        }

        if (m_recordingStats.commandCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Vulkan frame command counter capacity exhausted.";
            return false;
        }

        const VulkanBuffer* buffer = m_buffers.GetNativeBuffer(handle);

        if (buffer == nullptr)
        {
            error = "Invalid or stale Vulkan vertex buffer handle.";
            return false;
        }

        if (!m_commandPool.BindVertexBuffer(
            m_commandBuffers.front(),
            *buffer,
            static_cast<VkDeviceSize>(offset),
            error
        ))
        {
            return false;
        }

        m_boundVertexBuffer = handle;
        m_boundVertexBufferOffset = offset;

        return RecordCommandCount(error);
    }

    bool VulkanRenderDevice::BindIndexBuffer(
        BufferHandle handle,
        std::uint64_t offset,
        IndexType indexType,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !m_frameActive)
        {
            error = "Index buffer binding requires an initialized device and active frame.";
            return false;
        }

        if (m_recordingStats.commandCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Vulkan frame command counter capacity exhausted.";
            return false;
        }

        const VulkanBuffer* buffer = m_buffers.GetNativeBuffer(handle);

        if (buffer == nullptr)
        {
            error = "Invalid or stale Vulkan index buffer handle.";
            return false;
        }

        if (!m_commandPool.BindIndexBuffer(
            m_commandBuffers.front(),
            *buffer,
            static_cast<VkDeviceSize>(offset),
            indexType,
            error
        ))
        {
            return false;
        }

        m_boundIndexBuffer = handle;
        m_boundIndexBufferOffset = offset;
        m_boundIndexType = indexType;

        return RecordCommandCount(error);
    }

    bool VulkanRenderDevice::Draw(
        std::uint32_t vertexCount,
        std::uint32_t instanceCount,
        std::uint32_t firstVertex,
        std::uint32_t firstInstance,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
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

        if (!m_graphicsPipelines.IsGraphicsPipelineValid(
            m_boundGraphicsPipeline
        ))
        {
            error = "Draw requires a valid bound graphics pipeline.";
            return false;
        }

        if (!m_renderPassActive ||
            !m_renderTargets.IsRenderTargetValid(m_boundRenderTarget))
        {
            error = "Draw requires a bound render target, viewport and scissor.";
            return false;
        }

        const std::optional<GraphicsPipelineDesc> pipelineDesc =
            m_graphicsPipelines.GetGraphicsPipelineDesc(
                m_boundGraphicsPipeline
            );

        if (!pipelineDesc.has_value())
        {
            error = "Failed to retrieve the bound graphics pipeline description.";
            return false;
        }

        if (!AreDescriptorSetsBoundForPipeline())
        {
            error = "Draw requires all pipeline descriptor sets to be bound and complete.";
            return false;
        }

        const std::optional<RenderTargetDesc> targetDesc =
            m_renderTargets.GetRenderTargetDesc(m_boundRenderTarget);

        if (!targetDesc.has_value())
        {
            error = "Failed to retrieve the bound render target description.";
            return false;
        }

        if ((pipelineDesc->depthState.testEnable ||
             pipelineDesc->depthState.writeEnable) &&
            !targetDesc->depthAttachment.IsValid())
        {
            error = "Depth-enabled pipeline requires a depth attachment.";
            return false;
        }

        if (!m_buffers.IsBufferValid(m_boundVertexBuffer))
        {
            error = "Draw requires a valid bound vertex buffer.";
            return false;
        }

        const std::optional<BufferDesc> vertexBufferDesc =
            m_buffers.GetBufferDesc(m_boundVertexBuffer);

        if (!vertexBufferDesc.has_value() ||
            vertexBufferDesc->usage != BufferUsage::Vertex ||
            m_boundVertexBufferOffset >= vertexBufferDesc->sizeBytes)
        {
            error = "Bound vertex buffer state is invalid.";
            return false;
        }

        if (!IsVertexFetchRangeValid(
            pipelineDesc->vertexInput,
            vertexBufferDesc->sizeBytes,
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

        if (m_recordingStats.commandCount ==
                std::numeric_limits<std::uint64_t>::max() ||
            m_recordingStats.drawCallCount ==
                std::numeric_limits<std::uint64_t>::max())
        {
            error = "Draw frame statistics counter exhausted.";
            return false;
        }

        if (!m_commandPool.Draw(
            m_commandBuffers.front(),
            vertexCount,
            instanceCount,
            firstVertex,
            firstInstance,
            error
        ))
        {
            return false;
        }

        ++m_recordingStats.commandCount;
        ++m_recordingStats.drawCallCount;

        return true;
    }

    bool VulkanRenderDevice::DrawIndexed(
        std::uint32_t indexCount,
        std::uint32_t instanceCount,
        std::uint32_t firstIndex,
        std::int32_t vertexOffset,
        std::uint32_t firstInstance,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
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

        if (!m_graphicsPipelines.IsGraphicsPipelineValid(
            m_boundGraphicsPipeline
        ))
        {
            error = "Indexed draw requires a valid bound graphics pipeline.";
            return false;
        }

        if (!m_renderPassActive ||
            !m_renderTargets.IsRenderTargetValid(m_boundRenderTarget))
        {
            error = "Indexed draw requires a bound render target, viewport and scissor.";
            return false;
        }

        const std::optional<GraphicsPipelineDesc> pipelineDesc =
            m_graphicsPipelines.GetGraphicsPipelineDesc(
                m_boundGraphicsPipeline
            );

        if (!pipelineDesc.has_value())
        {
            error = "Failed to retrieve the bound graphics pipeline description.";
            return false;
        }

        if (!AreDescriptorSetsBoundForPipeline())
        {
            error = "Draw requires all pipeline descriptor sets to be bound and complete.";
            return false;
        }

        const std::optional<RenderTargetDesc> targetDesc =
            m_renderTargets.GetRenderTargetDesc(m_boundRenderTarget);

        if (!targetDesc.has_value())
        {
            error = "Failed to retrieve the bound render target description.";
            return false;
        }

        if ((pipelineDesc->depthState.testEnable ||
             pipelineDesc->depthState.writeEnable) &&
            !targetDesc->depthAttachment.IsValid())
        {
            error = "Depth-enabled pipeline requires a depth attachment.";
            return false;
        }

        if (!m_buffers.IsBufferValid(m_boundVertexBuffer))
        {
            error = "Indexed draw requires a valid bound vertex buffer.";
            return false;
        }

        if (!m_buffers.IsBufferValid(m_boundIndexBuffer))
        {
            error = "Indexed draw requires a valid bound index buffer.";
            return false;
        }

        const std::optional<BufferDesc> vertexBufferDesc =
            m_buffers.GetBufferDesc(m_boundVertexBuffer);

        const std::optional<BufferDesc> indexBufferDesc =
            m_buffers.GetBufferDesc(m_boundIndexBuffer);

        if (!vertexBufferDesc.has_value() ||
            !indexBufferDesc.has_value() ||
            vertexBufferDesc->usage != BufferUsage::Vertex ||
            m_boundVertexBufferOffset >= vertexBufferDesc->sizeBytes)
        {
            error = "Bound vertex buffer state is invalid.";
            return false;
        }

        if (indexBufferDesc->usage != BufferUsage::Index)
        {
            error = "Bound index buffer state is invalid.";
            return false;
        }

        const std::uint64_t indexSize =
            GetIndexTypeSize(m_boundIndexType);

        if (indexSize == 0U ||
            m_boundIndexBufferOffset >= indexBufferDesc->sizeBytes ||
            m_boundIndexBufferOffset % indexSize != 0U)
        {
            error = "Bound index type or offset is invalid.";
            return false;
        }

        const std::uint64_t availableBytes =
            indexBufferDesc->sizeBytes - m_boundIndexBufferOffset;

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

        // Match the Null backend: when attributes are present, validate the
        // actual effective vertex indices, including signed vertexOffset.
        if (!pipelineDesc->vertexInput.attributes.empty())
        {
            const std::uint64_t indexDataSize64 =
                static_cast<std::uint64_t>(indexCount) * indexSize;

            if (indexDataSize64 >
                static_cast<std::uint64_t>(
                    std::numeric_limits<std::size_t>::max()
                ))
            {
                error = "Indexed draw index data exceeds host addressable memory.";
                return false;
            }

            std::vector<std::byte> indexData;

            try
            {
                indexData.resize(
                    static_cast<std::size_t>(indexDataSize64)
                );
            }
            catch (const std::exception& exception)
            {
                error = std::string("Indexed draw index inspection allocation failed: ") +
                    exception.what();
                return false;
            }

            VulkanBuffer* indexBuffer =
                m_buffers.GetNativeBuffer(m_boundIndexBuffer);

            if (indexBuffer == nullptr ||
                !indexBuffer->Read(
                    m_boundIndexBufferOffset + firstIndexBytes,
                    std::span<std::byte>(
                        indexData.data(),
                        indexData.size()
                    ),
                    error
                ))
            {
                if (error.empty())
                {
                    error = "Failed to read the bound index buffer.";
                }

                return false;
            }

            std::uint64_t maximumVertexIndex = 0U;

            for (std::uint32_t i = 0U; i < indexCount; ++i)
            {
                const std::size_t byteOffset =
                    static_cast<std::size_t>(i) *
                    static_cast<std::size_t>(indexSize);

                std::uint32_t rawIndex = 0U;

                if (m_boundIndexType == IndexType::UInt16)
                {
                    std::uint16_t value = 0U;
                    std::memcpy(
                        &value,
                        indexData.data() + byteOffset,
                        sizeof(value)
                    );
                    rawIndex = value;
                }
                else
                {
                    std::memcpy(
                        &rawIndex,
                        indexData.data() + byteOffset,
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
                pipelineDesc->vertexInput,
                vertexBufferDesc->sizeBytes,
                m_boundVertexBufferOffset,
                maximumVertexIndex,
                1U
            ))
            {
                error = "Indexed draw exceeds the bound vertex buffer's attribute range.";
                return false;
            }
        }

        if (m_recordingStats.commandCount ==
                std::numeric_limits<std::uint64_t>::max() ||
            m_recordingStats.drawCallCount ==
                std::numeric_limits<std::uint64_t>::max() ||
            m_recordingStats.indexedDrawCallCount ==
                std::numeric_limits<std::uint64_t>::max())
        {
            error = "Indexed draw frame statistics counter exhausted.";
            return false;
        }

        if (!m_commandPool.DrawIndexed(
            m_commandBuffers.front(),
            indexCount,
            instanceCount,
            firstIndex,
            vertexOffset,
            firstInstance,
            error
        ))
        {
            return false;
        }

        ++m_recordingStats.commandCount;
        ++m_recordingStats.drawCallCount;
        ++m_recordingStats.indexedDrawCallCount;

        return true;
    }

    BufferCreateResult VulkanRenderDevice::CreateBuffer(
        const BufferDesc& desc,
        std::span<const std::byte> initialData
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Cannot create a buffer before Vulkan device initialization."};
        }

        return m_buffers.CreateBuffer(desc, initialData);
    }

    bool VulkanRenderDevice::WriteBuffer(
        BufferHandle handle,
        std::uint64_t offset,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot write a buffer before Vulkan device initialization.";
            return false;
        }

        if (m_submissionPending)
        {
            error = "Cannot update Vulkan buffer memory while a frame is pending.";
            return false;
        }

        return m_buffers.WriteBuffer(handle, offset, data, error);
    }

    bool VulkanRenderDevice::DestroyBuffer(
        BufferHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a buffer before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Cannot destroy a buffer while a frame may reference it.";
            return false;
        }

        return m_buffers.DestroyBuffer(handle, error);
    }

    bool VulkanRenderDevice::IsBufferValid(
        BufferHandle handle
    ) const noexcept
    {
        return IsInitialized() && m_buffers.IsBufferValid(handle);
    }

    std::optional<BufferDesc> VulkanRenderDevice::GetBufferDesc(
        BufferHandle handle
    ) const noexcept
    {
        if (!IsInitialized())
        {
            return std::nullopt;
        }

        return m_buffers.GetBufferDesc(handle);
    }

    RenderTargetCreateResult VulkanRenderDevice::CreateRenderTarget(
        const RenderTargetDesc& desc
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Cannot create a render target before Vulkan device initialization."};
        }

        if (m_frameActive || m_submissionPending)
        {
            return {{}, "Cannot create a render target while a frame is active or pending."};
        }

        return m_renderTargets.CreateRenderTarget(desc);
    }

    bool VulkanRenderDevice::DestroyRenderTarget(
        RenderTargetHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a render target before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Cannot destroy a render target while a frame is active or pending.";
            return false;
        }

        if (!m_renderTargets.IsRenderTargetValid(handle))
        {
            error = "Invalid or stale render target handle.";
            return false;
        }

        m_graphicsPipelines.ReleaseRenderTarget(handle);
        return m_renderTargets.DestroyRenderTarget(handle, error);
    }

    bool VulkanRenderDevice::IsRenderTargetValid(
        RenderTargetHandle handle
    ) const noexcept
    {
        return IsInitialized() &&
            m_renderTargets.IsRenderTargetValid(handle);
    }

    std::optional<RenderTargetDesc>
    VulkanRenderDevice::GetRenderTargetDesc(
        RenderTargetHandle handle
    ) const noexcept
    {
        if (!IsInitialized())
        {
            return std::nullopt;
        }

        return m_renderTargets.GetRenderTargetDesc(handle);
    }

    bool VulkanRenderDevice::BindRenderTarget(
        RenderTargetHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Render target binding requires an active frame.";
            return false;
        }

        if (!m_renderTargets.IsRenderTargetValid(handle))
        {
            error = "Invalid or stale render target handle.";
            return false;
        }

        const std::optional<RenderTargetDesc> targetDesc =
            m_renderTargets.GetRenderTargetDesc(handle);

        VulkanFramebuffer* framebuffer =
            m_renderTargets.GetNativeFramebuffer(handle);

        VulkanRenderPass* renderPass =
            m_renderTargets.GetNativeRenderPass(handle);

        if (!targetDesc.has_value() ||
            framebuffer == nullptr ||
            renderPass == nullptr ||
            !framebuffer->IsInitialized() ||
            !renderPass->IsInitialized())
        {
            error = "Render target Vulkan resources are no longer valid.";
            return false;
        }

        VulkanImage* colorImage =
            m_textures.GetNativeImage(targetDesc->colorAttachment);

        if (colorImage == nullptr ||
            !colorImage->IsInitialized() ||
            !colorImage->IsCompatibleWith(m_context))
        {
            error = "Render target color attachment is no longer valid.";
            return false;
        }

        if (targetDesc->depthAttachment.IsValid())
        {
            const VulkanImage* depthImage =
                m_textures.GetNativeImage(targetDesc->depthAttachment);

            if (depthImage == nullptr ||
                !depthImage->IsInitialized() ||
                !depthImage->IsCompatibleWith(m_context))
            {
                error = "Render target depth attachment is no longer valid.";
                return false;
            }
        }

        VkPipeline pipelineToBind = VK_NULL_HANDLE;
        VkPipelineLayout pipelineLayoutToBind = VK_NULL_HANDLE;

        if (m_boundGraphicsPipeline.IsValid())
        {
            if (!m_graphicsPipelines.IsGraphicsPipelineValid(
                m_boundGraphicsPipeline
            ))
            {
                error = "The bound graphics pipeline is no longer valid.";
                return false;
            }

            const auto pipelineDesc =
                m_graphicsPipelines.GetGraphicsPipelineDesc(m_boundGraphicsPipeline);

            if (!pipelineDesc.has_value() ||
                m_boundDescriptorSets.size() != pipelineDesc->descriptorSetLayouts.size())
            {
                error = "Bound descriptor-set state does not match the graphics pipeline.";
                return false;
            }

            pipelineToBind = m_graphicsPipelines.GetNativePipeline(
                m_boundGraphicsPipeline,
                handle,
                error
            );

            if (pipelineToBind == VK_NULL_HANDLE)
            {
                return false;
            }

            pipelineLayoutToBind = m_graphicsPipelines.GetNativePipelineLayout(
                m_boundGraphicsPipeline,
                handle,
                error
            );

            if (pipelineLayoutToBind == VK_NULL_HANDLE)
            {
                return false;
            }

            // Validate retained bindings before ending the current render pass.
            // Empty slots are permitted until a draw is attempted.
            for (std::size_t index = 0U;
                 index < m_boundDescriptorSets.size();
                 ++index)
            {
                const DescriptorSetHandle setHandle = m_boundDescriptorSets[index];

                if (!setHandle.IsValid())
                {
                    continue;
                }

                if (!m_descriptors.IsDescriptorSetValid(setHandle) ||
                    !m_descriptors.IsDescriptorSetComplete(setHandle))
                {
                    error = "A retained descriptor set is no longer valid or complete.";
                    return false;
                }

                const auto setLayout =
                    m_descriptors.GetDescriptorSetLayout(setHandle);

                if (!setLayout.has_value() ||
                    *setLayout != pipelineDesc->descriptorSetLayouts[index])
                {
                    error = "A retained descriptor set is incompatible with the graphics pipeline.";
                    return false;
                }

                const VulkanDescriptorSet* nativeSet =
                    m_descriptors.GetNativeSet(setHandle);

                if (nativeSet == nullptr || !nativeSet->IsInitialized())
                {
                    error = "A retained descriptor set has no valid native Vulkan set.";
                    return false;
                }
            }
        }

        if (m_recordingStats.commandCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Vulkan frame command counter capacity exhausted.";
            return false;
        }

        const VkCommandBuffer commandBuffer = m_commandBuffers.front();

        // Finish the previous target before transitioning another attachment.
        if (m_renderPassActive)
        {
            vkCmdEndRenderPass(commandBuffer);
            m_renderPassActive = false;
        }

        // Every render pass exits with the color image shader-readable.
        // Transition it back to attachment layout before beginning the pass.
        if (!colorImage->RecordLayoutTransition(
            commandBuffer,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            error
        ))
        {
            return false;
        }

        const VkExtent2D extent = framebuffer->GetExtent();

        VkRenderPassBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        beginInfo.renderPass = renderPass->GetHandle();
        beginInfo.framebuffer = framebuffer->GetHandle();
        beginInfo.renderArea.offset = {0, 0};
        beginInfo.renderArea.extent = extent;
        beginInfo.clearValueCount = 0U;
        beginInfo.pClearValues = nullptr;

        vkCmdBeginRenderPass(
            commandBuffer,
            &beginInfo,
            VK_SUBPASS_CONTENTS_INLINE
        );

        m_renderPassActive = true;
        m_boundRenderTarget = handle;

        if (pipelineToBind != VK_NULL_HANDLE)
        {
            vkCmdBindPipeline(
                commandBuffer,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                pipelineToBind
            );

            // Pipeline layouts are target-variant-specific. Rebind every
            // retained descriptor set after binding the new native pipeline.
            for (std::size_t index = 0U;
                 index < m_boundDescriptorSets.size();
                 ++index)
            {
                const DescriptorSetHandle setHandle = m_boundDescriptorSets[index];

                if (!setHandle.IsValid())
                {
                    continue;
                }

                const VulkanDescriptorSet* nativeSet =
                    m_descriptors.GetNativeSet(setHandle);
                const VkDescriptorSet nativeHandle = nativeSet->GetHandle();

                vkCmdBindDescriptorSets(
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    pipelineLayoutToBind,
                    static_cast<std::uint32_t>(index),
                    1U,
                    &nativeHandle,
                    0U,
                    nullptr
                );
            }
        }

        // A newly bound target starts with a full-size viewport and scissor.
        const VkViewport viewport{
            0.0F,
            0.0F,
            static_cast<float>(extent.width),
            static_cast<float>(extent.height),
            0.0F,
            1.0F
        };

        const VkRect2D scissor{
            {0, 0},
            extent
        };

        vkCmdSetViewport(commandBuffer, 0U, 1U, &viewport);
        vkCmdSetScissor(commandBuffer, 0U, 1U, &scissor);

        ++m_recordingStats.commandCount;
        return true;
    }

    bool VulkanRenderDevice::SetViewport(
        const RenderViewport& viewport,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Viewport changes require an active frame.";
            return false;
        }

        if (!m_renderPassActive ||
            !m_renderTargets.IsRenderTargetValid(m_boundRenderTarget))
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

        const VkExtent2D extent =
            m_renderTargets.GetExtent(m_boundRenderTarget);

        const double right =
            static_cast<double>(viewport.x) + viewport.width;

        const double bottom =
            static_cast<double>(viewport.y) + viewport.height;

        if (right > extent.width || bottom > extent.height)
        {
            error = "Viewport exceeds render target dimensions.";
            return false;
        }

        if (!RecordCommandCount(error))
        {
            return false;
        }

        const VkViewport nativeViewport{
            viewport.x,
            viewport.y,
            viewport.width,
            viewport.height,
            viewport.minDepth,
            viewport.maxDepth
        };

        vkCmdSetViewport(
            m_commandBuffers.front(),
            0U,
            1U,
            &nativeViewport
        );

        return true;
    }

    bool VulkanRenderDevice::SetScissor(
        const ScissorRect& scissor,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Scissor changes require an active frame.";
            return false;
        }

        if (!m_renderPassActive ||
            !m_renderTargets.IsRenderTargetValid(m_boundRenderTarget))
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

        const VkExtent2D extent =
            m_renderTargets.GetExtent(m_boundRenderTarget);

        const std::uint64_t right =
            static_cast<std::uint64_t>(scissor.x) + scissor.width;

        const std::uint64_t bottom =
            static_cast<std::uint64_t>(scissor.y) + scissor.height;

        if (right > extent.width || bottom > extent.height)
        {
            error = "Scissor rectangle exceeds render target dimensions.";
            return false;
        }

        if (!RecordCommandCount(error))
        {
            return false;
        }

        const VkRect2D nativeScissor{
            {scissor.x, scissor.y},
            {scissor.width, scissor.height}
        };

        vkCmdSetScissor(
            m_commandBuffers.front(),
            0U,
            1U,
            &nativeScissor
        );

        return true;
    }

    bool VulkanRenderDevice::ClearColor(
        const ClearColorValue& color,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive || !m_renderPassActive ||
            !m_renderTargets.IsRenderTargetValid(m_boundRenderTarget))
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

        if (!RecordCommandCount(error))
        {
            return false;
        }

        VkClearAttachment attachment{};
        attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        attachment.colorAttachment = 0U;
        attachment.clearValue.color.float32[0] = color.r;
        attachment.clearValue.color.float32[1] = color.g;
        attachment.clearValue.color.float32[2] = color.b;
        attachment.clearValue.color.float32[3] = color.a;

        const VkExtent2D extent =
            m_renderTargets.GetExtent(m_boundRenderTarget);

        const VkClearRect clearRect{
            {{0, 0}, extent},
            0U,
            1U
        };

        vkCmdClearAttachments(
            m_commandBuffers.front(),
            1U,
            &attachment,
            1U,
            &clearRect
        );

        ++m_recordingStats.clearCallCount;
        return true;
    }

    bool VulkanRenderDevice::ClearDepth(
        float depth,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Render device is not initialized.";
            return false;
        }

        if (!m_frameActive || !m_renderPassActive ||
            !m_renderTargets.IsRenderTargetValid(m_boundRenderTarget))
        {
            error = "Depth clear requires an active frame and bound render target.";
            return false;
        }

        const std::optional<RenderTargetDesc> desc =
            m_renderTargets.GetRenderTargetDesc(m_boundRenderTarget);

        if (!desc.has_value() ||
            !desc->depthAttachment.IsValid() ||
            !m_textures.IsTextureValid(desc->depthAttachment))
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

        if (!RecordCommandCount(error))
        {
            return false;
        }

        VkClearAttachment attachment{};
        attachment.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        attachment.clearValue.depthStencil.depth = depth;
        attachment.clearValue.depthStencil.stencil = 0U;

        const VkExtent2D extent =
            m_renderTargets.GetExtent(m_boundRenderTarget);

        const VkClearRect clearRect{
            {{0, 0}, extent},
            0U,
            1U
        };

        vkCmdClearAttachments(
            m_commandBuffers.front(),
            1U,
            &attachment,
            1U,
            &clearRect
        );

        ++m_recordingStats.clearCallCount;
        return true;
    }

    DescriptorSetLayoutCreateResult VulkanRenderDevice::CreateDescriptorSetLayout(
        const DescriptorSetLayoutDesc& desc
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Cannot create a descriptor-set layout before Vulkan device initialization."};
        }

        return m_descriptors.CreateDescriptorSetLayout(desc);
    }

    bool VulkanRenderDevice::DestroyDescriptorSetLayout(
        DescriptorSetLayoutHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a descriptor-set layout before Vulkan device initialization.";
            return false;
        }

        return m_descriptors.DestroyDescriptorSetLayout(handle, error);
    }

    bool VulkanRenderDevice::IsDescriptorSetLayoutValid(
        DescriptorSetLayoutHandle handle
    ) const noexcept
    {
        return IsInitialized() &&
            m_descriptors.IsDescriptorSetLayoutValid(handle);
    }

    std::optional<DescriptorSetLayoutDesc>
    VulkanRenderDevice::GetDescriptorSetLayoutDesc(
        DescriptorSetLayoutHandle handle
    ) const
    {
        if (!IsInitialized())
        {
            return std::nullopt;
        }

        return m_descriptors.GetDescriptorSetLayoutDesc(handle);
    }

    DescriptorSetCreateResult VulkanRenderDevice::CreateDescriptorSet(
        DescriptorSetLayoutHandle layout
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Cannot create a descriptor set before Vulkan device initialization."};
        }

        return m_descriptors.CreateDescriptorSet(layout);
    }

    bool VulkanRenderDevice::DestroyDescriptorSet(
        DescriptorSetHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a descriptor set before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Cannot destroy descriptor sets while a frame is active or pending.";
            return false;
        }

        return m_descriptors.DestroyDescriptorSet(handle, error);
    }

    bool VulkanRenderDevice::IsDescriptorSetValid(
        DescriptorSetHandle handle
    ) const noexcept
    {
        return IsInitialized() && m_descriptors.IsDescriptorSetValid(handle);
    }

    bool VulkanRenderDevice::IsDescriptorSetComplete(
        DescriptorSetHandle handle
    ) const noexcept
    {
        return IsInitialized() && m_descriptors.IsDescriptorSetComplete(handle);
    }

    std::optional<DescriptorSetLayoutHandle>
    VulkanRenderDevice::GetDescriptorSetLayout(
        DescriptorSetHandle handle
    ) const noexcept
    {
        if (!IsInitialized())
        {
            return std::nullopt;
        }

        return m_descriptors.GetDescriptorSetLayout(handle);
    }

    bool VulkanRenderDevice::WriteDescriptorBuffer(
        DescriptorSetHandle set,
        std::uint32_t binding,
        std::uint32_t arrayElement,
        BufferHandle buffer,
        std::uint64_t offset,
        std::uint64_t range,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot write a descriptor before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Descriptor resources can only be updated outside an active or pending frame.";
            return false;
        }

        return m_descriptors.WriteDescriptorBuffer(
            set, binding, arrayElement, buffer, offset, range, error
        );
    }

    bool VulkanRenderDevice::WriteDescriptorTexture(
        DescriptorSetHandle set,
        std::uint32_t binding,
        std::uint32_t arrayElement,
        TextureHandle texture,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot write a descriptor before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Descriptor resources can only be updated outside an active or pending frame.";
            return false;
        }

        return m_descriptors.WriteDescriptorTexture(
            set, binding, arrayElement, texture, error
        );
    }

    bool VulkanRenderDevice::WriteDescriptorSampler(
        DescriptorSetHandle set,
        std::uint32_t binding,
        std::uint32_t arrayElement,
        SamplerHandle sampler,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot write a descriptor before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Descriptor resources can only be updated outside an active or pending frame.";
            return false;
        }

        return m_descriptors.WriteDescriptorSampler(
            set, binding, arrayElement, sampler, error
        );
    }

    bool VulkanRenderDevice::BindDescriptorSet(
        std::uint32_t setIndex,
        DescriptorSetHandle setHandle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !m_frameActive)
        {
            error = "Descriptor set binding requires an initialized device and active frame.";
            return false;
        }

        if (!m_graphicsPipelines.IsGraphicsPipelineValid(m_boundGraphicsPipeline))
        {
            error = "Descriptor set binding requires a bound graphics pipeline.";
            return false;
        }

        if (!m_descriptors.IsDescriptorSetValid(setHandle))
        {
            error = "Invalid or stale descriptor set handle.";
            return false;
        }

        const auto pipelineDesc =
            m_graphicsPipelines.GetGraphicsPipelineDesc(m_boundGraphicsPipeline);

        if (!pipelineDesc.has_value())
        {
            error = "Failed to retrieve the bound graphics pipeline description.";
            return false;
        }

        if (setIndex >= pipelineDesc->descriptorSetLayouts.size() ||
            setIndex >= m_boundDescriptorSets.size())
        {
            error = "Descriptor set index is not present in the pipeline layout.";
            return false;
        }

        const auto setLayout = m_descriptors.GetDescriptorSetLayout(setHandle);

        if (!setLayout.has_value() ||
            *setLayout != pipelineDesc->descriptorSetLayouts[setIndex])
        {
            error = "Descriptor set layout is incompatible with the pipeline.";
            return false;
        }

        if (!m_descriptors.IsDescriptorSetComplete(setHandle))
        {
            error = "Descriptor set contains uninitialized or invalid resources.";
            return false;
        }

        if (m_recordingStats.commandCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Vulkan frame command counter capacity exhausted.";
            return false;
        }

        // If a target is active, issue the native Vulkan binding now.
        // Otherwise retain the logical binding until a target is selected.
        if (m_renderPassActive)
        {
            const VkPipelineLayout nativeLayout =
                m_graphicsPipelines.GetNativePipelineLayout(
                    m_boundGraphicsPipeline,
                    m_boundRenderTarget,
                    error
                );

            if (nativeLayout == VK_NULL_HANDLE)
            {
                return false;
            }

            const VulkanDescriptorSet* nativeSet =
                m_descriptors.GetNativeSet(setHandle);

            if (nativeSet == nullptr || !nativeSet->IsInitialized())
            {
                error = "Descriptor set does not expose a valid native Vulkan set.";
                return false;
            }

            const VkDescriptorSet nativeHandle = nativeSet->GetHandle();

            vkCmdBindDescriptorSets(
                m_commandBuffers.front(),
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                nativeLayout,
                setIndex,
                1U,
                &nativeHandle,
                0U,
                nullptr
            );
        }

        m_boundDescriptorSets[setIndex] = setHandle;
        return RecordCommandCount(error);
    }

    GraphicsPipelineCreateResult VulkanRenderDevice::CreateGraphicsPipeline(
        const GraphicsPipelineDesc& desc
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Cannot create a graphics pipeline before Vulkan device initialization."};
        }

        return m_graphicsPipelines.CreateGraphicsPipeline(desc);
    }

    bool VulkanRenderDevice::DestroyGraphicsPipeline(
        GraphicsPipelineHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a graphics pipeline before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Cannot destroy a graphics pipeline while a frame is active or pending.";
            return false;
        }

        return m_graphicsPipelines.DestroyGraphicsPipeline(handle, error);
    }

    bool VulkanRenderDevice::IsGraphicsPipelineValid(
        GraphicsPipelineHandle handle
    ) const noexcept
    {
        return IsInitialized() &&
            m_graphicsPipelines.IsGraphicsPipelineValid(handle);
    }

    std::optional<GraphicsPipelineDesc>
    VulkanRenderDevice::GetGraphicsPipelineDesc(
        GraphicsPipelineHandle handle
    ) const
    {
        if (!IsInitialized())
        {
            return std::nullopt;
        }

        return m_graphicsPipelines.GetGraphicsPipelineDesc(handle);
    }

    bool VulkanRenderDevice::BindGraphicsPipeline(
        GraphicsPipelineHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot bind a graphics pipeline before Vulkan device initialization.";
            return false;
        }

        if (!m_frameActive)
        {
            error = "Graphics pipeline binding requires an active frame.";
            return false;
        }

        if (!m_graphicsPipelines.IsGraphicsPipelineValid(handle))
        {
            error = "Invalid or stale graphics pipeline handle.";
            return false;
        }

        if (m_recordingStats.commandCount ==
            std::numeric_limits<std::uint64_t>::max())
        {
            error = "Vulkan frame command counter capacity exhausted.";
            return false;
        }

        const auto pipelineDesc =
            m_graphicsPipelines.GetGraphicsPipelineDesc(handle);

        if (!pipelineDesc.has_value())
        {
            error = "Failed to retrieve graphics pipeline description.";
            return false;
        }

        std::vector<DescriptorSetHandle> newBoundSets;

        try
        {
            newBoundSets.resize(pipelineDesc->descriptorSetLayouts.size());
        }
        catch (const std::exception& exception)
        {
            error = std::string("Failed to prepare graphics pipeline descriptor state: ") +
                exception.what();
            return false;
        }

        // Binding may precede the render target. In that case the target bind
        // will lazily create and bind the compatible native variant.
        if (m_renderPassActive)
        {
            if (!m_renderTargets.IsRenderTargetValid(m_boundRenderTarget))
            {
                error = "Graphics pipeline binding requires a valid bound render target.";
                return false;
            }

            const VkPipeline pipeline = m_graphicsPipelines.GetNativePipeline(
                handle,
                m_boundRenderTarget,
                error
            );

            if (pipeline == VK_NULL_HANDLE)
            {
                return false;
            }

            vkCmdBindPipeline(
                m_commandBuffers.front(),
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                pipeline
            );
        }

        m_boundGraphicsPipeline = handle;
        m_boundDescriptorSets.swap(newBoundSets);

        return RecordCommandCount(error);
    }

    ShaderCreateResult VulkanRenderDevice::CreateShader(
        const ShaderDesc& desc,
        std::span<const std::byte> bytecode
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Cannot create a shader before Vulkan device initialization."};
        }

        return m_shaders.CreateShader(desc, bytecode);
    }

    bool VulkanRenderDevice::DestroyShader(
        ShaderHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a shader before Vulkan device initialization.";
            return false;
        }

        return m_shaders.DestroyShader(handle, error);
    }

    bool VulkanRenderDevice::IsShaderValid(
        ShaderHandle handle
    ) const noexcept
    {
        return IsInitialized() && m_shaders.IsShaderValid(handle);
    }

    std::optional<ShaderDesc> VulkanRenderDevice::GetShaderDesc(
        ShaderHandle handle
    ) const noexcept
    {
        if (!IsInitialized())
        {
            return std::nullopt;
        }

        return m_shaders.GetShaderDesc(handle);
    }

    SamplerCreateResult VulkanRenderDevice::CreateSampler(
        const SamplerDesc& desc
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Cannot create a sampler before Vulkan device initialization."};
        }

        return m_samplers.CreateSampler(desc);
    }

    bool VulkanRenderDevice::DestroySampler(
        SamplerHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a sampler before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Cannot destroy a sampler while a frame is active or pending.";
            return false;
        }

        return m_samplers.DestroySampler(handle, error);
    }

    bool VulkanRenderDevice::IsSamplerValid(
        SamplerHandle handle
    ) const noexcept
    {
        return IsInitialized() && m_samplers.IsSamplerValid(handle);
    }

    std::optional<SamplerDesc> VulkanRenderDevice::GetSamplerDesc(
        SamplerHandle handle
    ) const noexcept
    {
        if (!IsInitialized())
        {
            return std::nullopt;
        }

        return m_samplers.GetSamplerDesc(handle);
    }

    TextureCreateResult VulkanRenderDevice::CreateTexture(
        const TextureDesc& desc,
        std::span<const std::byte> initialData
    )
    {
        if (!IsInitialized())
        {
            return {{}, "Cannot create a texture before Vulkan device initialization."};
        }

        if (m_frameActive || m_submissionPending)
        {
            return {{}, "Cannot create a texture while a frame is active or pending."};
        }

        return m_textures.CreateTexture(desc, initialData);
    }

    bool VulkanRenderDevice::WriteTexture(
        TextureHandle handle,
        std::span<const std::byte> data,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot write a texture before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Cannot update a texture while a frame is active or pending.";
            return false;
        }

        return m_textures.WriteTexture(handle, data, error);
    }

    bool VulkanRenderDevice::ReadTexture(
        TextureHandle handle,
        std::span<std::byte> output,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot read a texture before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Cannot read a texture while a frame is active or pending.";
            return false;
        }

        return m_textures.ReadTexture(handle, output, error);
    }

    bool VulkanRenderDevice::DestroyTexture(
        TextureHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a texture before Vulkan device initialization.";
            return false;
        }

        if (m_frameActive || m_submissionPending)
        {
            error = "Cannot destroy a texture while a frame is active or pending.";
            return false;
        }

        return m_textures.DestroyTexture(handle, error);
    }

    bool VulkanRenderDevice::IsTextureValid(
        TextureHandle handle
    ) const noexcept
    {
        return IsInitialized() && m_textures.IsTextureValid(handle);
    }

    std::optional<TextureDesc> VulkanRenderDevice::GetTextureDesc(
        TextureHandle handle
    ) const noexcept
    {
        if (!IsInitialized())
        {
            return std::nullopt;
        }

        return m_textures.GetTextureDesc(handle);
    }

}
