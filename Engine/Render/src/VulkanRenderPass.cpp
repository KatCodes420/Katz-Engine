#include <Katz/Render/VulkanRenderPass.hpp>

#include <string>
#include <utility>

namespace Katz::Render
{
    namespace
    {
        [[nodiscard]] std::string RenderPassVkError(
            const char* operation,
            VkResult result
        )
        {
            return std::string(operation) +
                " failed with VkResult " +
                std::to_string(static_cast<int>(result)) + ".";
        }

        [[nodiscard]] bool SupportsAttachmentFormat(
            VkPhysicalDevice physicalDevice,
            VkFormat format,
            VkFormatFeatureFlags required,
            std::string& error
        )
        {
            VkFormatProperties properties{};
            vkGetPhysicalDeviceFormatProperties(
                physicalDevice,
                format,
                &properties
            );

            if ((properties.optimalTilingFeatures & required) != required)
            {
                error = "Physical device does not support the requested render attachment format.";
                return false;
            }

            return true;
        }
    }

    VulkanRenderPass::~VulkanRenderPass()
    {
        Shutdown();
    }

    VulkanRenderPass::VulkanRenderPass(VulkanRenderPass&& other) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanRenderPass& VulkanRenderPass::operator=(
        VulkanRenderPass&& other
    ) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanRenderPass::MoveFrom(VulkanRenderPass&& other) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_renderPass =
            std::exchange(other.m_renderPass, VK_NULL_HANDLE);
        m_desc = other.m_desc;
        other.m_desc = {};
    }

    bool VulkanRenderPass::Initialize(
        VulkanContext& context,
        const VulkanRenderPassDesc& desc,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan render pass is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized())
        {
            error = "Cannot create a render pass from an uninitialized Vulkan context.";
            return false;
        }

        if (desc.colorFormat == VK_FORMAT_UNDEFINED)
        {
            error = "Vulkan render pass requires a defined color format.";
            return false;
        }

        if (!SupportsAttachmentFormat(
            context.GetPhysicalDevice(),
            desc.colorFormat,
            VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT,
            error
        ))
        {
            return false;
        }

        const bool hasDepth =
            desc.depthFormat != VK_FORMAT_UNDEFINED;

        if (hasDepth &&
            !SupportsAttachmentFormat(
                context.GetPhysicalDevice(),
                desc.depthFormat,
                VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT,
                error
            ))
        {
            return false;
        }

        if (desc.colorInitialLayout != VK_IMAGE_LAYOUT_UNDEFINED &&
            desc.colorInitialLayout != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)
        {
            error = "Render pass color initial layout must be undefined or color-attachment optimal.";
            return false;
        }

        if (desc.colorLoadOp == VK_ATTACHMENT_LOAD_OP_LOAD &&
            desc.colorInitialLayout == VK_IMAGE_LAYOUT_UNDEFINED)
        {
            error = "A color attachment using LOAD must have a defined initial layout.";
            return false;
        }

        if (hasDepth &&
            desc.depthInitialLayout != VK_IMAGE_LAYOUT_UNDEFINED &&
            desc.depthInitialLayout !=
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL)
        {
            error = "Render pass depth initial layout must be undefined or depth-stencil-attachment optimal.";
            return false;
        }

        if (hasDepth &&
            desc.depthLoadOp == VK_ATTACHMENT_LOAD_OP_LOAD &&
            desc.depthInitialLayout == VK_IMAGE_LAYOUT_UNDEFINED)
        {
            error = "A depth attachment using LOAD must have a defined initial layout.";
            return false;
        }

        if (desc.colorFinalLayout !=
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL &&
            desc.colorFinalLayout !=
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
            desc.colorFinalLayout !=
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
            desc.colorFinalLayout !=
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR)
        {
            error = "Render pass color final layout is not supported.";
            return false;
        }

        VkAttachmentDescription colorAttachment{};
        colorAttachment.format = desc.colorFormat;
        colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAttachment.loadOp = desc.colorLoadOp;
        colorAttachment.storeOp = desc.colorStoreOp;
        colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAttachment.initialLayout = desc.colorInitialLayout;
        colorAttachment.finalLayout = desc.colorFinalLayout;

        VkAttachmentReference colorReference{};
        colorReference.attachment = 0U;
        colorReference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkAttachmentDescription depthAttachment{};
        VkAttachmentReference depthReference{};

        if (hasDepth)
        {
            depthAttachment.format = desc.depthFormat;
            depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
            depthAttachment.loadOp = desc.depthLoadOp;
            depthAttachment.storeOp = desc.depthStoreOp;
            depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            depthAttachment.initialLayout = desc.depthInitialLayout;
            depthAttachment.finalLayout = desc.depthFinalLayout;

            depthReference.attachment = 1U;
            depthReference.layout =
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        }

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1U;
        subpass.pColorAttachments = &colorReference;
        subpass.pDepthStencilAttachment =
            hasDepth ? &depthReference : nullptr;

        VkSubpassDependency dependencies[2]{};

        dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        dependencies[0].dstSubpass = 0U;
        dependencies[0].srcStageMask =
            static_cast<VkPipelineStageFlags>(
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
            );

        if (hasDepth)
        {
            dependencies[0].srcStageMask |=
                static_cast<VkPipelineStageFlags>(
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT
                );
        }

        dependencies[0].srcStageMask |=
            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependencies[0].dstStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

        if (hasDepth)
        {
            dependencies[0].dstStageMask |=
                static_cast<VkPipelineStageFlags>(
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                    VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT
                );
        }

        dependencies[0].srcAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        dependencies[0].dstAccessMask =
            static_cast<VkAccessFlags>(
                VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
            );

        if (hasDepth)
        {
            dependencies[0].srcAccessMask |=
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

            dependencies[0].dstAccessMask |=
                static_cast<VkAccessFlags>(
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
                );
        }
        dependencies[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

        dependencies[1].srcSubpass = 0U;
        dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        dependencies[1].srcStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependencies[1].srcAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        if (hasDepth)
        {
            dependencies[1].srcStageMask |=
                static_cast<VkPipelineStageFlags>(
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                    VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT
                );
            dependencies[1].srcAccessMask |=
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        }

        if (desc.colorFinalLayout ==
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        {
            dependencies[1].dstStageMask =
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            dependencies[1].dstAccessMask =
                VK_ACCESS_SHADER_READ_BIT;
        }
        else if (desc.colorFinalLayout ==
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
        {
            dependencies[1].dstStageMask =
                VK_PIPELINE_STAGE_TRANSFER_BIT;
            dependencies[1].dstAccessMask =
                VK_ACCESS_TRANSFER_READ_BIT;
        }
        else if (desc.colorFinalLayout ==
            VK_IMAGE_LAYOUT_PRESENT_SRC_KHR)
        {
            dependencies[1].dstStageMask =
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
            dependencies[1].dstAccessMask = 0U;
        }
        else
        {
            dependencies[1].dstStageMask =
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            dependencies[1].dstAccessMask =
                static_cast<VkAccessFlags>(
                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
                );
        }

        if (hasDepth)
        {
            if (desc.depthFinalLayout ==
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL)
            {
                dependencies[1].dstStageMask |=
                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
                dependencies[1].dstAccessMask |=
                    VK_ACCESS_SHADER_READ_BIT;
            }
            else
            {
                dependencies[1].dstStageMask |=
                    static_cast<VkPipelineStageFlags>(
                        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT
                    );
                dependencies[1].dstAccessMask |=
                    static_cast<VkAccessFlags>(
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
                    );
            }
        }

        dependencies[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

        VkAttachmentDescription attachments[2]{
            colorAttachment,
            depthAttachment
        };

        VkRenderPassCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        info.attachmentCount = hasDepth ? 2U : 1U;
        info.pAttachments = attachments;
        info.subpassCount = 1U;
        info.pSubpasses = &subpass;
        info.dependencyCount = 2U;
        info.pDependencies = dependencies;

        VkRenderPass renderPass = VK_NULL_HANDLE;
        const VkResult result = vkCreateRenderPass(
            context.GetDevice(),
            &info,
            nullptr,
            &renderPass
        );

        if (result != VK_SUCCESS)
        {
            error = RenderPassVkError("vkCreateRenderPass", result);
            return false;
        }

        m_context = &context;
        m_renderPass = renderPass;
        m_desc = desc;
        return true;
    }

    void VulkanRenderPass::Shutdown() noexcept
    {
        if (m_renderPass != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroyRenderPass(
                m_context->GetDevice(),
                m_renderPass,
                nullptr
            );
        }

        m_context = nullptr;
        m_renderPass = VK_NULL_HANDLE;
        m_desc = {};
    }

    bool VulkanRenderPass::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_renderPass != VK_NULL_HANDLE;
    }

    bool VulkanRenderPass::IsCompatibleWith(
        const VulkanContext& context
    ) const noexcept
    {
        return m_context == &context;
    }

    VkRenderPass VulkanRenderPass::GetHandle() const noexcept
    {
        return m_renderPass;
    }

    VkFormat VulkanRenderPass::GetColorFormat() const noexcept
    {
        return m_desc.colorFormat;
    }

    VkImageLayout VulkanRenderPass::GetColorFinalLayout() const noexcept
    {
        return m_desc.colorFinalLayout;
    }

    VkFormat VulkanRenderPass::GetDepthFormat() const noexcept
    {
        return m_desc.depthFormat;
    }

    VkImageLayout VulkanRenderPass::GetDepthFinalLayout() const noexcept
    {
        return m_desc.depthFinalLayout;
    }

    bool VulkanRenderPass::HasDepthAttachment() const noexcept
    {
        return m_desc.depthFormat != VK_FORMAT_UNDEFINED;
    }

    std::uint32_t VulkanRenderPass::GetAttachmentCount() const noexcept
    {
        return HasDepthAttachment() ? 2U : 1U;
    }

    VulkanFramebuffer::~VulkanFramebuffer()
    {
        Shutdown();
    }

    VulkanFramebuffer::VulkanFramebuffer(
        VulkanFramebuffer&& other
    ) noexcept
    {
        MoveFrom(std::move(other));
    }

    VulkanFramebuffer& VulkanFramebuffer::operator=(
        VulkanFramebuffer&& other
    ) noexcept
    {
        if (this != &other)
        {
            Shutdown();
            MoveFrom(std::move(other));
        }

        return *this;
    }

    void VulkanFramebuffer::MoveFrom(VulkanFramebuffer&& other) noexcept
    {
        m_context = std::exchange(other.m_context, nullptr);
        m_framebuffer =
            std::exchange(other.m_framebuffer, VK_NULL_HANDLE);
        m_extent = other.m_extent;
        other.m_extent = {};
    }

    bool VulkanFramebuffer::Initialize(
        VulkanContext& context,
        const VulkanRenderPass& renderPass,
        std::span<const VkImageView> attachments,
        VkExtent2D extent,
        std::uint32_t layers,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan framebuffer is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized() ||
            !renderPass.IsInitialized() ||
            !renderPass.IsCompatibleWith(context))
        {
            error = "Framebuffer requires a render pass from the supplied initialized context.";
            return false;
        }

        if (attachments.size() != renderPass.GetAttachmentCount())
        {
            error = "Framebuffer attachment count does not match the render pass.";
            return false;
        }

        for (VkImageView attachment : attachments)
        {
            if (attachment == VK_NULL_HANDLE)
            {
                error = "Framebuffer attachment views must not be null.";
                return false;
            }
        }

        if (extent.width == 0U ||
            extent.height == 0U ||
            layers == 0U)
        {
            error = "Framebuffer dimensions and layer count must be nonzero.";
            return false;
        }

        const VkPhysicalDeviceLimits& limits =
            context.GetPhysicalDeviceProperties().limits;

        if (extent.width > limits.maxFramebufferWidth ||
            extent.height > limits.maxFramebufferHeight ||
            layers > limits.maxFramebufferLayers)
        {
            error = "Framebuffer dimensions exceed physical-device limits.";
            return false;
        }

        VkFramebufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        info.renderPass = renderPass.GetHandle();
        info.attachmentCount =
            static_cast<std::uint32_t>(attachments.size());
        info.pAttachments = attachments.data();
        info.width = extent.width;
        info.height = extent.height;
        info.layers = layers;

        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        const VkResult result = vkCreateFramebuffer(
            context.GetDevice(),
            &info,
            nullptr,
            &framebuffer
        );

        if (result != VK_SUCCESS)
        {
            error = RenderPassVkError("vkCreateFramebuffer", result);
            return false;
        }

        m_context = &context;
        m_framebuffer = framebuffer;
        m_extent = extent;
        return true;
    }

    void VulkanFramebuffer::Shutdown() noexcept
    {
        if (m_framebuffer != VK_NULL_HANDLE &&
            m_context != nullptr &&
            m_context->IsInitialized())
        {
            vkDestroyFramebuffer(
                m_context->GetDevice(),
                m_framebuffer,
                nullptr
            );
        }

        m_context = nullptr;
        m_framebuffer = VK_NULL_HANDLE;
        m_extent = {};
    }

    bool VulkanFramebuffer::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_framebuffer != VK_NULL_HANDLE;
    }

    VkFramebuffer VulkanFramebuffer::GetHandle() const noexcept
    {
        return m_framebuffer;
    }

    VkExtent2D VulkanFramebuffer::GetExtent() const noexcept
    {
        return m_extent;
    }
}
