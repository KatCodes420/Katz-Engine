#include <Katz/Render/VulkanRenderDevice.hpp>

#include <array>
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
        m_renderTargets.Shutdown();
        m_textures.Shutdown();
        m_shaders.Shutdown();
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
            m_shaders.IsInitialized() &&
            m_textures.IsInitialized() &&
            m_renderTargets.IsInitialized();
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

        return RecordCommandCount(error);
    }

    bool VulkanRenderDevice::Draw(
        std::uint32_t,
        std::uint32_t,
        std::uint32_t,
        std::uint32_t,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !m_frameActive)
        {
            error = "Draw requires an initialized device and active frame.";
            return false;
        }

        error = "Draw is unavailable until Vulkan graphics pipeline and render-target support is integrated.";
        return false;
    }

    bool VulkanRenderDevice::DrawIndexed(
        std::uint32_t,
        std::uint32_t,
        std::uint32_t,
        std::int32_t,
        std::uint32_t,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized() || !m_frameActive)
        {
            error = "DrawIndexed requires an initialized device and active frame.";
            return false;
        }

        error = "DrawIndexed is unavailable until Vulkan graphics pipeline and render-target support is integrated.";
        return false;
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

    bool VulkanRenderDevice::BindRenderTarget(RenderTargetHandle, std::string& error)
    {
        return Unsupported(error, "BindRenderTarget");
    }

    bool VulkanRenderDevice::SetViewport(const RenderViewport&, std::string& error)
    {
        return Unsupported(error, "SetViewport");
    }

    bool VulkanRenderDevice::SetScissor(const ScissorRect&, std::string& error)
    {
        return Unsupported(error, "SetScissor");
    }

    bool VulkanRenderDevice::ClearColor(const ClearColorValue&, std::string& error)
    {
        return Unsupported(error, "ClearColor");
    }

    bool VulkanRenderDevice::ClearDepth(float, std::string& error)
    {
        return Unsupported(error, "ClearDepth");
    }

    DescriptorSetLayoutCreateResult VulkanRenderDevice::CreateDescriptorSetLayout(const DescriptorSetLayoutDesc&)
    {
        return UnsupportedCreate<DescriptorSetLayoutCreateResult>("CreateDescriptorSetLayout");
    }

    bool VulkanRenderDevice::DestroyDescriptorSetLayout(DescriptorSetLayoutHandle, std::string& error)
    {
        return Unsupported(error, "DestroyDescriptorSetLayout");
    }

    bool VulkanRenderDevice::IsDescriptorSetLayoutValid(DescriptorSetLayoutHandle) const noexcept
    {
        return false;
    }

    std::optional<DescriptorSetLayoutDesc> VulkanRenderDevice::GetDescriptorSetLayoutDesc(DescriptorSetLayoutHandle) const
    {
        return std::nullopt;
    }

    DescriptorSetCreateResult VulkanRenderDevice::CreateDescriptorSet(DescriptorSetLayoutHandle)
    {
        return UnsupportedCreate<DescriptorSetCreateResult>("CreateDescriptorSet");
    }

    bool VulkanRenderDevice::DestroyDescriptorSet(DescriptorSetHandle, std::string& error)
    {
        return Unsupported(error, "DestroyDescriptorSet");
    }

    bool VulkanRenderDevice::IsDescriptorSetValid(DescriptorSetHandle) const noexcept
    {
        return false;
    }

    bool VulkanRenderDevice::IsDescriptorSetComplete(DescriptorSetHandle) const noexcept
    {
        return false;
    }

    std::optional<DescriptorSetLayoutHandle> VulkanRenderDevice::GetDescriptorSetLayout(DescriptorSetHandle) const noexcept
    {
        return std::nullopt;
    }

    bool VulkanRenderDevice::WriteDescriptorBuffer(DescriptorSetHandle, std::uint32_t, std::uint32_t, BufferHandle, std::uint64_t, std::uint64_t, std::string& error)
    {
        return Unsupported(error, "WriteDescriptorBuffer");
    }

    bool VulkanRenderDevice::WriteDescriptorTexture(DescriptorSetHandle, std::uint32_t, std::uint32_t, TextureHandle, std::string& error)
    {
        return Unsupported(error, "WriteDescriptorTexture");
    }

    bool VulkanRenderDevice::WriteDescriptorSampler(DescriptorSetHandle, std::uint32_t, std::uint32_t, SamplerHandle, std::string& error)
    {
        return Unsupported(error, "WriteDescriptorSampler");
    }

    bool VulkanRenderDevice::BindDescriptorSet(std::uint32_t, DescriptorSetHandle, std::string& error)
    {
        return Unsupported(error, "BindDescriptorSet");
    }

    GraphicsPipelineCreateResult VulkanRenderDevice::CreateGraphicsPipeline(const GraphicsPipelineDesc&)
    {
        return UnsupportedCreate<GraphicsPipelineCreateResult>("CreateGraphicsPipeline");
    }

    bool VulkanRenderDevice::DestroyGraphicsPipeline(GraphicsPipelineHandle, std::string& error)
    {
        return Unsupported(error, "DestroyGraphicsPipeline");
    }

    bool VulkanRenderDevice::IsGraphicsPipelineValid(GraphicsPipelineHandle) const noexcept
    {
        return false;
    }

    std::optional<GraphicsPipelineDesc> VulkanRenderDevice::GetGraphicsPipelineDesc(GraphicsPipelineHandle) const
    {
        return std::nullopt;
    }

    bool VulkanRenderDevice::BindGraphicsPipeline(GraphicsPipelineHandle, std::string& error)
    {
        return Unsupported(error, "BindGraphicsPipeline");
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

    SamplerCreateResult VulkanRenderDevice::CreateSampler(const SamplerDesc&)
    {
        return UnsupportedCreate<SamplerCreateResult>("CreateSampler");
    }

    bool VulkanRenderDevice::DestroySampler(SamplerHandle, std::string& error)
    {
        return Unsupported(error, "DestroySampler");
    }

    bool VulkanRenderDevice::IsSamplerValid(SamplerHandle) const noexcept
    {
        return false;
    }

    std::optional<SamplerDesc> VulkanRenderDevice::GetSamplerDesc(SamplerHandle) const noexcept
    {
        return std::nullopt;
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
