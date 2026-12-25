#pragma once

#include <Katz/Render/VulkanContext.hpp>

#include <cstdint>
#include <span>
#include <string>

namespace Katz::Render
{
    struct VulkanRenderPassDesc final
    {
        VkFormat colorFormat{VK_FORMAT_R8G8B8A8_UNORM};
        VkFormat depthFormat{VK_FORMAT_UNDEFINED};

        VkAttachmentLoadOp colorLoadOp{VK_ATTACHMENT_LOAD_OP_CLEAR};
        VkAttachmentStoreOp colorStoreOp{VK_ATTACHMENT_STORE_OP_STORE};

        VkImageLayout colorInitialLayout{VK_IMAGE_LAYOUT_UNDEFINED};
        VkImageLayout colorFinalLayout{
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
        };

        VkAttachmentLoadOp depthLoadOp{VK_ATTACHMENT_LOAD_OP_CLEAR};
        VkAttachmentStoreOp depthStoreOp{VK_ATTACHMENT_STORE_OP_DONT_CARE};
        VkImageLayout depthInitialLayout{VK_IMAGE_LAYOUT_UNDEFINED};
        VkImageLayout depthFinalLayout{
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
        };
    };

    // Owns a single-subpass render pass with one color attachment and
    // an optional depth attachment.
    class VulkanRenderPass final
    {
    public:
        VulkanRenderPass() noexcept = default;
        ~VulkanRenderPass();

        VulkanRenderPass(const VulkanRenderPass&) = delete;
        VulkanRenderPass& operator=(const VulkanRenderPass&) = delete;

        VulkanRenderPass(VulkanRenderPass&& other) noexcept;
        VulkanRenderPass& operator=(VulkanRenderPass&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const VulkanRenderPassDesc& desc,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsCompatibleWith(
            const VulkanContext& context
        ) const noexcept;

        [[nodiscard]] VkRenderPass GetHandle() const noexcept;

        [[nodiscard]] VkFormat GetColorFormat() const noexcept;
        [[nodiscard]] VkImageLayout GetColorFinalLayout() const noexcept;
        [[nodiscard]] VkFormat GetDepthFormat() const noexcept;
        [[nodiscard]] VkImageLayout GetDepthFinalLayout() const noexcept;
        [[nodiscard]] bool HasDepthAttachment() const noexcept;

        [[nodiscard]] std::uint32_t GetAttachmentCount() const noexcept;

    private:
        void MoveFrom(VulkanRenderPass&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkRenderPass m_renderPass{VK_NULL_HANDLE};
        VulkanRenderPassDesc m_desc{};
    };

    // Owns a framebuffer. The render pass, image views, and VulkanContext
    // must all outlive this framebuffer.
    class VulkanFramebuffer final
    {
    public:
        VulkanFramebuffer() noexcept = default;
        ~VulkanFramebuffer();

        VulkanFramebuffer(const VulkanFramebuffer&) = delete;
        VulkanFramebuffer& operator=(const VulkanFramebuffer&) = delete;

        VulkanFramebuffer(VulkanFramebuffer&& other) noexcept;
        VulkanFramebuffer& operator=(VulkanFramebuffer&& other) noexcept;

        [[nodiscard]] bool Initialize(
            VulkanContext& context,
            const VulkanRenderPass& renderPass,
            std::span<const VkImageView> attachments,
            VkExtent2D extent,
            std::uint32_t layers,
            std::string& error
        );

        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] VkFramebuffer GetHandle() const noexcept;
        [[nodiscard]] VkExtent2D GetExtent() const noexcept;

    private:
        void MoveFrom(VulkanFramebuffer&& other) noexcept;

        VulkanContext* m_context{nullptr};
        VkFramebuffer m_framebuffer{VK_NULL_HANDLE};
        VkExtent2D m_extent{};
    };
}
