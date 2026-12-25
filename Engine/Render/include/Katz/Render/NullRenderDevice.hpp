#pragma once

#include <Katz/Render/RenderDevice.hpp>

#include <cstdint>
#include <vector>

namespace Katz::Render
{
    class NullRenderDevice final : public IRenderDevice
    {
    public:
        NullRenderDevice() = default;
        ~NullRenderDevice() override;

        NullRenderDevice(const NullRenderDevice&) = delete;
        NullRenderDevice& operator=(const NullRenderDevice&) = delete;

        bool Initialize(
            const RenderDeviceDesc& desc,
            std::string& error
        ) override;

        void Shutdown() override;

        [[nodiscard]] bool IsInitialized() const noexcept override;

        [[nodiscard]] RenderBackend GetBackend() const noexcept override;

        bool BeginFrame(std::string& error) override;

        bool EndFrame(std::string& error) override;

        [[nodiscard]] std::uint64_t FrameIndex() const noexcept override;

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
        ) const noexcept override;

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
        enum class RecordedCommandType : std::uint8_t
        {
            BindGraphicsPipeline,
            BindRenderTarget,
            SetViewport,
            SetScissor,
            ClearColor,
            ClearDepth,
            BindVertexBuffer,
            BindIndexBuffer,
            Draw,
            DrawIndexed
        };

        struct RecordedCommand final
        {
            RecordedCommandType type{RecordedCommandType::Draw};

            GraphicsPipelineHandle pipeline{};
            RenderTargetHandle renderTarget{};
            BufferHandle buffer{};

            BufferHandle vertexBuffer{};
            BufferHandle indexBuffer{};

            std::uint64_t offset{0};
            std::uint64_t vertexBufferOffset{0};
            std::uint64_t indexBufferOffset{0};
            IndexType indexType{IndexType::UInt16};

            std::uint32_t elementCount{0};
            std::uint32_t instanceCount{0};
            std::uint32_t firstElement{0};
            std::uint32_t firstInstance{0};

            std::int32_t vertexOffset{0};

            RenderViewport viewport{};
            ScissorRect scissor{};
            ClearColorValue clearColor{};
            float clearDepth{1.0F};
        };

        struct RenderTargetSlot final
        {
            std::uint32_t generation{1};
            bool active{false};
            RenderTargetDesc desc{};
        };

        struct GraphicsPipelineSlot final
        {
            std::uint32_t generation{1};
            bool active{false};
            GraphicsPipelineDesc desc{};

            // A pipeline owns snapshots of its shader inputs.
            ShaderDesc vertexShaderDesc{};
            ShaderDesc fragmentShaderDesc{};

            std::vector<std::byte> vertexBytecode;
            std::vector<std::byte> fragmentBytecode;
        };

        struct ShaderSlot final
        {
            std::uint32_t generation{1};
            bool active{false};
            ShaderDesc desc{};
            std::vector<std::byte> bytecode;
        };

        struct BufferSlot final
        {
            std::uint32_t generation{1};
            bool active{false};
            BufferDesc desc{};
            std::vector<std::byte> data;
        };

        struct TextureSlot final
        {
            std::uint32_t generation{1};
            bool active{false};
            TextureDesc desc{};
            std::vector<std::byte> data;
        };

        struct SamplerSlot final
        {
            std::uint32_t generation{1};
            bool active{false};
            SamplerDesc desc{};
        };

        bool RecordCommand(
            const RecordedCommand& command,
            std::string& error
        );

        void ResetCommandState() noexcept;

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        void ReleaseRenderTargetSlot(std::uint32_t index);

        [[nodiscard]] bool IsRenderTargetHandleValid(
            RenderTargetHandle handle
        ) const noexcept;

        void ReleaseGraphicsPipelineSlot(std::uint32_t index);

        [[nodiscard]] bool IsGraphicsPipelineHandleValid(
            GraphicsPipelineHandle handle
        ) const noexcept;

        void ReleaseShaderSlot(std::uint32_t index);

        [[nodiscard]] bool IsShaderHandleValid(
            ShaderHandle handle
        ) const noexcept;

        void ReleaseBufferSlot(std::uint32_t index);

        [[nodiscard]] bool IsHandleValid(
            BufferHandle handle
        ) const noexcept;

        [[nodiscard]] bool IsTextureHandleValid(
            TextureHandle handle
        ) const noexcept;

        void ReleaseTextureSlot(std::uint32_t index);

        [[nodiscard]] bool IsSamplerHandleValid(
            SamplerHandle handle
        ) const noexcept;

        void ReleaseSamplerSlot(std::uint32_t index);

        std::vector<RenderTargetSlot> m_renderTargets;
        std::vector<std::uint32_t> m_freeRenderTargetSlots;

        std::vector<GraphicsPipelineSlot> m_graphicsPipelines;
        std::vector<std::uint32_t> m_freeGraphicsPipelineSlots;

        std::vector<ShaderSlot> m_shaders;
        std::vector<std::uint32_t> m_freeShaderSlots;

        RenderDeviceDesc m_desc{};

        std::vector<BufferSlot> m_buffers;
        std::vector<std::uint32_t> m_freeSlots;

        std::vector<TextureSlot> m_textures;
        std::vector<std::uint32_t> m_freeTextureSlots;

        std::vector<SamplerSlot> m_samplers;
        std::vector<std::uint32_t> m_freeSamplerSlots;

        bool m_initialized{false};
        bool m_frameActive{false};

        std::uint64_t m_frameIndex{0};

        // Current frame recording state.
        GraphicsPipelineHandle m_boundGraphicsPipeline{};
        RenderTargetHandle m_boundRenderTarget{};

        RenderViewport m_viewport{};
        ScissorRect m_scissor{};

        bool m_hasViewport{false};
        bool m_hasScissor{false};

        BufferHandle m_boundVertexBuffer{};
        std::uint64_t m_boundVertexBufferOffset{0};

        BufferHandle m_boundIndexBuffer{};
        std::uint64_t m_boundIndexBufferOffset{0};
        IndexType m_boundIndexType{IndexType::UInt16};

        std::vector<RecordedCommand> m_recordingCommands;
        std::vector<RecordedCommand> m_lastSubmittedCommands;

        RenderFrameStats m_recordingStats{};
        RenderFrameStats m_lastFrameStats{};
    };
}
