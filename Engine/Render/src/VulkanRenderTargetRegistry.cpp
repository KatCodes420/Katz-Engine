#include <Katz/Render/VulkanRenderTargetRegistry.hpp>

#include <array>
#include <exception>
#include <limits>
#include <span>
#include <utility>

namespace Katz::Render
{
    VulkanRenderTargetRegistry::~VulkanRenderTargetRegistry()
    {
        Shutdown();
    }

    bool VulkanRenderTargetRegistry::Initialize(
        VulkanContext& context,
        VulkanTextureRegistry& textures,
        std::uint32_t maximumRenderTargetCount,
        std::string& error
    )
    {
        error.clear();

        if (IsInitialized())
        {
            error = "Vulkan render target registry is already initialized.";
            return false;
        }

        Shutdown();

        if (!context.IsInitialized() || !textures.IsInitialized())
        {
            error = "Render target registry requires an initialized Vulkan context and texture registry.";
            return false;
        }

        m_context = &context;
        m_textures = &textures;
        m_maximumRenderTargetCount = maximumRenderTargetCount;

        return true;
    }

    void VulkanRenderTargetRegistry::Shutdown() noexcept
    {
        if (m_context != nullptr && m_context->IsInitialized())
        {
            std::string ignoredError;
            (void)m_context->WaitGraphicsQueueIdle(ignoredError);
        }

        for (RenderTargetSlot& slot : m_slots)
        {
            if (!slot.active)
            {
                continue;
            }

            // Destroy the framebuffer before its render pass and image views.
            slot.framebuffer.Shutdown();
            slot.renderPass.Shutdown();

            if (m_textures != nullptr && m_textures->IsInitialized())
            {
                std::string ignoredError;

                if (slot.desc.depthAttachment.IsValid())
                {
                    (void)m_textures->ReleaseReference(
                        slot.desc.depthAttachment,
                        ignoredError
                    );
                }

                (void)m_textures->ReleaseReference(
                    slot.desc.colorAttachment,
                    ignoredError
                );
            }

            slot.active = false;
            slot.desc = {};
            slot.generation = NextGeneration(slot.generation);
        }

        m_slots.clear();
        m_freeSlots.clear();

        m_context = nullptr;
        m_textures = nullptr;
        m_maximumRenderTargetCount = 0U;
    }

    bool VulkanRenderTargetRegistry::IsInitialized() const noexcept
    {
        return m_context != nullptr &&
            m_context->IsInitialized() &&
            m_textures != nullptr &&
            m_textures->IsInitialized();
    }

    std::uint32_t VulkanRenderTargetRegistry::NextGeneration(
        std::uint32_t generation
    ) noexcept
    {
        ++generation;

        if (generation == 0U)
        {
            generation = 1U;
        }

        return generation;
    }

    bool VulkanRenderTargetRegistry::IsHandleValid(
        RenderTargetHandle handle
    ) const noexcept
    {
        return handle.IsValid() &&
            static_cast<std::size_t>(handle.index) < m_slots.size() &&
            m_slots[handle.index].active &&
            m_slots[handle.index].generation == handle.generation;
    }

    RenderTargetCreateResult
    VulkanRenderTargetRegistry::CreateRenderTarget(
        const RenderTargetDesc& desc,
        VkImageLayout colorFinalLayout
    )
    {
        if (!IsInitialized())
        {
            return {
                {},
                "Cannot create a render target before registry initialization."
            };
        }

        if (!m_textures->IsTextureValid(desc.colorAttachment))
        {
            return {
                {},
                "Render target requires a valid color attachment."
            };
        }

        const std::optional<TextureDesc> colorDesc =
            m_textures->GetTextureDesc(desc.colorAttachment);

        const VulkanImage* colorImage =
            m_textures->GetNativeImage(desc.colorAttachment);

        if (!colorDesc.has_value() ||
            colorImage == nullptr ||
            !colorImage->IsInitialized() ||
            !colorImage->IsCompatibleWith(*m_context))
        {
            return {
                {},
                "Render target color attachment is not a compatible Vulkan image."
            };
        }

        if (colorDesc->format == TextureFormat::Depth32_Float ||
            colorImage->GetAspect() != VK_IMAGE_ASPECT_COLOR_BIT)
        {
            return {
                {},
                "Color attachment must use a color texture format."
            };
        }

        if ((colorImage->GetUsage() &
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0U)
        {
            return {
                {},
                "Color attachment image was not created with color-attachment usage."
            };
        }

        const bool hasDepth = desc.depthAttachment.IsValid();

        if (desc.sampledDepthAttachment && !hasDepth)
        {
            return {
                {},
                "A sampled depth attachment requires a valid depth texture."
            };
        }

        if (!hasDepth && desc.depthAttachment != TextureHandle{})
        {
            return {
                {},
                "Render target depth attachment handle is malformed."
            };
        }

        const TextureDesc* depthDesc = nullptr;
        const VulkanImage* depthImage = nullptr;
        std::optional<TextureDesc> storedDepthDesc;

        if (hasDepth)
        {
            if (!m_textures->IsTextureValid(desc.depthAttachment))
            {
                return {
                    {},
                    "Render target depth attachment handle is invalid."
                };
            }

            storedDepthDesc =
                m_textures->GetTextureDesc(desc.depthAttachment);

            depthImage =
                m_textures->GetNativeImage(desc.depthAttachment);

            if (!storedDepthDesc.has_value() ||
                depthImage == nullptr ||
                !depthImage->IsInitialized() ||
                !depthImage->IsCompatibleWith(*m_context))
            {
                return {
                    {},
                    "Render target depth attachment is not a compatible Vulkan image."
                };
            }

            depthDesc = &*storedDepthDesc;

            if (depthDesc->format != TextureFormat::Depth32_Float ||
                depthImage->GetFormat() != VK_FORMAT_D32_SFLOAT ||
                depthImage->GetAspect() != VK_IMAGE_ASPECT_DEPTH_BIT)
            {
                return {
                    {},
                    "Depth attachment must use Depth32_Float format."
                };
            }

            if ((depthImage->GetUsage() &
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0U)
            {
                return {
                    {},
                    "Depth attachment image was not created with depth-attachment usage."
                };
            }

            if (depthDesc->width != colorDesc->width ||
                depthDesc->height != colorDesc->height)
            {
                return {
                    {},
                    "Color and depth attachments must have matching dimensions."
                };
            }
        }

        if (colorImage->GetView() == VK_NULL_HANDLE ||
            (hasDepth && depthImage->GetView() == VK_NULL_HANDLE))
        {
            return {
                {},
                "Render target attachment image views must not be null."
            };
        }

        bool colorReferenceAcquired = false;
        bool depthReferenceAcquired = false;

        const auto releaseReferences = [&]()
        {
            std::string ignoredError;

            if (depthReferenceAcquired)
            {
                (void)m_textures->ReleaseReference(
                    desc.depthAttachment,
                    ignoredError
                );
            }

            if (colorReferenceAcquired)
            {
                (void)m_textures->ReleaseReference(
                    desc.colorAttachment,
                    ignoredError
                );
            }
        };

        std::string error;

        if (!m_textures->AcquireReference(
            desc.colorAttachment,
            error
        ))
        {
            return {{}, error};
        }

        colorReferenceAcquired = true;

        if (hasDepth)
        {
            if (!m_textures->AcquireReference(
                desc.depthAttachment,
                error
            ))
            {
                releaseReferences();
                return {{}, error};
            }

            depthReferenceAcquired = true;
        }

        VulkanRenderPass renderPass;
        VulkanFramebuffer framebuffer;

        VulkanRenderPassDesc renderPassDesc{};
        renderPassDesc.colorFormat = colorImage->GetFormat();
        renderPassDesc.colorLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        renderPassDesc.colorInitialLayout =
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        renderPassDesc.colorFinalLayout = colorFinalLayout;

        if (hasDepth)
        {
            renderPassDesc.depthFormat = depthImage->GetFormat();
            renderPassDesc.depthLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            renderPassDesc.depthStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
            renderPassDesc.depthInitialLayout =
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            renderPassDesc.depthFinalLayout =
                desc.sampledDepthAttachment
                    ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                    : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        }

        if (!renderPass.Initialize(*m_context, renderPassDesc, error))
        {
            releaseReferences();
            return {{}, error};
        }

        const std::array<VkImageView, 2U> attachmentViews{
            colorImage->GetView(),
            hasDepth ? depthImage->GetView() : VK_NULL_HANDLE
        };

        const std::size_t attachmentCount = hasDepth ? 2U : 1U;

        if (!framebuffer.Initialize(
            *m_context,
            renderPass,
            std::span<const VkImageView>(
                attachmentViews.data(),
                attachmentCount
            ),
            VkExtent2D{colorDesc->width, colorDesc->height},
            1U,
            error
        ))
        {
            releaseReferences();
            return {{}, error};
        }

        try
        {
            std::uint32_t index = RenderTargetHandle::InvalidIndex;
            const bool reusingSlot = !m_freeSlots.empty();

            if (reusingSlot)
            {
                index = m_freeSlots.back();
            }
            else
            {
                if (m_maximumRenderTargetCount != 0U &&
                    m_slots.size() >=
                        static_cast<std::size_t>(m_maximumRenderTargetCount))
                {
                    releaseReferences();
                    return {
                        {},
                        "Configured render target capacity exhausted."
                    };
                }

                if (m_slots.size() >=
                    static_cast<std::size_t>(
                        RenderTargetHandle::InvalidIndex
                    ))
                {
                    releaseReferences();
                    return {
                        {},
                        "Render target handle capacity exhausted."
                    };
                }

                index = static_cast<std::uint32_t>(m_slots.size());
                m_slots.emplace_back();
            }

            RenderTargetSlot& slot = m_slots[index];

            slot.desc = desc;
            slot.renderPass = std::move(renderPass);
            slot.framebuffer = std::move(framebuffer);
            slot.active = true;

            if (reusingSlot)
            {
                m_freeSlots.pop_back();
            }

            return {
                RenderTargetHandle{index, slot.generation},
                {}
            };
        }
        catch (const std::exception& exception)
        {
            releaseReferences();

            return {
                {},
                std::string("Render target creation failed: ") +
                    exception.what()
            };
        }
    }

    bool VulkanRenderTargetRegistry::DestroyRenderTarget(
        RenderTargetHandle handle,
        std::string& error
    )
    {
        error.clear();

        if (!IsInitialized())
        {
            error = "Cannot destroy a render target before registry initialization.";
            return false;
        }

        if (!IsHandleValid(handle))
        {
            error = "Invalid or stale render target handle.";
            return false;
        }

        RenderTargetSlot& slot = m_slots[handle.index];

        if (m_textures->GetReferenceCount(slot.desc.colorAttachment) == 0U ||
            (slot.desc.depthAttachment.IsValid() &&
             m_textures->GetReferenceCount(slot.desc.depthAttachment) == 0U))
        {
            error = "Render target attachment reference tracking is inconsistent.";
            return false;
        }

        try
        {
            m_freeSlots.push_back(handle.index);
        }
        catch (const std::exception& exception)
        {
            error = std::string("Could not release render target slot: ") +
                exception.what();
            return false;
        }

        // Image views must outlive the framebuffer that references them.
        slot.framebuffer.Shutdown();
        slot.renderPass.Shutdown();

        std::string ignoredError;

        if (slot.desc.depthAttachment.IsValid())
        {
            (void)m_textures->ReleaseReference(
                slot.desc.depthAttachment,
                ignoredError
            );
        }

        (void)m_textures->ReleaseReference(
            slot.desc.colorAttachment,
            ignoredError
        );

        slot.active = false;
        slot.desc = {};
        slot.generation = NextGeneration(slot.generation);

        return true;
    }

    bool VulkanRenderTargetRegistry::IsRenderTargetValid(
        RenderTargetHandle handle
    ) const noexcept
    {
        return IsInitialized() && IsHandleValid(handle);
    }

    std::optional<RenderTargetDesc>
    VulkanRenderTargetRegistry::GetRenderTargetDesc(
        RenderTargetHandle handle
    ) const noexcept
    {
        if (!IsInitialized() || !IsHandleValid(handle))
        {
            return std::nullopt;
        }

        return m_slots[handle.index].desc;
    }

    VulkanRenderPass* VulkanRenderTargetRegistry::GetNativeRenderPass(
        RenderTargetHandle handle
    ) noexcept
    {
        return IsRenderTargetValid(handle)
            ? &m_slots[handle.index].renderPass
            : nullptr;
    }

    const VulkanRenderPass*
    VulkanRenderTargetRegistry::GetNativeRenderPass(
        RenderTargetHandle handle
    ) const noexcept
    {
        return IsRenderTargetValid(handle)
            ? &m_slots[handle.index].renderPass
            : nullptr;
    }

    VulkanFramebuffer*
    VulkanRenderTargetRegistry::GetNativeFramebuffer(
        RenderTargetHandle handle
    ) noexcept
    {
        return IsRenderTargetValid(handle)
            ? &m_slots[handle.index].framebuffer
            : nullptr;
    }

    const VulkanFramebuffer*
    VulkanRenderTargetRegistry::GetNativeFramebuffer(
        RenderTargetHandle handle
    ) const noexcept
    {
        return IsRenderTargetValid(handle)
            ? &m_slots[handle.index].framebuffer
            : nullptr;
    }

    VkExtent2D VulkanRenderTargetRegistry::GetExtent(
        RenderTargetHandle handle
    ) const noexcept
    {
        if (!IsRenderTargetValid(handle))
        {
            return {};
        }

        return m_slots[handle.index].framebuffer.GetExtent();
    }

    std::size_t
    VulkanRenderTargetRegistry::GetActiveRenderTargetCount() const noexcept
    {
        std::size_t count = 0U;

        for (const RenderTargetSlot& slot : m_slots)
        {
            if (slot.active)
            {
                ++count;
            }
        }

        return count;
    }
}
