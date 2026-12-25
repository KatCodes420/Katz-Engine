#include <Katz/Render/VulkanRenderDevice.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#ifndef KATZ_TEST_SHADER_DIR
#error KATZ_TEST_SHADER_DIR must be defined by CMake.
#endif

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

    bool LoadSpirv(
        const std::filesystem::path& path,
        std::vector<std::uint32_t>& words,
        std::string& error
    )
    {
        error.clear();

        std::ifstream file(path, std::ios::binary | std::ios::ate);

        if (!file)
        {
            error = "Could not open SPIR-V file: " + path.string();
            return false;
        }

        const std::streamsize byteCount = file.tellg();

        if (byteCount < 20 ||
            (byteCount % static_cast<std::streamsize>(
                sizeof(std::uint32_t)
            )) != 0)
        {
            error = "SPIR-V file has an invalid size.";
            return false;
        }

        file.seekg(0, std::ios::beg);

        words.resize(
            static_cast<std::size_t>(byteCount) /
            sizeof(std::uint32_t)
        );

        if (!file.read(
            reinterpret_cast<char*>(words.data()),
            byteCount
        ))
        {
            error = "Failed to read SPIR-V file.";
            return false;
        }

        return true;
    }
}

int main()
{
    using namespace Katz::Render;

    constexpr std::uint32_t width = 64U;
    constexpr std::uint32_t height = 64U;

    std::string error;
    VulkanRenderDevice device;

    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = "Katz Vulkan Render Device Pipeline Tests";
    deviceDesc.maximumBufferBytes = 4096U;
    deviceDesc.maximumGraphicsPipelineCount = 8U;
    deviceDesc.maximumRenderTargetCount = 8U;

    if (!CheckOperation(
        device.Initialize(deviceDesc, error),
        error,
        "Vulkan render device initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // These fixtures are also used by the lower-level Vulkan mesh tests.
    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADER_DIR
    };

    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    if (!CheckOperation(
        LoadSpirv(
            shaderDirectory / "indexed_triangle.vert.spv",
            vertexSpirv,
            error
        ),
        error,
        "Indexed triangle vertex SPIR-V should load."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        LoadSpirv(
            shaderDirectory / "offscreen_triangle.frag.spv",
            fragmentSpirv,
            error
        ),
        error,
        "Offscreen triangle fragment SPIR-V should load."
    ))
    {
        return EXIT_FAILURE;
    }

    ShaderDesc vertexShaderDesc{};
    vertexShaderDesc.stage = ShaderStage::Vertex;
    vertexShaderDesc.binaryFormat = ShaderBinaryFormat::SPIRV;

    ShaderDesc fragmentShaderDesc{};
    fragmentShaderDesc.stage = ShaderStage::Fragment;
    fragmentShaderDesc.binaryFormat = ShaderBinaryFormat::SPIRV;

    const ShaderCreateResult vertexShader = device.CreateShader(
        vertexShaderDesc,
        std::as_bytes(std::span{vertexSpirv})
    );

    const ShaderCreateResult fragmentShader = device.CreateShader(
        fragmentShaderDesc,
        std::as_bytes(std::span{fragmentSpirv})
    );

    if (!Check(
        vertexShader.Succeeded() && fragmentShader.Succeeded(),
        "RHI vertex and fragment shaders should be created."
    ))
    {
        std::cerr << vertexShader.error << '\n'
                  << fragmentShader.error << '\n';
        return EXIT_FAILURE;
    }

    GraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = vertexShader.handle;
    pipelineDesc.fragmentShader = fragmentShader.handle;
    pipelineDesc.topology = PrimitiveTopology::TriangleList;
    pipelineDesc.vertexInput.strideBytes = 2U * sizeof(float);
    pipelineDesc.vertexInput.attributes.push_back({
        0U,
        VertexAttributeFormat::Float32x2,
        0U
    });
    pipelineDesc.rasterization.polygonMode = PolygonMode::Fill;
    pipelineDesc.rasterization.cullMode = CullMode::None;
    pipelineDesc.depthState.testEnable = false;
    pipelineDesc.depthState.writeEnable = false;
    pipelineDesc.colorBlend.enabled = false;

    const GraphicsPipelineCreateResult pipeline =
        device.CreateGraphicsPipeline(pipelineDesc);

    if (!Check(
        pipeline.Succeeded(),
        "RHI graphics pipeline creation should succeed."
    ))
    {
        std::cerr << pipeline.error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        device.IsGraphicsPipelineValid(pipeline.handle) &&
        device.GetGraphicsPipelineDesc(pipeline.handle).has_value(),
        "Created RHI graphics pipeline should expose a valid description."
    ))
    {
        return EXIT_FAILURE;
    }

    // The pipeline must retain its own shader snapshots.
    if (!CheckOperation(
        device.DestroyShader(vertexShader.handle, error),
        error,
        "Destroying the original vertex shader after pipeline creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyShader(fragmentShader.handle, error),
        error,
        "Destroying the original fragment shader after pipeline creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.IsShaderValid(vertexShader.handle) &&
        !device.IsShaderValid(fragmentShader.handle) &&
        device.IsGraphicsPipelineValid(pipeline.handle),
        "The graphics pipeline should remain valid after its shader handles are destroyed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Two targets exercise independent native pipeline variants.
    TextureDesc textureDesc{};
    textureDesc.width = width;
    textureDesc.height = height;
    textureDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult colorTextureA =
        device.CreateTexture(textureDesc);

    const TextureCreateResult colorTextureB =
        device.CreateTexture(textureDesc);

    if (!Check(
        colorTextureA.Succeeded() && colorTextureB.Succeeded(),
        "Two Vulkan color textures should be created."
    ))
    {
        std::cerr << colorTextureA.error << '\n'
                  << colorTextureB.error << '\n';
        return EXIT_FAILURE;
    }

    RenderTargetDesc targetDescA{};
    targetDescA.colorAttachment = colorTextureA.handle;

    RenderTargetDesc targetDescB{};
    targetDescB.colorAttachment = colorTextureB.handle;

    const RenderTargetCreateResult targetA =
        device.CreateRenderTarget(targetDescA);

    const RenderTargetCreateResult targetB =
        device.CreateRenderTarget(targetDescB);

    if (!Check(
        targetA.Succeeded() && targetB.Succeeded(),
        "Two Vulkan render targets should be created."
    ))
    {
        std::cerr << targetA.error << '\n'
                  << targetB.error << '\n';
        return EXIT_FAILURE;
    }

    // Upload a triangle with a two-float vertex attribute.
    constexpr std::array<float, 6U> vertices{
        -0.75F, -0.75F,
         0.75F, -0.75F,
         0.00F,  0.75F
    };

    constexpr std::array<std::uint16_t, 3U> indices{
        0U, 1U, 2U
    };

    BufferDesc vertexBufferDesc{};
    vertexBufferDesc.sizeBytes = sizeof(vertices);
    vertexBufferDesc.usage = BufferUsage::Vertex;

    const BufferCreateResult vertexBuffer = device.CreateBuffer(
        vertexBufferDesc,
        std::as_bytes(std::span{vertices})
    );

    BufferDesc indexBufferDesc{};
    indexBufferDesc.sizeBytes = sizeof(indices);
    indexBufferDesc.usage = BufferUsage::Index;

    const BufferCreateResult indexBuffer = device.CreateBuffer(
        indexBufferDesc,
        std::as_bytes(std::span{indices})
    );

    if (!Check(
        vertexBuffer.Succeeded() && indexBuffer.Succeeded(),
        "RHI vertex and index buffers should be created."
    ))
    {
        std::cerr << vertexBuffer.error << '\n'
                  << indexBuffer.error << '\n';
        return EXIT_FAILURE;
    }

    // Bind pipeline before the render target. Binding the target must create
    // and bind the matching native variant lazily.
    if (!CheckOperation(
        device.BeginFrame(error),
        error,
        "Beginning the first render frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindGraphicsPipeline(pipeline.handle, error),
        error,
        "Binding a pipeline before the render target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindRenderTarget(targetA.handle, error),
        error,
        "Binding the first target should create and bind a compatible pipeline variant."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindVertexBuffer(vertexBuffer.handle, 0U, error),
        error,
        "Binding the triangle vertex buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindIndexBuffer(
            indexBuffer.handle,
            0U,
            IndexType::UInt16,
            error
        ),
        error,
        "Binding the triangle index buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Invalid ranges must be rejected before issuing Vulkan draw commands.
    if (!Check(
        !device.Draw(4U, 1U, 0U, 0U, error),
        "Non-indexed drawing beyond the vertex buffer should fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.DrawIndexed(4U, 1U, 0U, 0, 0U, error),
        "Indexed drawing beyond the index buffer should fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.DrawIndexed(3U, 1U, 0U, -1, 0U, error),
        "Indexed drawing with a negative effective vertex index should fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.Draw(3U, 1U, 0U, 0U, error),
        error,
        "A valid non-indexed triangle draw should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DrawIndexed(3U, 1U, 0U, 0, 0U, error),
        error,
        "A valid indexed triangle draw should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // The bound pipeline must be switched to its second native variant.
    if (!CheckOperation(
        device.BindRenderTarget(targetB.handle, error),
        error,
        "Switching render targets should bind the second compatible pipeline variant."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DrawIndexed(3U, 1U, 0U, 0, 0U, error),
        error,
        "Drawing with the cached second target variant should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.EndFrame(error),
        error,
        "Ending the first render frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const RenderFrameStats firstStats = device.GetLastFrameStats();

    if (!Check(
        firstStats.commandCount == 8U &&
        firstStats.drawCallCount == 3U &&
        firstStats.indexedDrawCallCount == 2U,
        "First frame statistics should count eight commands, three draws, and two indexed draws."
    ))
    {
        std::cerr << "Commands: " << firstStats.commandCount
                  << ", draws: " << firstStats.drawCallCount
                  << ", indexed: " << firstStats.indexedDrawCallCount
                  << '\n';
        return EXIT_FAILURE;
    }

    // Removing one target must release only that target's native variant.
    if (!CheckOperation(
        device.DestroyRenderTarget(targetA.handle, error),
        error,
        "Destroying the first render target should release its pipeline variant."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.IsRenderTargetValid(targetA.handle) &&
        device.IsRenderTargetValid(targetB.handle) &&
        device.IsGraphicsPipelineValid(pipeline.handle),
        "Destroying one target must not invalidate the pipeline or the other target."
    ))
    {
        return EXIT_FAILURE;
    }

    // Bind target first this time, then create/use the pipeline variant from
    // the already stored shader snapshots.
    if (!CheckOperation(
        device.BeginFrame(error),
        error,
        "Beginning the second render frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindRenderTarget(targetB.handle, error),
        error,
        "Binding the remaining render target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindGraphicsPipeline(pipeline.handle, error),
        error,
        "Binding the pipeline after the target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindVertexBuffer(vertexBuffer.handle, 0U, error),
        error,
        "Rebinding the vertex buffer in a new frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindIndexBuffer(
            indexBuffer.handle,
            0U,
            IndexType::UInt16,
            error
        ),
        error,
        "Rebinding the index buffer in a new frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DrawIndexed(3U, 1U, 0U, 0, 0U, error),
        error,
        "A second-frame indexed draw should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.EndFrame(error),
        error,
        "Ending the second render frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const RenderFrameStats secondStats = device.GetLastFrameStats();

    if (!Check(
        secondStats.drawCallCount == 1U &&
        secondStats.indexedDrawCallCount == 1U,
        "Second frame statistics should contain one indexed draw."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyGraphicsPipeline(pipeline.handle, error),
        error,
        "Destroying the graphics pipeline should release its native variants."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyRenderTarget(targetB.handle, error),
        error,
        "Destroying the remaining render target should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyTexture(colorTextureA.handle, error),
        error,
        "Destroying the first color texture should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyTexture(colorTextureB.handle, error),
        error,
        "Destroying the second color texture should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyBuffer(vertexBuffer.handle, error),
        error,
        "Destroying the vertex buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyBuffer(indexBuffer.handle, error),
        error,
        "Destroying the index buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    device.Shutdown();

    if (!Check(
        !device.IsInitialized(),
        "Vulkan render device should shut down cleanly."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Vulkan RHI graphics pipeline and draw integration.\n";
    return EXIT_SUCCESS;
}
