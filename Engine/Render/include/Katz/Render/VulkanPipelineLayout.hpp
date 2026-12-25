#pragma once

#include <Katz/Render/VulkanContext.hpp>
#include <Katz/Render/VulkanDescriptor.hpp>

#include <string>
#include <vector>

namespace Katz::Render
{
    struct VulkanPipelineLayoutDesc final
    {
        // These layouts must outlive this pipeline layout.
        std::vector<const VulkanDescriptorSetLayout*> setLayouts;
        std::vector<VkPushConstantRange> pushConstantRanges;
    };

    // Owns a VkPipelineLayout.
    // The context and all referenced descriptor set layouts must outlive it.
    class VulkanPipelineLayout final
    {
    public:
        VulkanPipelineLayout() noexcept = default;
        ~VulkanPipelineLayout();

        VulkanPipelineLayout(const VulkanPipelineLayout&) = delete;
        VulkanPipelineLayout& operator=(const VulkanPipelineLayout&) = delete;

        VulkanPipelineLayout(VulkanPipelineLayout&& other) noexcept;
        VulkanPipelineLayout& operator=(VulkanPipelineLayout&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const VulkanPipelineLayoutDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsCompatibleWith(
            const VulkanContext& context
        ) const noexcept;

        [[nodiscard]] VkPipelineLayout GetHandle() const noexcept;

        [[nodiscard]] std::uint32_t GetSetLayoutCount() const noexcept;
        [[nodiscard]] std::uint32_t GetPushConstantRangeCount() const noexcept;

    private:
        void MoveFrom(VulkanPipelineLayout&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkPipelineLayout m_layout{VK_NULL_HANDLE};

        std::vector<const VulkanDescriptorSetLayout*> m_setLayouts;
        std::vector<VkPushConstantRange> m_pushConstantRanges;
    };
}
