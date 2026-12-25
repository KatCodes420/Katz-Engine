#include <Katz/Render/Renderable.hpp>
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

    struct TexturedVertex final
    {
        float x;
        float y;
        float u;
        float v;
    };

    constexpr std::array<TexturedVertex, 6U> vertices{{
        {-0.95F, -0.75F, 0.0F, 0.0F},
        {-0.05F, -0.75F, 1.0F, 0.0F},
        {-0.50F,  0.75F, 0.5F, 1.0F},

        { 0.05F, -0.75F, 0.0F, 0.0F},
        { 0.95F, -0.75F, 1.0F, 0.0F},
        { 0.50F,  0.75F, 0.5F, 1.0F}
    }};

    constexpr std::array<std::uint16_t, 6U> indices{
        0U, 1U, 2U,
        0U, 1U, 2U
    };

    constexpr std::array<float, 4U> tintA{
        0.5F, 0.75F, 0.5F, 1.0F
    };

    constexpr std::array<float, 4U> tintB{
        1.0F, 0.5F, 0.75F, 1.0F
    };

    constexpr std::array<std::byte, 4U> texelA{
        std::byte{204U},
        std::byte{102U},
        std::byte{153U},
        std::byte{255U}
    };

    constexpr std::array<std::byte, 4U> texelB{
        std::byte{51U},
        std::byte{204U},
        std::byte{102U},
        std::byte{255U}
    };

    std::string error;
    VulkanRenderDevice device;

    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName =
        "Katz Vulkan Textured Renderable Tests";
    deviceDesc.maximumBufferBytes = 4096U;
    deviceDesc.maximumGraphicsPipelineCount = 4U;
    deviceDesc.maximumRenderTargetCount = 4U;

    KATZ_REQUIRE_OPERATION(
        device.Initialize(deviceDesc, error),
        "Vulkan render device initialization should succeed."
    );

    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADER_DIR
    };

    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    KATZ_REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "textured_mesh.vert.spv",
            vertexSpirv,
            error
        ),
        "Textured mesh vertex SPIR-V should load."
    );

    KATZ_REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "textured_triangle.frag.spv",
            fragmentSpirv,
            error
        ),
        "Textured fragment SPIR-V should load."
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
        "Textured mesh vertex shader creation should succeed."
    );

    KATZ_REQUIRE_CREATED(
        fragmentShader,
        "Textured fragment shader creation should succeed."
    );

    // Create interleaved position/UV vertex data and an index buffer.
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

    BufferDesc uniformBufferDesc{};
    uniformBufferDesc.sizeBytes = sizeof(tintA);
    uniformBufferDesc.usage = BufferUsage::Uniform;

    const BufferCreateResult uniformBuffer = device.CreateBuffer(
        uniformBufferDesc,
        std::as_bytes(std::span{tintA})
    );

    const BufferCreateResult uniformBufferB = device.CreateBuffer(
        uniformBufferDesc,
        std::as_bytes(std::span{tintB})
    );

    KATZ_REQUIRE_CREATED(
        vertexBuffer,
        "Textured vertex buffer creation should succeed."
    );
    KATZ_REQUIRE_CREATED(
        indexBuffer,
        "Textured index buffer creation should succeed."
    );
    KATZ_REQUIRE_CREATED(
        uniformBuffer,
        "First textured uniform buffer creation should succeed."
    );
    KATZ_REQUIRE_CREATED(
        uniformBufferB,
        "Second textured uniform buffer creation should succeed."
    );

    // Source texture used by the fragment shader.
    TextureDesc sourceTextureDesc{};
    sourceTextureDesc.width = 1U;
    sourceTextureDesc.height = 1U;
    sourceTextureDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult sourceTexture = device.CreateTexture(
        sourceTextureDesc,
        texelA
    );

    const TextureCreateResult sourceTextureB = device.CreateTexture(
        sourceTextureDesc,
        texelB
    );

    // Offscreen render target.
    TextureDesc targetTextureDesc{};
    targetTextureDesc.width = targetWidth;
    targetTextureDesc.height = targetHeight;
    targetTextureDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult targetTexture = device.CreateTexture(
        targetTextureDesc
    );

    KATZ_REQUIRE_CREATED(
        sourceTexture,
        "First sampled texture creation should succeed."
    );
    KATZ_REQUIRE_CREATED(
        sourceTextureB,
        "Second sampled texture creation should succeed."
    );
    KATZ_REQUIRE_CREATED(
        targetTexture,
        "Render target texture creation should succeed."
    );

    SamplerDesc samplerDesc{};
    samplerDesc.minFilter = SamplerFilter::Nearest;
    samplerDesc.magFilter = SamplerFilter::Nearest;
    samplerDesc.addressU = SamplerAddressMode::ClampToEdge;
    samplerDesc.addressV = SamplerAddressMode::ClampToEdge;

    const SamplerCreateResult sampler = device.CreateSampler(samplerDesc);

    KATZ_REQUIRE_CREATED(
        sampler,
        "Textured mesh sampler creation should succeed."
    );

    // Descriptor bindings match the textured fragment shader.
    DescriptorSetLayoutDesc layoutDesc{};
    layoutDesc.bindings = {
        {
            0U,
            DescriptorResourceType::UniformBuffer,
            ShaderStageFlags::Fragment,
            1U
        },
        {
            1U,
            DescriptorResourceType::SampledTexture,
            ShaderStageFlags::Fragment,
            1U
        },
        {
            2U,
            DescriptorResourceType::Sampler,
            ShaderStageFlags::Fragment,
            1U
        }
    };

    const DescriptorSetLayoutCreateResult descriptorLayout =
        device.CreateDescriptorSetLayout(layoutDesc);

    KATZ_REQUIRE_CREATED(
        descriptorLayout,
        "Textured material descriptor layout creation should succeed."
    );

    const DescriptorSetCreateResult descriptorSet =
        device.CreateDescriptorSet(descriptorLayout.handle);

    const DescriptorSetCreateResult descriptorSetB =
        device.CreateDescriptorSet(descriptorLayout.handle);

    KATZ_REQUIRE_CREATED(
        descriptorSet,
        "First material descriptor set creation should succeed."
    );
    KATZ_REQUIRE_CREATED(
        descriptorSetB,
        "Second material descriptor set creation should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            descriptorSet.handle,
            0U,
            0U,
            uniformBuffer.handle,
            0U,
            sizeof(tintA),
            error
        ),
        "Uniform descriptor write should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorTexture(
            descriptorSet.handle,
            1U,
            0U,
            sourceTexture.handle,
            error
        ),
        "Sampled texture descriptor write should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorSampler(
            descriptorSet.handle,
            2U,
            0U,
            sampler.handle,
            error
        ),
        "First material sampler descriptor write should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            descriptorSetB.handle,
            0U,
            0U,
            uniformBufferB.handle,
            0U,
            sizeof(tintB),
            error
        ),
        "Second material uniform descriptor write should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorTexture(
            descriptorSetB.handle,
            1U,
            0U,
            sourceTextureB.handle,
            error
        ),
        "Second material texture descriptor write should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorSampler(
            descriptorSetB.handle,
            2U,
            0U,
            sampler.handle,
            error
        ),
        "Second material sampler descriptor write should succeed."
    );

    if (!Check(
        device.IsDescriptorSetComplete(descriptorSet.handle) &&
        device.IsDescriptorSetComplete(descriptorSetB.handle),
        "Both material descriptor sets should be complete."
    ))
    {
        return EXIT_FAILURE;
    }

    // Pipeline declares position at location 0 and UV at location 1.
    GraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = vertexShader.handle;
    pipelineDesc.fragmentShader = fragmentShader.handle;
    pipelineDesc.topology = PrimitiveTopology::TriangleList;
    pipelineDesc.vertexInput.strideBytes = sizeof(TexturedVertex);
    pipelineDesc.vertexInput.attributes = {
        {
            0U,
            VertexAttributeFormat::Float32x2,
            static_cast<std::uint32_t>(offsetof(TexturedVertex, x))
        },
        {
            1U,
            VertexAttributeFormat::Float32x2,
            static_cast<std::uint32_t>(offsetof(TexturedVertex, u))
        }
    };
    pipelineDesc.rasterization.polygonMode = PolygonMode::Fill;
    pipelineDesc.rasterization.cullMode = CullMode::None;
    pipelineDesc.depthState.testEnable = false;
    pipelineDesc.depthState.writeEnable = false;
    pipelineDesc.colorBlend.enabled = false;
    pipelineDesc.descriptorSetLayouts = {descriptorLayout.handle};

    const GraphicsPipelineCreateResult pipeline =
        device.CreateGraphicsPipeline(pipelineDesc);

    KATZ_REQUIRE_CREATED(
        pipeline,
        "Textured position/UV graphics pipeline creation should succeed."
    );

    // Build the existing high-level Material abstraction.
    MaterialDesc materialDesc{};
    materialDesc.pipeline = pipeline.handle;
    materialDesc.descriptorSets = {descriptorSet.handle};

    const auto material = Material::Create(
        device,
        materialDesc,
        error
    );

    if (!Check(
        material.has_value(),
        "Textured material creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    MaterialDesc materialDescB{};
    materialDescB.pipeline = pipeline.handle;
    materialDescB.descriptorSets = {descriptorSetB.handle};

    const auto materialB = Material::Create(
        device,
        materialDescB,
        error
    );

    if (!Check(
        materialB.has_value(),
        "Second textured material creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Two indexed meshes share buffers but use distinct vertex/index ranges.
    MeshDesc meshDescA{};
    meshDescA.vertexBuffer = vertexBuffer.handle;
    meshDescA.vertexCount = 3U;
    meshDescA.vertexStrideBytes = sizeof(TexturedVertex);
    meshDescA.indexBuffer = indexBuffer.handle;
    meshDescA.indexCount = 3U;
    meshDescA.indexType = IndexType::UInt16;

    const auto meshA = Mesh::Create(device, meshDescA, error);

    if (!Check(
        meshA.has_value(),
        "First indexed textured mesh creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    MeshDesc meshDescB = meshDescA;
    meshDescB.vertexBufferOffset = 3U * sizeof(TexturedVertex);
    meshDescB.indexBufferOffset = 3U * sizeof(std::uint16_t);

    const auto meshB = Mesh::Create(device, meshDescB, error);

    if (!Check(
        meshB.has_value(),
        "Second indexed textured mesh creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    RenderableDesc renderableDescA{};
    renderableDescA.mesh = *meshA;
    renderableDescA.material = *material;

    const auto renderableA = Renderable::Create(
        device,
        renderableDescA,
        error
    );

    if (!Check(
        renderableA.has_value() && renderableA->IsValid(),
        "First textured renderable should be valid."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    RenderableDesc renderableDescB{};
    renderableDescB.mesh = *meshB;
    renderableDescB.material = *materialB;

    const auto renderableB = Renderable::Create(
        device,
        renderableDescB,
        error
    );

    if (!Check(
        renderableB.has_value() && renderableB->IsValid(),
        "Second textured renderable should be valid."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    RenderTargetDesc renderTargetDesc{};
    renderTargetDesc.colorAttachment = targetTexture.handle;

    const RenderTargetCreateResult renderTarget =
        device.CreateRenderTarget(renderTargetDesc);

    KATZ_REQUIRE_CREATED(
        renderTarget,
        "Textured render target creation should succeed."
    );

    // Exercise Renderable -> Material -> Mesh -> Vulkan indexed draw.
    KATZ_REQUIRE_OPERATION(
        device.BeginFrame(error),
        "Textured renderable frame should begin."
    );

    KATZ_REQUIRE_OPERATION(
        device.BindRenderTarget(renderTarget.handle, error),
        "Textured render target should bind."
    );

    const ClearColorValue clearColor{
        0.02F, 0.03F, 0.04F, 1.0F
    };

    KATZ_REQUIRE_OPERATION(
        device.ClearColor(clearColor, error),
        "Textured render target should clear."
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
        "Textured renderable viewport should be configured."
    );

    KATZ_REQUIRE_OPERATION(
        device.SetScissor(scissor, error),
        "Textured renderable scissor should be configured."
    );

    KATZ_REQUIRE_OPERATION(
        renderableA->Draw(error),
        "First renderable should bind material A and submit mesh A."
    );

    KATZ_REQUIRE_OPERATION(
        renderableB->Draw(error),
        "Second renderable should switch to material B and submit mesh B."
    );

    KATZ_REQUIRE_OPERATION(
        device.EndFrame(error),
        "Textured renderable frame should complete."
    );

    constexpr std::size_t renderedByteCount =
        static_cast<std::size_t>(targetWidth) *
        static_cast<std::size_t>(targetHeight) * 4U;

    std::vector<std::byte> renderedPixels(renderedByteCount);

    KATZ_REQUIRE_OPERATION(
        device.ReadTexture(
            targetTexture.handle,
            std::span<std::byte>(renderedPixels),
            error
        ),
        "Rendered target texture should read back after frame completion."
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

    const std::size_t leftPixel = pixelOffset(16U, 24U);
    const std::size_t rightPixel = pixelOffset(48U, 24U);
    const std::size_t gapPixel = pixelOffset(32U, 24U);
    const std::size_t cornerPixel = pixelOffset(0U, 0U);

    const unsigned int leftRed = channel(leftPixel, 0U);
    const unsigned int leftGreen = channel(leftPixel, 1U);
    const unsigned int leftBlue = channel(leftPixel, 2U);
    const unsigned int leftAlpha = channel(leftPixel, 3U);

    const unsigned int rightRed = channel(rightPixel, 0U);
    const unsigned int rightGreen = channel(rightPixel, 1U);
    const unsigned int rightBlue = channel(rightPixel, 2U);
    const unsigned int rightAlpha = channel(rightPixel, 3U);

    const auto isClearPixel = [&](std::size_t offset)
    {
        return
            channel(offset, 0U) >= 4U &&
            channel(offset, 0U) <= 6U &&
            channel(offset, 1U) >= 7U &&
            channel(offset, 1U) <= 9U &&
            channel(offset, 2U) >= 9U &&
            channel(offset, 2U) <= 11U &&
            channel(offset, 3U) >= 253U;
    };

    if (!Check(
        leftRed >= 100U && leftRed <= 104U &&
        leftGreen >= 75U && leftGreen <= 78U &&
        leftBlue >= 75U && leftBlue <= 78U &&
        leftAlpha >= 253U,
        "Left mesh pixel should contain texture A multiplied by tint A."
    ))
    {
        std::cerr
            << "Left RGBA = ("
            << leftRed << ", " << leftGreen << ", "
            << leftBlue << ", " << leftAlpha << ")\\n";
        return EXIT_FAILURE;
    }

    if (!Check(
        rightRed >= 49U && rightRed <= 53U &&
        rightGreen >= 100U && rightGreen <= 104U &&
        rightBlue >= 75U && rightBlue <= 78U &&
        rightAlpha >= 253U,
        "Right mesh pixel should contain texture B multiplied by tint B."
    ))
    {
        std::cerr
            << "Right RGBA = ("
            << rightRed << ", " << rightGreen << ", "
            << rightBlue << ", " << rightAlpha << ")\\n";
        return EXIT_FAILURE;
    }

    if (!Check(
        isClearPixel(gapPixel) &&
        isClearPixel(cornerPixel),
        "Pixels between and outside the meshes should retain the clear color."
    ))
    {
        std::cerr
            << "Gap RGBA = ("
            << channel(gapPixel, 0U) << ", "
            << channel(gapPixel, 1U) << ", "
            << channel(gapPixel, 2U) << ", "
            << channel(gapPixel, 3U) << ")\\n";
        return EXIT_FAILURE;
    }

    const RenderFrameStats stats = device.GetLastFrameStats();

    if (!Check(
        stats.drawCallCount == 2U &&
        stats.indexedDrawCallCount == 2U &&
        stats.clearCallCount == 1U,
        "Frame should record two indexed draws and one color clear."
    ))
    {
        std::cerr
            << "draws=" << stats.drawCallCount
            << ", indexed=" << stats.indexedDrawCallCount
            << ", clears=" << stats.clearCallCount << '\n';
        return EXIT_FAILURE;
    }

    // Release dependent objects before their referenced resources.
    KATZ_REQUIRE_OPERATION(
        device.DestroyRenderTarget(renderTarget.handle, error),
        "Render target destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyDescriptorSet(descriptorSet.handle, error),
        "First material descriptor set destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyDescriptorSet(descriptorSetB.handle, error),
        "Second material descriptor set destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyGraphicsPipeline(pipeline.handle, error),
        "Textured graphics pipeline destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyDescriptorSetLayout(descriptorLayout.handle, error),
        "Textured descriptor layout destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroySampler(sampler.handle, error),
        "Textured sampler destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyTexture(sourceTexture.handle, error),
        "First sampled texture destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyTexture(sourceTextureB.handle, error),
        "Second sampled texture destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyTexture(targetTexture.handle, error),
        "Render target texture destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(uniformBuffer.handle, error),
        "First uniform buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(uniformBufferB.handle, error),
        "Second uniform buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(indexBuffer.handle, error),
        "Index buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(vertexBuffer.handle, error),
        "Vertex buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyShader(vertexShader.handle, error),
        "Vertex shader destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyShader(fragmentShader.handle, error),
        "Fragment shader destruction should succeed."
    );

    device.Shutdown();

    if (!Check(
        !device.IsInitialized(),
        "Textured renderable device should shut down cleanly."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Two Vulkan textured Renderables, distinct Materials, "
        << "position/UV vertex input and descriptor binding.\n";

    return EXIT_SUCCESS;
}

#undef KATZ_REQUIRE_OPERATION
#undef KATZ_REQUIRE_CREATED
