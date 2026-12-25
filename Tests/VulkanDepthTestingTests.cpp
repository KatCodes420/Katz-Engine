#include <Katz/Render/VulkanRenderDevice.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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

        std::ifstream file(
            path,
            std::ios::binary | std::ios::ate
        );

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

#define KATZ_REQUIRE_OPERATION(expression, message) \
    do \
    { \
        if (!CheckOperation((expression), error, (message))) \
            return EXIT_FAILURE; \
    } while (false)

#define KATZ_REQUIRE_CREATED(value, message) \
    do \
    { \
        if (!Check((value).Succeeded(), (message))) \
        { \
            std::cerr << (value).error << '\n'; \
            return EXIT_FAILURE; \
        } \
    } while (false)

int main()
{
    using namespace Katz::Render;

    constexpr std::uint32_t targetWidth = 64U;
    constexpr std::uint32_t targetHeight = 64U;

    struct DepthVertex final
    {
        float x;
        float y;
        float z;
        float r;
        float g;
        float b;
    };

    // The near red triangle is submitted first.
    // The farther blue triangle is submitted second and overlaps it.
    constexpr std::array<DepthVertex, 6U> vertices{{
        {-0.80F, -0.80F, 0.25F, 1.0F, 0.0F, 0.0F},
        { 0.80F, -0.80F, 0.25F, 1.0F, 0.0F, 0.0F},
        { 0.00F,  0.80F, 0.25F, 1.0F, 0.0F, 0.0F},

        {-0.80F, -0.80F, 0.75F, 0.0F, 0.0F, 1.0F},
        { 0.80F, -0.80F, 0.75F, 0.0F, 0.0F, 1.0F},
        { 0.00F,  0.80F, 0.75F, 0.0F, 0.0F, 1.0F}
    }};

    std::string error;

    VulkanRenderDevice device;

    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = "Katz Vulkan Depth Testing";
    deviceDesc.maximumBufferBytes = 4096U;
    deviceDesc.maximumGraphicsPipelineCount = 2U;
    deviceDesc.maximumRenderTargetCount = 2U;

    KATZ_REQUIRE_OPERATION(
        device.Initialize(deviceDesc, error),
        "Vulkan render device initialization should succeed."
    );

    // Load the dedicated depth-test shaders.
    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADER_DIR
    };

    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    KATZ_REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "depth_triangle.vert.spv",
            vertexSpirv,
            error
        ),
        "Depth vertex SPIR-V should load."
    );

    KATZ_REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "depth_triangle.frag.spv",
            fragmentSpirv,
            error
        ),
        "Depth fragment SPIR-V should load."
    );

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

    KATZ_REQUIRE_CREATED(
        vertexShader,
        "Depth vertex shader creation should succeed."
    );

    KATZ_REQUIRE_CREATED(
        fragmentShader,
        "Depth fragment shader creation should succeed."
    );

    // Create a vertex buffer containing both overlapping triangles.
    BufferDesc vertexBufferDesc{};
    vertexBufferDesc.sizeBytes = sizeof(vertices);
    vertexBufferDesc.usage = BufferUsage::Vertex;

    const BufferCreateResult vertexBuffer = device.CreateBuffer(
        vertexBufferDesc,
        std::as_bytes(std::span{vertices})
    );

    KATZ_REQUIRE_CREATED(
        vertexBuffer,
        "Depth-test vertex buffer creation should succeed."
    );

    // Create the color attachment.
    TextureDesc colorTextureDesc{};
    colorTextureDesc.width = targetWidth;
    colorTextureDesc.height = targetHeight;
    colorTextureDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult colorTexture =
        device.CreateTexture(colorTextureDesc);

    KATZ_REQUIRE_CREATED(
        colorTexture,
        "Depth-test color texture creation should succeed."
    );

    // Create the matching D32 depth attachment.
    TextureDesc depthTextureDesc{};
    depthTextureDesc.width = targetWidth;
    depthTextureDesc.height = targetHeight;
    depthTextureDesc.format = TextureFormat::Depth32_Float;

    const TextureCreateResult depthTexture =
        device.CreateTexture(depthTextureDesc);

    KATZ_REQUIRE_CREATED(
        depthTexture,
        "Depth-test depth texture creation should succeed."
    );

    RenderTargetDesc renderTargetDesc{};
    renderTargetDesc.colorAttachment = colorTexture.handle;
    renderTargetDesc.depthAttachment = depthTexture.handle;

    const RenderTargetCreateResult renderTarget =
        device.CreateRenderTarget(renderTargetDesc);

    KATZ_REQUIRE_CREATED(
        renderTarget,
        "Depth-enabled render target creation should succeed."
    );

    // Configure the pipeline with real depth testing and depth writes.
    GraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = vertexShader.handle;
    pipelineDesc.fragmentShader = fragmentShader.handle;
    pipelineDesc.topology = PrimitiveTopology::TriangleList;

    pipelineDesc.vertexInput.strideBytes = sizeof(DepthVertex);
    pipelineDesc.vertexInput.attributes = {
        {
            0U,
            VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(
                offsetof(DepthVertex, x)
            )
        },
        {
            1U,
            VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(
                offsetof(DepthVertex, r)
            )
        }
    };

    pipelineDesc.rasterization.polygonMode = PolygonMode::Fill;
    pipelineDesc.rasterization.cullMode = CullMode::None;

    pipelineDesc.depthState.testEnable = true;
    pipelineDesc.depthState.writeEnable = true;
    pipelineDesc.depthState.compareOperation = CompareOperation::Less;

    pipelineDesc.colorBlend.enabled = false;

    const GraphicsPipelineCreateResult pipeline =
        device.CreateGraphicsPipeline(pipelineDesc);

    KATZ_REQUIRE_CREATED(
        pipeline,
        "Depth-enabled graphics pipeline creation should succeed."
    );

    // Begin rendering to the color + depth target.
    KATZ_REQUIRE_OPERATION(
        device.BeginFrame(error),
        "Depth-test frame should begin."
    );

    KATZ_REQUIRE_OPERATION(
        device.BindRenderTarget(renderTarget.handle, error),
        "Depth-enabled render target should bind."
    );

    const ClearColorValue clearColor{
        0.02F, 0.03F, 0.04F, 1.0F
    };

    KATZ_REQUIRE_OPERATION(
        device.ClearColor(clearColor, error),
        "Depth-test color attachment should clear."
    );

    KATZ_REQUIRE_OPERATION(
        device.ClearDepth(1.0F, error),
        "Depth attachment should clear to the far depth value."
    );

    const RenderViewport viewport{
        0.0F,
        0.0F,
        static_cast<float>(targetWidth),
        static_cast<float>(targetHeight),
        0.0F,
        1.0F
    };

    const ScissorRect scissor{
        0, 0, targetWidth, targetHeight
    };

    KATZ_REQUIRE_OPERATION(
        device.SetViewport(viewport, error),
        "Depth-test viewport should be configured."
    );

    KATZ_REQUIRE_OPERATION(
        device.SetScissor(scissor, error),
        "Depth-test scissor should be configured."
    );

    KATZ_REQUIRE_OPERATION(
        device.BindGraphicsPipeline(pipeline.handle, error),
        "Depth-enabled graphics pipeline should bind."
    );

    KATZ_REQUIRE_OPERATION(
        device.BindVertexBuffer(vertexBuffer.handle, 0U, error),
        "Depth-test vertex buffer should bind."
    );

    // First draw: red triangle at depth 0.25.
    KATZ_REQUIRE_OPERATION(
        device.Draw(3U, 1U, 0U, 0U, error),
        "Near red triangle should draw successfully."
    );

    // Second draw: blue triangle at depth 0.75.
    // It overlaps the red triangle but must fail the LESS depth test.
    KATZ_REQUIRE_OPERATION(
        device.Draw(3U, 1U, 3U, 0U, error),
        "Far blue triangle should be submitted successfully."
    );

    KATZ_REQUIRE_OPERATION(
        device.EndFrame(error),
        "Depth-test frame should complete."
    );

    // Read the actual rendered color attachment.
    constexpr std::size_t renderedByteCount =
        static_cast<std::size_t>(targetWidth) *
        static_cast<std::size_t>(targetHeight) * 4U;

    std::vector<std::byte> renderedPixels(renderedByteCount);

    KATZ_REQUIRE_OPERATION(
        device.ReadTexture(
            colorTexture.handle,
            std::span<std::byte>(renderedPixels),
            error
        ),
        "Depth-test color texture should read back."
    );

    const auto pixelOffset = [](std::uint32_t x, std::uint32_t y)
    {
        return (
            static_cast<std::size_t>(y) *
            static_cast<std::size_t>(targetWidth) +
            static_cast<std::size_t>(x)
        ) * 4U;
    };

    const auto channel = [&](std::size_t offset, std::size_t component)
    {
        return std::to_integer<unsigned int>(
            renderedPixels[offset + component]
        );
    };

    const std::size_t centerPixel = pixelOffset(32U, 32U);
    const std::size_t cornerPixel = pixelOffset(0U, 0U);

    const unsigned int centerRed = channel(centerPixel, 0U);
    const unsigned int centerGreen = channel(centerPixel, 1U);
    const unsigned int centerBlue = channel(centerPixel, 2U);
    const unsigned int centerAlpha = channel(centerPixel, 3U);

    // The near red surface must remain visible after the farther blue draw.
    if (!Check(
        centerRed >= 253U &&
        centerGreen <= 2U &&
        centerBlue <= 2U &&
        centerAlpha >= 253U,
        "Near red triangle must occlude the farther blue triangle."
    ))
    {
        std::cerr
            << "Center RGBA = ("
            << centerRed << ", " << centerGreen << ", "
            << centerBlue << ", " << centerAlpha << ")\n";

        return EXIT_FAILURE;
    }

    // A pixel outside both triangles must retain the clear color.
    const bool clearPixel =
        channel(cornerPixel, 0U) >= 4U &&
        channel(cornerPixel, 0U) <= 6U &&
        channel(cornerPixel, 1U) >= 7U &&
        channel(cornerPixel, 1U) <= 9U &&
        channel(cornerPixel, 2U) >= 9U &&
        channel(cornerPixel, 2U) <= 11U &&
        channel(cornerPixel, 3U) >= 253U;

    if (!Check(
        clearPixel,
        "Pixel outside the triangles should retain the clear color."
    ))
    {
        std::cerr
            << "Corner RGBA = ("
            << channel(cornerPixel, 0U) << ", "
            << channel(cornerPixel, 1U) << ", "
            << channel(cornerPixel, 2U) << ", "
            << channel(cornerPixel, 3U) << ")\n";

        return EXIT_FAILURE;
    }

    const RenderFrameStats stats = device.GetLastFrameStats();

    if (!Check(
        stats.drawCallCount == 2U,
        "Depth test should submit exactly two draw calls."
    ))
    {
        std::cerr
            << "draws=" << stats.drawCallCount << '\n';

        return EXIT_FAILURE;
    }

    // Release resources in dependency order.
    KATZ_REQUIRE_OPERATION(
        device.DestroyRenderTarget(renderTarget.handle, error),
        "Depth-test render target destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyGraphicsPipeline(pipeline.handle, error),
        "Depth-test graphics pipeline destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyTexture(depthTexture.handle, error),
        "Depth attachment destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyTexture(colorTexture.handle, error),
        "Color attachment destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(vertexBuffer.handle, error),
        "Depth-test vertex buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyShader(fragmentShader.handle, error),
        "Depth fragment shader destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyShader(vertexShader.handle, error),
        "Depth vertex shader destruction should succeed."
    );

    std::cout
        << "[PASS] Vulkan depth testing correctly occludes farther geometry "
        << "and preserves the clear region.\n";

    return EXIT_SUCCESS;
}
