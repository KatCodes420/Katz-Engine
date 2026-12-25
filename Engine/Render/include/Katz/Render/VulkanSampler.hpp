#pragma once

#include <Katz/Render/VulkanContext.hpp>

#include <string>

namespace Katz::Render
{
    struct VulkanSamplerDesc final
    {
        VkFilter minFilter{VK_FILTER_LINEAR};
        VkFilter magFilter{VK_FILTER_LINEAR};
        VkSamplerMipmapMode mipmapMode{VK_SAMPLER_MIPMAP_MODE_NEAREST};

        VkSamplerAddressMode addressU{VK_SAMPLER_ADDRESS_MODE_REPEAT};
        VkSamplerAddressMode addressV{VK_SAMPLER_ADDRESS_MODE_REPEAT};
        VkSamplerAddressMode addressW{VK_SAMPLER_ADDRESS_MODE_REPEAT};

        float mipLodBias{0.0F};
        float minLod{0.0F};
        float maxLod{0.0F};
    };

    // Owns one VkSampler. The VulkanContext must outlive this object.
    class VulkanSampler final
    {
    public:
        VulkanSampler() noexcept = default;
        ~VulkanSampler();

        VulkanSampler(const VulkanSampler&) = delete;
        VulkanSampler& operator=(const VulkanSampler&) = delete;

        VulkanSampler(VulkanSampler&& other) noexcept;
        VulkanSampler& operator=(VulkanSampler&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const VulkanSamplerDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsCompatibleWith(
            const VulkanContext& context
        ) const noexcept;

        [[nodiscard]] VkSampler GetHandle() const noexcept;

    private:
        void MoveFrom(VulkanSampler&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkSampler m_sampler{VK_NULL_HANDLE};
    };
}
