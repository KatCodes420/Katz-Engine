#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanGraphicsPipeline.hpp>
#include <Katz/Render/VulkanDescriptorRegistry.hpp>
#include <Katz/Render/VulkanRenderTargetRegistry.hpp>
#include <Katz/Render/VulkanShaderRegistry.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Katz::Render
{
    // Owns generation-checked graphics pipelines and their target-specific
    // Vulkan variants. Render-target variants are released before targets.
    class VulkanGraphicsPipelineRegistry final
    {
    public:
        VulkanGraphicsPipelineRegistry() noexcept = default;
        ~VulkanGraphicsPipelineRegistry();

        VulkanGraphicsPipelineRegistry(
            const VulkanGraphicsPipelineRegistry&
        ) = delete;

        VulkanGraphicsPipelineRegistry& operator=(
            const VulkanGraphicsPipelineRegistry&
        ) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            VulkanShaderRegistry& shaders,
            VulkanRenderTargetRegistry& renderTargets,
            VulkanDescriptorRegistry& descriptors,
            std::uint32_t maximumPipelineCount,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] GraphicsPipelineCreateResult CreateGraphicsPipeline(
            const GraphicsPipelineDesc& desc
        );

        [[nodiscard]] bool DestroyGraphicsPipeline(
            GraphicsPipelineHandle handle,
            std::string& error
        );

        [[nodiscard]] bool IsGraphicsPipelineValid(
            GraphicsPipelineHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<GraphicsPipelineDesc>
        GetGraphicsPipelineDesc(
            GraphicsPipelineHandle handle
        ) const;

        // Lazily creates a native variant compatible with this target.
        [[nodiscard]] VkPipeline GetNativePipeline(
            GraphicsPipelineHandle pipeline,
            RenderTargetHandle target,
            std::string& error
        );

        [[nodiscard]] VkPipelineLayout GetNativePipelineLayout(
            GraphicsPipelineHandle pipeline,
            RenderTargetHandle target,
            std::string& error
        );

        // Must be called before destroying the corresponding render target.
        void ReleaseRenderTarget(RenderTargetHandle target) noexcept;

        [[nodiscard]] std::size_t GetActivePipelineCount() const noexcept;

    private:
        struct NativeVariant final
        {
            RenderTargetHandle target{};

            // Reverse destruction order destroys the pipeline before its layout.
            VulkanPipelineLayout layout;
            VulkanGraphicsPipeline pipeline;
        };

        struct PipelineSlot final
        {
            std::uint32_t generation{1U};
            bool active{false};

            GraphicsPipelineDesc desc{};
            ShaderDesc vertexShaderDesc{};
            ShaderDesc fragmentShaderDesc{};

            // Aligned SPIR-V snapshots; independent of shader-handle lifetime.
            std::vector<std::uint32_t> vertexBytecode;
            std::vector<std::uint32_t> fragmentBytecode;

            std::vector<NativeVariant> variants;
        };

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        [[nodiscard]] bool IsHandleValid(
            GraphicsPipelineHandle handle
        ) const noexcept;

        VulkanContext* m_context{nullptr};
        VulkanShaderRegistry* m_shaders{nullptr};
        VulkanRenderTargetRegistry* m_renderTargets{nullptr};
        VulkanDescriptorRegistry* m_descriptors{nullptr};

        std::uint32_t m_maximumPipelineCount{0U};

        std::vector<PipelineSlot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;
    };
}
