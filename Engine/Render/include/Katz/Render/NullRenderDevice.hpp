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

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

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
    };
}
