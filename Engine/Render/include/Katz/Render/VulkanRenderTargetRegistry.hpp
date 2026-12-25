#pragma once

#include <Katz/Render/RenderTypes.hpp>
#include <Katz/Render/VulkanRenderPass.hpp>
#include <Katz/Render/VulkanTextureRegistry.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Katz::Render
{
    // Owns render passes and framebuffers behind generation-checked handles.
    // The VulkanContext and texture registry must outlive this registry.
    class VulkanRenderTargetRegistry final
    {
    public:
        VulkanRenderTargetRegistry() noexcept = default;
        ~VulkanRenderTargetRegistry();

        VulkanRenderTargetRegistry(
            const VulkanRenderTargetRegistry&
        ) = delete;

        VulkanRenderTargetRegistry& operator=(
            const VulkanRenderTargetRegistry&
        ) = delete;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            VulkanTextureRegistry& textures,
            std::uint32_t maximumRenderTargetCount,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;

        [[nodiscard]] RenderTargetCreateResult CreateRenderTarget(
            const RenderTargetDesc& desc,
            VkImageLayout colorFinalLayout =
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        );

        [[nodiscard]] bool DestroyRenderTarget(
            RenderTargetHandle handle,
            std::string& error
        );

        [[nodiscard]] bool IsRenderTargetValid(
            RenderTargetHandle handle
        ) const noexcept;

        [[nodiscard]] std::optional<RenderTargetDesc> GetRenderTargetDesc(
            RenderTargetHandle handle
        ) const noexcept;

        [[nodiscard]] VulkanRenderPass* GetNativeRenderPass(
            RenderTargetHandle handle
        ) noexcept;

        [[nodiscard]] const VulkanRenderPass* GetNativeRenderPass(
            RenderTargetHandle handle
        ) const noexcept;

        [[nodiscard]] VulkanFramebuffer* GetNativeFramebuffer(
            RenderTargetHandle handle
        ) noexcept;

        [[nodiscard]] const VulkanFramebuffer* GetNativeFramebuffer(
            RenderTargetHandle handle
        ) const noexcept;

        [[nodiscard]] VkExtent2D GetExtent(
            RenderTargetHandle handle
        ) const noexcept;

        [[nodiscard]] std::size_t GetActiveRenderTargetCount() const noexcept;

    private:
        struct RenderTargetSlot final
        {
            std::uint32_t generation{1U};
            bool active{false};
            RenderTargetDesc desc{};

            // Declaration order ensures framebuffer destruction precedes
            // render-pass destruction.
            VulkanRenderPass renderPass;
            VulkanFramebuffer framebuffer;
        };

        [[nodiscard]] static std::uint32_t NextGeneration(
            std::uint32_t generation
        ) noexcept;

        [[nodiscard]] bool IsHandleValid(
            RenderTargetHandle handle
        ) const noexcept;

        VulkanContext* m_context{nullptr};
        VulkanTextureRegistry* m_textures{nullptr};

        std::uint32_t m_maximumRenderTargetCount{0U};

        std::vector<RenderTargetSlot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;
    };
}
