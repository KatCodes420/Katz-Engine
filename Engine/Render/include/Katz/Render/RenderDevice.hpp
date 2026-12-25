#pragma once

#include <Katz/Render/RenderTypes.hpp>

#include <optional>
#include <span>
#include <string>

namespace Katz::Render
{
    class IRenderDevice
    {
    public:
        virtual ~IRenderDevice() = default;

        virtual bool Initialize(
            const RenderDeviceDesc& desc,
            std::string& error
        ) = 0;

        virtual void Shutdown() = 0;

        [[nodiscard]] virtual bool IsInitialized() const noexcept = 0;

        [[nodiscard]] virtual RenderBackend GetBackend() const noexcept = 0;

        virtual bool BeginFrame(std::string& error) = 0;

        // True when BeginFrame was skipped because the rendering surface
        // is temporarily unavailable, such as a minimized window.
        [[nodiscard]] virtual bool IsFrameSuspended() const noexcept = 0;

        virtual bool EndFrame(std::string& error) = 0;

        // Discards an active frame. Calling while no frame is active is safe.
        virtual bool AbortFrame(std::string& error) = 0;

        [[nodiscard]] virtual std::uint64_t FrameIndex() const noexcept = 0;

        [[nodiscard]] virtual RenderFrameStats GetLastFrameStats() const noexcept = 0;

        [[nodiscard]] virtual RenderTargetCreateResult CreateRenderTarget(
            const RenderTargetDesc& desc
        ) = 0;

        virtual bool DestroyRenderTarget(
            RenderTargetHandle handle,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual bool IsRenderTargetValid(
            RenderTargetHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual std::optional<RenderTargetDesc>
        GetRenderTargetDesc(
            RenderTargetHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual RenderTargetHandle
        GetCurrentBackbufferRenderTarget() const noexcept = 0;

        virtual bool BindRenderTarget(
            RenderTargetHandle handle,
            std::string& error
        ) = 0;

        virtual bool SetViewport(
            const RenderViewport& viewport,
            std::string& error
        ) = 0;

        virtual bool SetScissor(
            const ScissorRect& scissor,
            std::string& error
        ) = 0;

        virtual bool ClearColor(
            const ClearColorValue& color,
            std::string& error
        ) = 0;

        virtual bool ClearDepth(
            float depth,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual DescriptorSetLayoutCreateResult
        CreateDescriptorSetLayout(
            const DescriptorSetLayoutDesc& desc
        ) = 0;

        virtual bool DestroyDescriptorSetLayout(
            DescriptorSetLayoutHandle handle,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual bool IsDescriptorSetLayoutValid(
            DescriptorSetLayoutHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual std::optional<DescriptorSetLayoutDesc>
        GetDescriptorSetLayoutDesc(
            DescriptorSetLayoutHandle handle
        ) const = 0;

        [[nodiscard]] virtual DescriptorSetCreateResult
        CreateDescriptorSet(
            DescriptorSetLayoutHandle layout
        ) = 0;

        virtual bool DestroyDescriptorSet(
            DescriptorSetHandle handle,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual bool IsDescriptorSetValid(
            DescriptorSetHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual bool IsDescriptorSetComplete(
            DescriptorSetHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual std::optional<DescriptorSetLayoutHandle>
        GetDescriptorSetLayout(
            DescriptorSetHandle handle
        ) const noexcept = 0;

        virtual bool WriteDescriptorBuffer(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            BufferHandle buffer,
            std::uint64_t offset,
            std::uint64_t range,
            std::string& error
        ) = 0;

        virtual bool WriteDescriptorTexture(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            TextureHandle texture,
            std::string& error
        ) = 0;

        virtual bool WriteDescriptorSampler(
            DescriptorSetHandle set,
            std::uint32_t binding,
            std::uint32_t arrayElement,
            SamplerHandle sampler,
            std::string& error
        ) = 0;

        virtual bool BindDescriptorSet(
            std::uint32_t setIndex,
            DescriptorSetHandle set,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual GraphicsPipelineCreateResult
        CreateGraphicsPipeline(
            const GraphicsPipelineDesc& desc
        ) = 0;

        virtual bool DestroyGraphicsPipeline(
            GraphicsPipelineHandle handle,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual bool IsGraphicsPipelineValid(
            GraphicsPipelineHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual std::optional<GraphicsPipelineDesc>
        GetGraphicsPipelineDesc(
            GraphicsPipelineHandle handle
        ) const = 0;

        virtual bool BindGraphicsPipeline(
            GraphicsPipelineHandle handle,
            std::string& error
        ) = 0;

        virtual bool BindVertexBuffer(
            BufferHandle handle,
            std::uint64_t offset,
            std::string& error
        ) = 0;

        virtual bool BindIndexBuffer(
            BufferHandle handle,
            std::uint64_t offset,
            IndexType indexType,
            std::string& error
        ) = 0;

        virtual bool Draw(
            std::uint32_t vertexCount,
            std::uint32_t instanceCount,
            std::uint32_t firstVertex,
            std::uint32_t firstInstance,
            std::string& error
        ) = 0;

        virtual bool DrawIndexed(
            std::uint32_t indexCount,
            std::uint32_t instanceCount,
            std::uint32_t firstIndex,
            std::int32_t vertexOffset,
            std::uint32_t firstInstance,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual ShaderCreateResult CreateShader(
            const ShaderDesc& desc,
            std::span<const std::byte> bytecode
        ) = 0;

        virtual bool DestroyShader(
            ShaderHandle handle,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual bool IsShaderValid(
            ShaderHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual std::optional<ShaderDesc> GetShaderDesc(
            ShaderHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual SamplerCreateResult CreateSampler(
            const SamplerDesc& desc
        ) = 0;

        virtual bool DestroySampler(
            SamplerHandle handle,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual bool IsSamplerValid(
            SamplerHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual std::optional<SamplerDesc> GetSamplerDesc(
            SamplerHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual TextureCreateResult CreateTexture(
            const TextureDesc& desc,
            std::span<const std::byte> initialData = {}
        ) = 0;

        virtual bool WriteTexture(
            TextureHandle handle,
            std::span<const std::byte> data,
            std::string& error
        ) = 0;

        // Reads tightly packed texture bytes into an exactly sized output.
        // The operation must occur outside an active render frame.
        virtual bool ReadTexture(
            TextureHandle handle,
            std::span<std::byte> output,
            std::string& error
        ) = 0;

        virtual bool DestroyTexture(
            TextureHandle handle,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual bool IsTextureValid(
            TextureHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual std::optional<TextureDesc> GetTextureDesc(
            TextureHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual BufferCreateResult CreateBuffer(
            const BufferDesc& desc,
            std::span<const std::byte> initialData = {}
        ) = 0;

        virtual bool WriteBuffer(
            BufferHandle handle,
            std::uint64_t offset,
            std::span<const std::byte> data,
            std::string& error
        ) = 0;

        virtual bool DestroyBuffer(
            BufferHandle handle,
            std::string& error
        ) = 0;

        [[nodiscard]] virtual bool IsBufferValid(
            BufferHandle handle
        ) const noexcept = 0;

        [[nodiscard]] virtual std::optional<BufferDesc> GetBufferDesc(
            BufferHandle handle
        ) const noexcept = 0;
    };
}
