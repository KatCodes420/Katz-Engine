#include <Katz/Render/VulkanRenderDevice.hpp>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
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

    VulkanRenderDevice device;
    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = "Katz Vulkan Render Commands Tests";
    deviceDesc.maximumTextureBytes = 1024U * 1024U;
    deviceDesc.maximumTextureDimension2D = 128U;
    deviceDesc.maximumRenderTargetCount = 4U;

    if (!CheckOperation(
        device.Initialize(deviceDesc, error),
        error,
        "Vulkan render device initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    TextureDesc colorDesc{};
    colorDesc.width = 32U;
    colorDesc.height = 24U;
    colorDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult color = device.CreateTexture(colorDesc);

    if (!Check(
        color.Succeeded(),
        "Color texture creation should succeed."
    ))
    {
        std::cerr << color.error << '\n';
        return EXIT_FAILURE;
    }

    TextureDesc depthDesc{};
    depthDesc.width = colorDesc.width;
    depthDesc.height = colorDesc.height;
    depthDesc.format = TextureFormat::Depth32_Float;

    const TextureCreateResult depth = device.CreateTexture(depthDesc);

    if (!Check(
        depth.Succeeded(),
        "Depth texture creation should succeed."
    ))
    {
        std::cerr << depth.error << '\n';
        return EXIT_FAILURE;
    }

    RenderTargetDesc targetDesc{};
    targetDesc.colorAttachment = color.handle;
    targetDesc.depthAttachment = depth.handle;

    const RenderTargetCreateResult target =
        device.CreateRenderTarget(targetDesc);

    if (!Check(
        target.Succeeded(),
        "Color/depth render target creation should succeed."
    ))
    {
        std::cerr << target.error << '\n';
        return EXIT_FAILURE;
    }

    RenderTargetDesc colorOnlyDesc{};
    colorOnlyDesc.colorAttachment = color.handle;

    const RenderTargetCreateResult colorOnly =
        device.CreateRenderTarget(colorOnlyDesc);

    if (!Check(
        colorOnly.Succeeded(),
        "Color-only render target creation should succeed."
    ))
    {
        std::cerr << colorOnly.error << '\n';
        return EXIT_FAILURE;
    }

    const RenderViewport validViewport{
        2.0F, 2.0F, 16.0F, 12.0F, 0.0F, 1.0F
    };

    const ScissorRect validScissor{
        1, 2, 18U, 16U
    };

    const ClearColorValue validColor{
        0.1F, 0.2F, 0.3F, 1.0F
    };

    // Render commands must be rejected outside an active frame.
    if (!Check(
        !device.BindRenderTarget(target.handle, error) &&
        !device.SetViewport(validViewport, error) &&
        !device.SetScissor(validScissor, error) &&
        !device.ClearColor(validColor, error) &&
        !device.ClearDepth(1.0F, error),
        "Render commands outside a frame must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BeginFrame(error),
        error,
        "Beginning a render frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.SetViewport(validViewport, error) &&
        !device.SetScissor(validScissor, error) &&
        !device.ClearColor(validColor, error) &&
        !device.ClearDepth(1.0F, error),
        "Viewport, scissor, and clear commands require a bound target."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindRenderTarget(target.handle, error),
        error,
        "Binding a valid color/depth render target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.BindRenderTarget({}, error),
        "Invalid render target handles must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    // Invalid viewport values.
    if (!Check(
        !device.SetViewport(
            RenderViewport{0.0F, 0.0F, 0.0F, 4.0F, 0.0F, 1.0F},
            error
        ),
        "Zero-width viewports must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.SetViewport(
            RenderViewport{
                0.0F, 0.0F,
                std::numeric_limits<float>::quiet_NaN(),
                4.0F, 0.0F, 1.0F
            },
            error
        ),
        "Non-finite viewport values must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.SetViewport(
            RenderViewport{24.0F, 0.0F, 12.0F, 4.0F, 0.0F, 1.0F},
            error
        ),
        "Viewports extending beyond the attachment must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.SetViewport(validViewport, error),
        error,
        "A valid viewport should be recorded."
    ))
    {
        return EXIT_FAILURE;
    }

    // Invalid scissor rectangles.
    if (!Check(
        !device.SetScissor(ScissorRect{0, 0, 0U, 4U}, error),
        "Zero-width scissor rectangles must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.SetScissor(ScissorRect{-1, 0, 4U, 4U}, error),
        "Negative scissor origins must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.SetScissor(ScissorRect{30, 0, 4U, 4U}, error),
        "Scissor rectangles extending beyond the target must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.SetScissor(validScissor, error),
        error,
        "A valid scissor rectangle should be recorded."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.ClearColor(
            ClearColorValue{1.1F, 0.0F, 0.0F, 1.0F},
            error
        ),
        "Out-of-range clear color components must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.ClearColor(
            ClearColorValue{
                std::numeric_limits<float>::quiet_NaN(),
                0.0F, 0.0F, 1.0F
            },
            error
        ),
        "Non-finite clear color components must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.ClearColor(validColor, error),
        error,
        "A valid color clear should be recorded."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.ClearDepth(1.1F, error),
        "Out-of-range depth values must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.ClearDepth(1.0F, error),
        error,
        "A valid depth clear should be recorded."
    ))
    {
        return EXIT_FAILURE;
    }

    // Resource modification is forbidden while a frame records references.
    if (!Check(
        !device.DestroyRenderTarget(target.handle, error) &&
        !device.DestroyTexture(color.handle, error),
        "Targets and attachments must not be destroyed during a frame."
    ))
    {
        return EXIT_FAILURE;
    }

    // Switching targets ends the previous render pass and starts another.
    if (!CheckOperation(
        device.BindRenderTarget(colorOnly.handle, error),
        error,
        "Switching to a color-only render target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.ClearDepth(1.0F, error),
        "Depth clears must fail for color-only targets."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.ClearColor(validColor, error),
        error,
        "Color clear on a color-only target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.EndFrame(error),
        error,
        "EndFrame should close the active render pass and submit."
    ))
    {
        return EXIT_FAILURE;
    }

    const RenderFrameStats firstStats = device.GetLastFrameStats();

    if (!Check(
        firstStats.commandCount == 7U &&
        firstStats.clearCallCount == 3U,
        "Frame statistics should count target bindings, dynamic state, and clears."
    ))
    {
        std::cerr
            << "Observed command count: " << firstStats.commandCount
            << ", clear count: " << firstStats.clearCallCount << '\n';
        return EXIT_FAILURE;
    }

    // Abort while a render pass is active. The command buffer is discarded.
    if (!CheckOperation(
        device.BeginFrame(error),
        error,
        "A second frame should begin after submission."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindRenderTarget(target.handle, error),
        error,
        "Binding a target in the second frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindRenderTarget(colorOnly.handle, error),
        error,
        "Switching targets in the second frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.AbortFrame(error),
        error,
        "Aborting a frame inside a render pass should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const RenderFrameStats afterAbort = device.GetLastFrameStats();

    if (!Check(
        afterAbort.commandCount == firstStats.commandCount &&
        afterAbort.clearCallCount == firstStats.clearCallCount,
        "Aborted frame statistics must not replace the last submitted frame."
    ))
    {
        return EXIT_FAILURE;
    }

    // The device must be reusable after aborting an active render pass.
    if (!CheckOperation(
        device.BeginFrame(error),
        error,
        "A new frame should begin after abort."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindRenderTarget(target.handle, error),
        error,
        "Render target binding should work after abort."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.EndFrame(error),
        error,
        "A frame should submit successfully after abort recovery."
    ))
    {
        return EXIT_FAILURE;
    }

    const RenderFrameStats recoveredStats = device.GetLastFrameStats();

    if (!Check(
        recoveredStats.commandCount == 1U &&
        recoveredStats.clearCallCount == 0U,
        "Recovered frame statistics should describe only its own commands."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyRenderTarget(colorOnly.handle, error),
        error,
        "Color-only target destruction should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyRenderTarget(target.handle, error),
        error,
        "Color/depth target destruction should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyTexture(color.handle, error),
        error,
        "Color texture destruction should succeed after targets are destroyed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyTexture(depth.handle, error),
        error,
        "Depth texture destruction should succeed after targets are destroyed."
    ))
    {
        return EXIT_FAILURE;
    }

    device.Shutdown();

    std::cout
        << "[PASS] Vulkan render-pass binding, target switching, viewport, "
           "scissor, explicit clears, frame statistics, abort recovery, "
           "and resource lifetime.\n";

    return EXIT_SUCCESS;
}
