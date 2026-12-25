#include <Katz/Render/VulkanRenderDevice.hpp>
#include <Katz/Render/VulkanRenderTargetRegistry.hpp>

#include <cstdlib>
#include <iostream>
#include <string>

namespace
{
    bool Check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::cerr << "[FAIL] " << message << '\n';
            return false;
        }

        return true;
    }

    bool CheckOperation(
        bool result,
        const std::string& error,
        const char* message
    )
    {
        if (!result)
        {
            std::cerr << "[FAIL] " << message << '\n';

            if (!error.empty())
            {
                std::cerr << error << '\n';
            }

            return false;
        }

        return true;
    }
}

int main()
{
    using namespace Katz::Render;

    std::string error;

    VulkanContext context;
    VulkanContextDesc contextDesc{};
    contextDesc.applicationName = "Katz Vulkan Render Target Registry Tests";
    contextDesc.engineName = "Katz Engine";

    if (!CheckOperation(
        context.Initialize(contextDesc, error),
        error,
        "Vulkan context initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanTextureRegistry textures;

    if (!CheckOperation(
        textures.Initialize(context, 4U * 1024U * 1024U, 256U, error),
        error,
        "Texture registry initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanRenderTargetRegistry registry;

    if (!CheckOperation(
        registry.Initialize(context, textures, 2U, error),
        error,
        "Render target registry initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        registry.IsInitialized() &&
        registry.GetActiveRenderTargetCount() == 0U,
        "New render target registry should be initialized and empty."
    ))
    {
        return EXIT_FAILURE;
    }

    TextureDesc colorDesc{};
    colorDesc.width = 64U;
    colorDesc.height = 64U;
    colorDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult color = textures.CreateTexture(colorDesc);

    if (!Check(
        color.Succeeded(),
        "Color attachment texture creation should succeed."
    ))
    {
        std::cerr << color.error << '\n';
        return EXIT_FAILURE;
    }

    TextureDesc depthDesc{};
    depthDesc.width = 64U;
    depthDesc.height = 64U;
    depthDesc.format = TextureFormat::Depth32_Float;

    const TextureCreateResult depth = textures.CreateTexture(depthDesc);

    if (!Check(
        depth.Succeeded(),
        "Depth attachment texture creation should succeed."
    ))
    {
        std::cerr << depth.error << '\n';
        return EXIT_FAILURE;
    }

    TextureDesc mismatchedDepthDesc = depthDesc;
    mismatchedDepthDesc.width = 32U;

    const TextureCreateResult mismatchedDepth =
        textures.CreateTexture(mismatchedDepthDesc);

    if (!Check(
        mismatchedDepth.Succeeded(),
        "Mismatched depth texture setup should succeed."
    ))
    {
        std::cerr << mismatchedDepth.error << '\n';
        return EXIT_FAILURE;
    }

    // Reject invalid, stale, malformed, and incompatible attachments.
    RenderTargetDesc invalidColor{};
    if (!Check(
        !registry.CreateRenderTarget(invalidColor).Succeeded(),
        "Render targets with invalid color handles must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    RenderTargetDesc depthAsColor{};
    depthAsColor.colorAttachment = depth.handle;

    if (!Check(
        !registry.CreateRenderTarget(depthAsColor).Succeeded(),
        "Depth formats must be rejected as color attachments."
    ))
    {
        return EXIT_FAILURE;
    }

    RenderTargetDesc colorAsDepth{};
    colorAsDepth.colorAttachment = color.handle;
    colorAsDepth.depthAttachment = color.handle;

    if (!Check(
        !registry.CreateRenderTarget(colorAsDepth).Succeeded(),
        "Color formats must be rejected as depth attachments."
    ))
    {
        return EXIT_FAILURE;
    }

    RenderTargetDesc mismatchedTarget{};
    mismatchedTarget.colorAttachment = color.handle;
    mismatchedTarget.depthAttachment = mismatchedDepth.handle;

    if (!Check(
        !registry.CreateRenderTarget(mismatchedTarget).Succeeded(),
        "Color and depth attachments with different dimensions must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    RenderTargetDesc malformedDepth{};
    malformedDepth.colorAttachment = color.handle;
    malformedDepth.depthAttachment = TextureHandle{
        TextureHandle::InvalidIndex,
        1U
    };

    if (!Check(
        !registry.CreateRenderTarget(malformedDepth).Succeeded(),
        "Malformed depth attachment handles must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    // Create a valid color-plus-depth render target.
    RenderTargetDesc targetDesc{};
    targetDesc.colorAttachment = color.handle;
    targetDesc.depthAttachment = depth.handle;

    const RenderTargetCreateResult target =
        registry.CreateRenderTarget(targetDesc);

    if (!Check(
        target.Succeeded(),
        "Valid color and depth render target creation should succeed."
    ))
    {
        std::cerr << target.error << '\n';
        return EXIT_FAILURE;
    }

    const VulkanRenderPass* renderPass =
        registry.GetNativeRenderPass(target.handle);

    const VulkanFramebuffer* framebuffer =
        registry.GetNativeFramebuffer(target.handle);

    const VkExtent2D extent = registry.GetExtent(target.handle);

    if (!Check(
        registry.IsRenderTargetValid(target.handle) &&
        registry.GetActiveRenderTargetCount() == 1U &&
        renderPass != nullptr &&
        renderPass->IsInitialized() &&
        renderPass->HasDepthAttachment() &&
        renderPass->GetAttachmentCount() == 2U &&
        renderPass->GetColorFormat() == VK_FORMAT_R8G8B8A8_UNORM &&
        renderPass->GetDepthFormat() == VK_FORMAT_D32_SFLOAT &&
        framebuffer != nullptr &&
        framebuffer->IsInitialized() &&
        framebuffer->GetHandle() != VK_NULL_HANDLE &&
        extent.width == 64U &&
        extent.height == 64U,
        "Color/depth render target should own a compatible render pass and framebuffer."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto storedDesc = registry.GetRenderTargetDesc(target.handle);

    if (!Check(
        storedDesc.has_value() &&
        storedDesc->colorAttachment == color.handle &&
        storedDesc->depthAttachment == depth.handle,
        "Render target description should preserve its attachment handles."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        textures.GetReferenceCount(color.handle) == 1U &&
        textures.GetReferenceCount(depth.handle) == 1U &&
        !textures.DestroyTexture(color.handle, error) &&
        !textures.DestroyTexture(depth.handle, error),
        "Render target references must prevent attachment texture destruction."
    ))
    {
        return EXIT_FAILURE;
    }

    // Color-only render targets are supported.
    RenderTargetDesc colorOnlyDesc{};
    colorOnlyDesc.colorAttachment = color.handle;

    const RenderTargetCreateResult colorOnly =
        registry.CreateRenderTarget(colorOnlyDesc);

    if (!Check(
        colorOnly.Succeeded(),
        "Color-only render target creation should succeed."
    ))
    {
        std::cerr << colorOnly.error << '\n';
        return EXIT_FAILURE;
    }

    const VulkanRenderPass* colorOnlyPass =
        registry.GetNativeRenderPass(colorOnly.handle);

    if (!Check(
        colorOnlyPass != nullptr &&
        !colorOnlyPass->HasDepthAttachment() &&
        colorOnlyPass->GetAttachmentCount() == 1U &&
        textures.GetReferenceCount(color.handle) == 2U,
        "Color-only targets should own one attachment and acquire one texture reference."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.CreateRenderTarget(colorOnlyDesc).Succeeded(),
        "Render target creation beyond the configured capacity must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    // Destroying a target releases its image views and attachment references.
    if (!CheckOperation(
        registry.DestroyRenderTarget(target.handle, error),
        error,
        "Destroying a valid render target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.IsRenderTargetValid(target.handle) &&
        registry.GetNativeFramebuffer(target.handle) == nullptr &&
        !registry.GetRenderTargetDesc(target.handle).has_value() &&
        textures.GetReferenceCount(color.handle) == 1U &&
        textures.GetReferenceCount(depth.handle) == 0U,
        "Destroying a target should invalidate its handle and release its attachment references."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.DestroyRenderTarget(target.handle, error),
        "Destroying a stale render target handle must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    // The freed slot is reused with a new generation.
    const RenderTargetCreateResult replacement =
        registry.CreateRenderTarget(colorOnlyDesc);

    if (!Check(
        replacement.Succeeded() &&
        replacement.handle.index == target.handle.index &&
        replacement.handle.generation != target.handle.generation &&
        !registry.IsRenderTargetValid(target.handle) &&
        registry.IsRenderTargetValid(replacement.handle),
        "Reused render target slots must receive a new generation."
    ))
    {
        std::cerr << replacement.error << '\n';
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        registry.DestroyRenderTarget(colorOnly.handle, error),
        error,
        "Destroying the original color-only target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        registry.DestroyRenderTarget(replacement.handle, error),
        error,
        "Destroying the replacement target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        textures.GetReferenceCount(color.handle) == 0U &&
        textures.GetReferenceCount(depth.handle) == 0U,
        "Destroying all targets should release all attachment references."
    ))
    {
        return EXIT_FAILURE;
    }

    // Shutdown must also release references held by targets that remain active.
    const RenderTargetCreateResult shutdownTarget =
        registry.CreateRenderTarget(targetDesc);

    if (!Check(
        shutdownTarget.Succeeded(),
        "A target should be creatable before registry shutdown."
    ))
    {
        std::cerr << shutdownTarget.error << '\n';
        return EXIT_FAILURE;
    }

    registry.Shutdown();

    if (!Check(
        !registry.IsInitialized() &&
        registry.GetActiveRenderTargetCount() == 0U &&
        !registry.IsRenderTargetValid(shutdownTarget.handle) &&
        textures.GetReferenceCount(color.handle) == 0U &&
        textures.GetReferenceCount(depth.handle) == 0U,
        "Registry shutdown should destroy targets and release attachment references."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        textures.DestroyTexture(color.handle, error),
        error,
        "Color texture should be destroyable after target registry shutdown."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        textures.DestroyTexture(depth.handle, error),
        error,
        "Depth texture should be destroyable after target registry shutdown."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        textures.DestroyTexture(mismatchedDepth.handle, error),
        error,
        "Unattached depth texture should be destroyable."
    ))
    {
        return EXIT_FAILURE;
    }

    textures.Shutdown();
    context.Shutdown();

    // Verify that VulkanRenderDevice forwards target resource operations.
    VulkanRenderDevice device;
    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = "Katz Vulkan Render Target Device Tests";
    deviceDesc.maximumTextureBytes = 1024U * 1024U;
    deviceDesc.maximumTextureDimension2D = 128U;
    deviceDesc.maximumRenderTargetCount = 2U;

    if (!CheckOperation(
        device.Initialize(deviceDesc, error),
        error,
        "Vulkan render device initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const TextureCreateResult deviceColor =
        device.CreateTexture(colorDesc);

    if (!Check(
        deviceColor.Succeeded(),
        "Device color texture creation should succeed."
    ))
    {
        std::cerr << deviceColor.error << '\n';
        return EXIT_FAILURE;
    }

    RenderTargetDesc deviceTargetDesc{};
    deviceTargetDesc.colorAttachment = deviceColor.handle;

    const RenderTargetCreateResult deviceTarget =
        device.CreateRenderTarget(deviceTargetDesc);

    if (!Check(
        deviceTarget.Succeeded() &&
        device.IsRenderTargetValid(deviceTarget.handle),
        "Vulkan device should create and validate a render target."
    ))
    {
        std::cerr << deviceTarget.error << '\n';
        return EXIT_FAILURE;
    }

    const auto deviceStoredDesc =
        device.GetRenderTargetDesc(deviceTarget.handle);

    if (!Check(
        deviceStoredDesc.has_value() &&
        deviceStoredDesc->colorAttachment == deviceColor.handle &&
        !device.DestroyTexture(deviceColor.handle, error),
        "Device render target description and attachment lifetime should be preserved."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyRenderTarget(deviceTarget.handle, error),
        error,
        "Vulkan device should destroy a render target."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.IsRenderTargetValid(deviceTarget.handle),
        "Device should invalidate a destroyed render target."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyTexture(deviceColor.handle, error),
        error,
        "Device color texture should be destroyable after its target."
    ))
    {
        return EXIT_FAILURE;
    }

    device.Shutdown();

    std::cout
        << "[PASS] Vulkan render target registry, framebuffer ownership, "
           "attachment validation, references, capacity, generation handles, "
           "shutdown, and render device integration.\n";

    return EXIT_SUCCESS;
}
