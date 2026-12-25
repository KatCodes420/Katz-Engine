#include <Katz/Math/Camera.hpp>
#include <Katz/Render/FrameRenderer.hpp>
#include <Katz/Render/Material.hpp>
#include <Katz/Render/Mesh.hpp>
#include <Katz/Render/NullRenderDevice.hpp>
#include <Katz/Render/Renderable.hpp>
#include <Katz/Render/Scene.hpp>

#include <array>
#include <cstddef>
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
}

int main()
{
    using namespace Katz::Render;

    NullRenderDevice device;
    std::string error;

    RenderDeviceDesc deviceDesc;
    deviceDesc.applicationName = "Katz Frame Renderer Tests";

    if (!Check(
        device.Initialize(deviceDesc, error),
        "Render device initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        device.AbortFrame(error),
        "Aborting when no frame is active should be safe."
    ))
    {
        return EXIT_FAILURE;
    }

    // Camera uniform buffer.
    BufferDesc cameraBufferDesc;
    cameraBufferDesc.sizeBytes = sizeof(CameraUniformData);
    cameraBufferDesc.usage = BufferUsage::Uniform;
    cameraBufferDesc.dynamic = true;

    const auto cameraBuffer = device.CreateBuffer(cameraBufferDesc);

    if (!Check(
        cameraBuffer.Succeeded(),
        "Camera uniform buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Color-only render target.
    TextureDesc colorTextureDesc;
    colorTextureDesc.width = 8U;
    colorTextureDesc.height = 8U;
    colorTextureDesc.format = TextureFormat::RGBA8_UNorm;

    const auto colorTexture = device.CreateTexture(colorTextureDesc);

    if (!Check(
        colorTexture.Succeeded(),
        "Color texture creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    RenderTargetDesc targetDesc;
    targetDesc.colorAttachment = colorTexture.handle;

    const auto target = device.CreateRenderTarget(targetDesc);

    if (!Check(
        target.Succeeded(),
        "Render target creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Minimal graphics pipeline with no descriptor sets.
    const std::array<std::byte, 16U> shaderBytecode{
        std::byte{0x03}, std::byte{0x02},
        std::byte{0x23}, std::byte{0x07},
        std::byte{0x00}, std::byte{0x00},
        std::byte{0x01}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00},
        std::byte{0x01}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00}
    };

    ShaderDesc vertexShaderDesc;
    vertexShaderDesc.stage = ShaderStage::Vertex;

    ShaderDesc fragmentShaderDesc;
    fragmentShaderDesc.stage = ShaderStage::Fragment;

    const auto vertexShader =
        device.CreateShader(vertexShaderDesc, shaderBytecode);
    const auto fragmentShader =
        device.CreateShader(fragmentShaderDesc, shaderBytecode);

    if (!Check(
        vertexShader.Succeeded() && fragmentShader.Succeeded(),
        "Vertex and fragment shader creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.vertexShader = vertexShader.handle;
    pipelineDesc.fragmentShader = fragmentShader.handle;

    const auto pipeline = device.CreateGraphicsPipeline(pipelineDesc);

    if (!Check(
        pipeline.Succeeded(),
        "Graphics pipeline creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    MaterialDesc materialDesc;
    materialDesc.pipeline = pipeline.handle;

    const auto material = Material::Create(
        device,
        materialDesc,
        error
    );

    if (!Check(
        material.has_value(),
        "Material creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // A simple non-indexed triangle mesh.
    BufferDesc vertexBufferDesc;
    vertexBufferDesc.sizeBytes = 3U * 3U * sizeof(float);
    vertexBufferDesc.usage = BufferUsage::Vertex;

    const auto vertexBuffer = device.CreateBuffer(vertexBufferDesc);

    if (!Check(
        vertexBuffer.Succeeded(),
        "Vertex buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    MeshDesc meshDesc;
    meshDesc.vertexBuffer = vertexBuffer.handle;
    meshDesc.vertexCount = 3U;
    meshDesc.vertexStrideBytes = 3U * sizeof(float);

    const auto mesh = Mesh::Create(device, meshDesc, error);

    if (!Check(
        mesh.has_value(),
        "Mesh creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    RenderableDesc renderableDesc;
    renderableDesc.mesh = *mesh;
    renderableDesc.material = *material;

    const auto renderable = Renderable::Create(
        device,
        renderableDesc,
        error
    );

    if (!Check(
        renderable.has_value(),
        "Renderable creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    Scene scene(device);

    if (!Check(
        scene.Submit(*renderable, error),
        "Scene should accept a valid renderable."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        scene.Size() == 1U && !scene.IsEmpty(),
        "Scene should report its submitted renderable."
    ))
    {
        return EXIT_FAILURE;
    }

    // Camera and frame renderer.
    Katz::Math::CameraDesc cameraDesc;
    const auto camera = Katz::Math::Camera::Create(cameraDesc, error);

    if (!Check(
        camera.has_value(),
        "Default camera description should create a valid camera."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const auto frameRenderer = FrameRenderer::Create(
        device,
        cameraBuffer.handle,
        0U,
        error
    );

    if (!Check(
        frameRenderer.has_value(),
        "Frame renderer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    FrameRenderDesc frameDesc;
    frameDesc.renderTarget = target.handle;
    frameDesc.viewport.width = 8.0F;
    frameDesc.viewport.height = 8.0F;
    frameDesc.scissor.width = 8U;
    frameDesc.scissor.height = 8U;

    if (!Check(
        frameRenderer->Render(scene, *camera, frameDesc, error),
        "A complete scene frame should render successfully."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    RenderFrameStats stats = device.GetLastFrameStats();

    if (!Check(
        stats.drawCallCount == 1U &&
        stats.clearCallCount == 1U,
        "Successful frame should record one draw and one color clear."
    ))
    {
        return EXIT_FAILURE;
    }

    // Invalid target is rejected before beginning a frame.
    FrameRenderDesc invalidTargetDesc = frameDesc;
    invalidTargetDesc.renderTarget = {};

    const std::uint64_t frameBeforeInvalidTarget = device.FrameIndex();

    if (!Check(
        !frameRenderer->Render(
            scene,
            *camera,
            invalidTargetDesc,
            error
        ),
        "Invalid render target should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        device.FrameIndex() == frameBeforeInvalidTarget,
        "Invalid target should not begin a frame."
    ))
    {
        return EXIT_FAILURE;
    }

    // Force a failure after BeginFrame. AbortFrame must discard the
    // partially recorded frame and preserve the last successful stats.
    FrameRenderDesc invalidClearDesc = frameDesc;
    invalidClearDesc.colorClearValue.g = 2.0F;

    const std::uint64_t frameBeforeAbort = device.FrameIndex();

    if (!Check(
        !frameRenderer->Render(
            scene,
            *camera,
            invalidClearDesc,
            error
        ),
        "Invalid clear color should fail frame rendering."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        device.FrameIndex() == frameBeforeAbort + 1U,
        "Failed frame should have begun before the clear operation failed."
    ))
    {
        return EXIT_FAILURE;
    }

    stats = device.GetLastFrameStats();

    if (!Check(
        stats.drawCallCount == 1U &&
        stats.clearCallCount == 1U,
        "Aborted frame must not replace the last successful frame stats."
    ))
    {
        return EXIT_FAILURE;
    }

    // A new frame must still work after the previous frame was aborted.
    if (!Check(
        frameRenderer->Render(scene, *camera, frameDesc, error),
        "Rendering should recover after an aborted frame."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    stats = device.GetLastFrameStats();

    if (!Check(
        stats.drawCallCount == 1U &&
        stats.clearCallCount == 1U,
        "Recovered frame should record its draw and clear."
    ))
    {
        return EXIT_FAILURE;
    }

    scene.Clear();

    if (!Check(
        scene.IsEmpty(),
        "Scene::Clear should remove all submitted renderables."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Scene and frame renderer integration.\n";
    return EXIT_SUCCESS;
}
