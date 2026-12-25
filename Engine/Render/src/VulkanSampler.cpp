#include <Katz/Render/VulkanSampler.hpp>

#include <cmath>
#include <string>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] std::string SamplerVkError(
            VkResult result
        )
        {
            return "vkCreateSampler failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }
    }

    VulkanSampler::~VulkanSampler()
    {
        Shutdown();
    }

    VulkanSampler::VulkanSampler(VulkanSampler&& other) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanSampler& VulkanSampler::operator=(VulkanSampler&& other) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanSampler::MoveFrom(VulkanSampler&& other) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_sampler = std::exchange(other.m_sampler, VK_NULL_HANDLE);
    }

    bool VulkanSampler::Initialize(
        VulkanContext& context,
        const VulkanSamplerDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan sampler is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a sampler from an uninitialized Vulkan context.";
            return false;
        }

        if (!std::isfinite(desc.mipLodBias) ||
            !std::isfinite(desc.minLod) ||
            !std::isfinite(desc.maxLod) ||
            desc.minLod < 0.0F ||
            desc.maxLod < desc.minLod)
        {
            error = "Vulkan sampler LOD values are invalid.";
            return false;
        }

        VkSamplerCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        info.magFilter = desc.magFilter;
        info.minFilter = desc.minFilter;
        info.mipmapMode = desc.mipmapMode;
        info.addressModeU = desc.addressU;
        info.addressModeV = desc.addressV;
        info.addressModeW = desc.addressW;
        info.mipLodBias = desc.mipLodBias;
        info.anisotropyEnable = VK_FALSE;
        info.maxAnisotropy = 1.0F;
        info.compareEnable = VK_FALSE;
        info.compareOp = VK_COMPARE_OP_ALWAYS;
        info.minLod = desc.minLod;
        info.maxLod = desc.maxLod;
        info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
        info.unnormalizedCoordinates = VK_FALSE;

        VkSampler sampler = VK_NULL_HANDLE;
        const VkResult result = vkCreateSampler(
            context.GetDevice(),
            &info,
            nullptr,
            &sampler
        );

        if (result != VK_SUCCESS)
        {
            error = SamplerVkError(result);
            return false;
        }

        m_context = &context;
        m_sampler = sampler;
        return true;
    }

    void VulkanSampler::Shutdown() noexcept
    {
        if (m_sampler != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroySampler(
                m_context->GetDevice(),
                m_sampler,
                nullptr
            );
        }

        m_context = nullptr;
        m_sampler = VK_NULL_HANDLE;
    }

    bool VulkanSampler::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_sampler != VK_NULL_HANDLE;
    }

    bool VulkanSampler::IsCompatibleWith(
        const VulkanContext& context
    ) const noexcept
    {
        return m_context == &context;
    }

    VkSampler VulkanSampler::GetHandle() const noexcept
    {
        return m_sampler;
    }
}
