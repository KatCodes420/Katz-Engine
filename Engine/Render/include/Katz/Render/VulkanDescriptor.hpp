#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanBuffer.hpp>
#include <Katz/Render/VulkanImage.hpp>
#include <Katz/Render/VulkanSampler.hpp>

#include <optional>
#include <string>
#include <vector>

namespace Katz::Render
{
    class VulkanDescriptorPool;

    // Owns a native VkDescriptorSetLayout.
    // The context must outlive this object.
    class VulkanDescriptorSetLayout final
    {
    public:
        VulkanDescriptorSetLayout() noexcept = default;
        ~VulkanDescriptorSetLayout();

        VulkanDescriptorSetLayout(const VulkanDescriptorSetLayout&) = delete;
        VulkanDescriptorSetLayout& operator=(const VulkanDescriptorSetLayout&) = delete;

        VulkanDescriptorSetLayout(VulkanDescriptorSetLayout&& other) noexcept;
        VulkanDescriptorSetLayout& operator=(VulkanDescriptorSetLayout&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const DescriptorSetLayoutDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsCompatibleWith(
            const VulkanContext& context
        ) const noexcept;

        [[nodiscard]] VkDescriptorSetLayout GetHandle() const noexcept;

        [[nodiscard]] std::optional<DescriptorBindingDesc>
        GetBindingDesc(std::uint32_t binding) const noexcept;

    private:
        friend class VulkanDescriptorSet;

        void MoveFrom(VulkanDescriptorSetLayout&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkDescriptorSetLayout m_layout{VK_NULL_HANDLE};
        DescriptorSetLayoutDesc m_desc{};
    };

    struct VulkanDescriptorPoolDesc final
    {
        std::uint32_t maxSets{1U};
        VkDescriptorPoolCreateFlags flags{0U};
        std::vector<VkDescriptorPoolSize> sizes;
    };

    // Owns all descriptor sets allocated from this pool.
    // Existing VulkanDescriptorSet views become invalid after pool shutdown.
    // This object must outlive all descriptor set views created from it.
    class VulkanDescriptorPool final
    {
    public:
        VulkanDescriptorPool() noexcept = default;
        ~VulkanDescriptorPool();

        VulkanDescriptorPool(const VulkanDescriptorPool&) = delete;
        VulkanDescriptorPool& operator=(const VulkanDescriptorPool&) = delete;

        VulkanDescriptorPool(VulkanDescriptorPool&&) = delete;
        VulkanDescriptorPool& operator=(VulkanDescriptorPool&&) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const VulkanDescriptorPoolDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] VkDescriptorPool GetHandle() const noexcept;

        [[nodiscard]] bool Allocate(
            const VulkanDescriptorSetLayout& layout,
            class VulkanDescriptorSet& output,
            std::string& error
        );

    private:
        friend class VulkanDescriptorSet;

        VulkanContext* m_context{nullptr};
        VkDescriptorPool m_pool{VK_NULL_HANDLE};
        std::uint32_t m_maxSets{0U};
        std::uint32_t m_allocatedSetCount{0U};
    };

    // Non-owning view of a descriptor set allocated by VulkanDescriptorPool.
    // Both its pool and layout must outlive this view.
    class VulkanDescriptorSet final
    {
    public:
        VulkanDescriptorSet() noexcept = default;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] VkDescriptorSet GetHandle() const noexcept;

        [[nodiscard]] bool WriteUniformBuffer(
            std::uint32_t binding,
            std::uint32_t arrayElement,
            const VulkanBuffer& buffer,
            VkDeviceSize offset,
            VkDeviceSize range,
            std::string& error
        ) const;

        [[nodiscard]] bool WriteSampledImage(
            std::uint32_t binding,
            std::uint32_t arrayElement,
            const VulkanImage& image,
            VkImageLayout imageLayout,
            std::string& error
        ) const;

        [[nodiscard]] bool WriteSampler(
            std::uint32_t binding,
            std::uint32_t arrayElement,
            const VulkanSampler& sampler,
            std::string& error
        ) const;

    private:
        friend class VulkanDescriptorPool;

        void Set(
            VulkanDescriptorPool& pool,
            const VulkanDescriptorSetLayout& layout,
            VkDescriptorSet handle
        ) noexcept;

        [[nodiscard]] bool ValidateBinding(
            std::uint32_t binding,
            std::uint32_t arrayElement,
            DescriptorResourceType expectedType,
            std::string& error
        ) const;

        VulkanDescriptorPool* m_pool{nullptr};
        const VulkanDescriptorSetLayout* m_layout{nullptr};
        VkDescriptorSet m_set{VK_NULL_HANDLE};
    };
}
