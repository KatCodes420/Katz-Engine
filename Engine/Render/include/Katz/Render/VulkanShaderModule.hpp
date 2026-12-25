#pragma once

#include <Katz/Render/VulkanContext.hpp>

#include <cstdint>
#include <span>
#include <string>

namespace Katz::Render
{
    // Owns one Vulkan shader module. The VulkanContext must outlive it.
    class VulkanShaderModule final
    {
    public:
        VulkanShaderModule() noexcept = default;
        ~VulkanShaderModule();

        VulkanShaderModule(const VulkanShaderModule&) = delete;
        VulkanShaderModule& operator=(const VulkanShaderModule&) = delete;

        VulkanShaderModule(VulkanShaderModule&& other) noexcept;
        VulkanShaderModule& operator=(VulkanShaderModule&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            std::span<const std::uint32_t> spirv,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsCompatibleWith(
            const VulkanContext& context
        ) const noexcept;

        [[nodiscard]] VkShaderModule GetHandle() const noexcept;

    private:
        void MoveFrom(VulkanShaderModule&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkShaderModule m_module{VK_NULL_HANDLE};
    };
}
