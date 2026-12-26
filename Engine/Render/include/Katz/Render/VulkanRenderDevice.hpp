#pragma once

#include <Katz/Render/RenderDevice.hpp>
#include <Katz/Render/VulkanCommand.hpp>
#include <Katz/Render/VulkanBufferRegistry.hpp>
#include <Katz/Render/VulkanShaderRegistry.hpp>
#include <Katz/Render/VulkanTextureRegistry.hpp>
#include <Katz/Render/VulkanRenderTargetRegistry.hpp>
#include <Katz/Render/VulkanGraphicsPipelineRegistry.hpp>
#include <Katz/Render/VulkanContext.hpp>
#include <Katz/Render/VulkanSamplerRegistry.hpp>
#include <Katz/Render/VulkanDescriptorRegistry.hpp>
#include <Katz/Render/VulkanSwapchain.hpp>

#include <cstdint>
#include <limits>
#include <vector>

namespace Katz::Platform
{
    class Window;
}

namespace Katz::Render
{
    class VulkanRenderDevice final : public IRenderDevice
    {
    public:
        VulkanRenderDevice() = default;
        ~VulkanRenderDevice() override;

        VulkanRenderDevice(const VulkanRenderDevice&) = delete;
        VulkanRenderDevice& operator=(const VulkanRenderDevice&) = delete;

        bool Initialize(
            const RenderDeviceDesc& desc,
            std::string& error
        ) override;

        // Borrows the window. It must remain valid until this device shuts down.
        bool InitializeForWindow(
            const RenderDeviceDesc& desc,
            Katz::Platform::Window& window,
            std::string& error
        );

        void Shutdown() override;

        [[nodiscard]] bool IsInitialized() const noexcept override;

        [[nodiscard]] RenderBackend GetBackend() const noexcept override;

        bool BeginFrame(std::string& error) override;

        [[nodiscard]] bool IsFrameSuspended() const noexcept override;

        bool EndFrame(std::string& error) override;

        bool AbortFrame(std::string& error) override;

        [[nodiscard]] std::uint64_t FrameIndex() const noexcept override;

        [[nodiscard]] RenderTargetHandle
        GetCurrentBackbufferRenderTarget() const noexcept override;

        [[nodiscard]] VkExtent2D GetSwapchainExtent() const noexcept;

        // Maximum square shadow-map extent supported by both image and
        // framebuffer limits on the selected physical device.
        [[nodiscard]] std::uint32_t
        GetMaximumShadowMapResolution() const noexcept;

        [[nodiscard]] RenderFrameStats GetLastFrameStats() const noexcept override;

        [[nodiscard]] RenderTargetCreateResult CreateRenderTarget(
            const RenderTargetDesc& desc
        ) override;

        bool DestroyRenderTarget(
            RenderTargetHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsRenderTargetValid(
            RenderTargetHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<RenderTargetDesc>
        GetRenderTargetDesc(
            RenderTargetHandle handle
        ) const noexcept override;

        bool BindRenderTarget(
            RenderTargetHandle handle,
            std::string& error
        ) override;

        bool SetViewport(
            const RenderViewport& viewport,
            std::string& error
        ) override;

        bool SetScissor(
            const ScissorRect& scissor,
            std::string& error
        ) override;

        bool ClearColor(
            const ClearColorValue& color,
            std::string& error
        ) override;

        bool ClearDepth(
            float depth,
            std::string& error
        ) override;

        [[nodiscard]] DescriptorSetLayoutCreateResult
        CreateDescriptorSetLayout(
            const DescriptorSetLayoutDesc& desc
        ) override;

        bool DestroyDescriptorSetLayout(
            DescriptorSetLayoutHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsDescriptorSetLayoutValid(
            DescriptorSetLayoutHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<DescriptorSetLayoutDesc>
        GetDescriptorSetLayoutDesc(
            DescriptorSetLayoutHandle handle
        ) const override;

        [[nodiscard]] DescriptorSetCreateResult
        CreateDescriptorSet(
            DescriptorSetLayoutHandle layout
        ) override;

        bool DestroyDescriptorSet(
            DescriptorSetHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsDescriptorSetValid(
            DescriptorSetHandle handle
        ) const noexcept override;

        [[nodiscard]] bool IsDescriptorSetComplete(
            DescriptorSetHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<DescriptorSetLayoutHandle>
        GetDescriptorSetLayout(
            DescriptorSetHandle handle
        ) const noexcept override;

        bool WriteDescriptorBuffer(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            BufferHandle buffer,
            std::uint64_t offset,
            std::uint64_t range,
            std::string& error
        ) override;

        bool WriteDescriptorTexture(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            TextureHandle texture,
            std::string& error
        ) override;

        bool WriteDescriptorSampler(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            SamplerHandle sampler,
            std::string& error
        ) override;

        bool BindDescriptorSet(
            std::uint32_t setIndex,
            DescriptorSetHandle set,
            std::string& error
        ) override;

        [[nodiscard]] GraphicsPipelineCreateResult
        CreateGraphicsPipeline(
            const GraphicsPipelineDesc& desc
        ) override;

        bool DestroyGraphicsPipeline(
            GraphicsPipelineHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsGraphicsPipelineValid(
            GraphicsPipelineHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<GraphicsPipelineDesc>
        GetGraphicsPipelineDesc(
            GraphicsPipelineHandle handle
        ) const override;

        bool BindGraphicsPipeline(
            GraphicsPipelineHandle handle,
            std::string& error
        ) override;

        bool BindVertexBuffer(
            BufferHandle handle,
            std::uint64_t offset,
            std::string& error
        ) override;

        bool BindIndexBuffer(
            BufferHandle handle,
            std::uint64_t offset,
            IndexType indexType,
            std::string& error
        ) override;

        bool Draw(
            std::uint32_t vertexCount,
            std::uint32_t instanceCount,
            std::uint32_t firstVertex,
            std::uint32_t firstInstance,
            std::string& error
        ) override;

        bool DrawIndexed(
            std::uint32_t indexCount,
            std::uint32_t instanceCount,
            std::uint32_t firstIndex,
            std::int32_t vertexOffset,
            std::uint32_t firstInstance,
            std::string& error
        ) override;

        [[nodiscard]] ShaderCreateResult CreateShader(
            const ShaderDesc& desc,
            std::span<const std::byte> bytecode
        ) override;

        bool DestroyShader(
            ShaderHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsShaderValid(
            ShaderHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<ShaderDesc> GetShaderDesc(
            ShaderHandle handle
        ) const noexcept override;

        [[nodiscard]] SamplerCreateResult CreateSampler(
            const SamplerDesc& desc
        ) override;

        bool DestroySampler(
            SamplerHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsSamplerValid(
            SamplerHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<SamplerDesc> GetSamplerDesc(
            SamplerHandle handle
        ) const noexcept override;

        [[nodiscard]] TextureCreateResult CreateTexture(
            const TextureDesc& desc,
            std::span<const std::byte> initialData = {}
        ) override;

        bool WriteTexture(
            TextureHandle handle,
            std::span<const std::byte> data,
            std::string& error
        ) override;

        bool ReadTexture(
            TextureHandle handle,
            std::span<std::byte> output,
            std::string& error
        ) override;

        bool DestroyTexture(
            TextureHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsTextureValid(
            TextureHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<TextureDesc> GetTextureDesc(
            TextureHandle handle
        ) const noexcept override;

        [[nodiscard]] BufferCreateResult CreateBuffer(
            const BufferDesc& desc,
            std::span<const std::byte> initialData = {}
        ) override;

        bool WriteBuffer(
            BufferHandle handle,
            std::uint64_t offset,
            std::span<const std::byte> data,
            std::string& error
        ) override;

        bool DestroyBuffer(
            BufferHandle handle,
            std::string& error
        ) override;

        [[nodiscard]] bool IsBufferValid(
            BufferHandle handle
        ) const noexcept override;

        [[nodiscard]] std::optional<BufferDesc> GetBufferDesc(
            BufferHandle handle
        ) const noexcept override;

    private:
        struct TextureLayoutSnapshot final
        {
            TextureHandle texture{};
            VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
        };

        [[nodiscard]] bool InitializeInternal(
            const RenderDeviceDesc& desc,
            const VulkanContextDesc& contextDesc,
            Katz::Platform::Window* window,
            std::string& error
        );

        [[nodiscard]] bool InitializeSwapchainResources(
            std::string& error
        );
        [[nodiscard]] bool DestroySwapchainResources(
            std::string& error
        );
        [[nodiscard]] bool RecreateSwapchain(std::string& error);

        [[nodiscard]] bool RecordCommandCount(std::string& error);
        [[nodiscard]] bool AreDescriptorSetsBoundForPipeline() const;
        [[nodiscard]] bool CaptureFrameTextureLayout(
            TextureHandle texture,
            std::string& error
        );
        [[nodiscard]] bool RestoreFrameTextureLayouts(std::string& error);
        [[nodiscard]] bool EndActiveRenderPass(std::string& error);
        [[nodiscard]] bool EnsureAcquiredImagePresentLayout(
            std::string& error
        );
        [[nodiscard]] bool PresentAcquiredImage(std::string& error);
        [[nodiscard]] bool ReleaseAcquiredImageAfterAbort(
            std::string& error
        );
        void ResetRenderState() noexcept;

        VulkanContext m_context;
        VulkanSwapchain m_swapchain;
        VulkanSemaphore m_imageAvailableSemaphore;
        VulkanSemaphore m_renderFinishedSemaphore;
        Katz::Platform::Window* m_window{nullptr};
        std::vector<TextureHandle> m_swapchainTextures;
        std::vector<TextureHandle> m_swapchainDepthTextures;
        std::vector<RenderTargetHandle> m_swapchainRenderTargets;
        std::uint32_t m_currentSwapchainImageIndex{
            std::numeric_limits<std::uint32_t>::max()
        };

        VulkanCommandPool m_commandPool;
        std::vector<VkCommandBuffer> m_commandBuffers;
        VulkanFence m_frameFence;
        VulkanBufferRegistry m_buffers;
        VulkanSamplerRegistry m_samplers;
        VulkanShaderRegistry m_shaders;
        VulkanTextureRegistry m_textures;
        VulkanRenderTargetRegistry m_renderTargets;
        VulkanDescriptorRegistry m_descriptors;
        VulkanGraphicsPipelineRegistry m_graphicsPipelines;

        RenderDeviceDesc m_desc{};

        std::uint64_t m_frameIndex{0U};
        RenderFrameStats m_recordingStats{};
        RenderFrameStats m_lastFrameStats{};

        RenderTargetHandle m_boundRenderTarget{};
        GraphicsPipelineHandle m_boundGraphicsPipeline{};
        std::vector<DescriptorSetHandle> m_boundDescriptorSets;
        std::vector<TextureLayoutSnapshot> m_frameLayoutSnapshots;

        BufferHandle m_boundVertexBuffer{};
        std::uint64_t m_boundVertexBufferOffset{0U};

        BufferHandle m_boundIndexBuffer{};
        std::uint64_t m_boundIndexBufferOffset{0U};
        IndexType m_boundIndexType{IndexType::UInt16};

        bool m_renderPassActive{false};
        bool m_windowed{false};
        bool m_swapchainImageAcquired{false};
        bool m_frameSubmittedNeedsPresent{false};
        bool m_swapchainRecreatePending{false};

        bool m_initialized{false};
        bool m_frameActive{false};
        bool m_frameSuspended{false};
        bool m_submissionPending{false};
    };
}
