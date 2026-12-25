#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanPipelineLayout.hpp>
#include <Katz/Render/VulkanRenderPass.hpp>
#include <Katz/Render/VulkanShaderModule.hpp>

#include <string>

namespace Katz::Render
{
    struct VulkanGraphicsPipelineDesc final
    {
        const VulkanShaderModule* vertexShader{nullptr};
        const VulkanShaderModule* fragmentShader{nullptr};

        const VulkanPipelineLayout* layout{nullptr};
        const VulkanRenderPass* renderPass{nullptr};

        std::string vertexEntryPoint{"main"};
        std::string fragmentEntryPoint{"main"};

        PrimitiveTopology topology{PrimitiveTopology::TriangleList};
        VertexInputLayout vertexInput{};

        RasterizationState rasterization{};
        DepthState depthState{};
        ColorBlendState colorBlend{};
    };

    // Owns a VkPipeline created for one render pass and pipeline layout.
    // The VulkanContext must outlive this object.
    // Keep the pipeline layout and render pass alive while this pipeline
    // is in use. Shader modules are only needed during pipeline creation.
    class VulkanGraphicsPipeline final
    {
    public:
        VulkanGraphicsPipeline() noexcept = default;
        ~VulkanGraphicsPipeline();

        VulkanGraphicsPipeline(const VulkanGraphicsPipeline&) = delete;
        VulkanGraphicsPipeline& operator=(const VulkanGraphicsPipeline&) = delete;

        VulkanGraphicsPipeline(VulkanGraphicsPipeline&& other) noexcept;
        VulkanGraphicsPipeline& operator=(VulkanGraphicsPipeline&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const VulkanGraphicsPipelineDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsCompatibleWith(
            const VulkanContext& context
        ) const noexcept;

        [[nodiscard]] VkPipeline GetHandle() const noexcept;

    private:
        void MoveFrom(VulkanGraphicsPipeline&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkPipeline m_pipeline{VK_NULL_HANDLE};
    };
}
