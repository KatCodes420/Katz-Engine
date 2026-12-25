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

    constexpr std::array<TexturedVertex, 3U> vertices{{
        {-0.75F, -0.75F, 0.0F, 0.0F},
        { 0.75F, -0.75F, 1.0F, 0.0F},
        { 0.00F,  0.75F, 0.5F, 1.0F}
    }};

    constexpr std::array<std::uint16_t, 3U> indices{
        0U, 1U, 2U
    };

    constexpr std::array<float, 4U> tint{
        0.5F, 0.75F, 0.5F, 1.0F
    };

    constexpr std::array<std::byte, 4U> texel{
        std::byte{204U},
        std::byte{102U},
        std::byte{153U},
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
    uniformBufferDesc.sizeBytes = sizeof(tint);
    uniformBufferDesc.usage = BufferUsage::Uniform;

    const BufferCreateResult uniformBuffer = device.CreateBuffer(
        uniformBufferDesc,
        std::as_bytes(std::span{tint})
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
        "Textured uniform buffer creation should succeed."
    );

    // Source texture used by the fragment shader.
    TextureDesc sourceTextureDesc{};
    sourceTextureDesc.width = 1U;
    sourceTextureDesc.height = 1U;
    sourceTextureDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult sourceTexture = device.CreateTexture(
        sourceTextureDesc,
        texel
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
        "Sampled texture creation should succeed."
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

    KATZ_REQUIRE_CREATED(
        descriptorSet,
        "Textured material descriptor set creation should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            descriptorSet.handle,
            0U,
            0U,
            uniformBuffer.handle,
            0U,
            sizeof(tint),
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
        "Sampler descriptor write should succeed."
    );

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

    // Build the indexed Mesh abstraction.
    MeshDesc meshDesc{};
    meshDesc.vertexBuffer = vertexBuffer.handle;
    meshDesc.vertexCount = static_cast<std::uint32_t>(vertices.size());
    meshDesc.vertexStrideBytes = sizeof(TexturedVertex);
    meshDesc.indexBuffer = indexBuffer.handle;
    meshDesc.indexCount = static_cast<std::uint32_t>(indices.size());
    meshDesc.indexType = IndexType::UInt16;

    const auto mesh = Mesh::Create(device, meshDesc, error);

    if (!Check(
        mesh.has_value(),
        "Indexed position/UV mesh creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Connect both into a Renderable.
    RenderableDesc renderableDesc{};
    renderableDesc.mesh = *mesh;
    renderableDesc.material = *material;

    const auto renderable = Renderable::Create(
        device,
        renderableDesc,
        error
    );

    if (!Check(
        renderable.has_value() && renderable->IsValid(),
        "Textured mesh and material should create a valid renderable."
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
        renderable->Draw(error),
        "Renderable should bind its material and submit its indexed mesh."
    );

    KATZ_REQUIRE_OPERATION(
        device.EndFrame(error),
        "Textured renderable frame should complete."
    );

    const RenderFrameStats stats = device.GetLastFrameStats();

    if (!Check(
        stats.drawCallCount == 1U &&
        stats.indexedDrawCallCount == 1U &&
        stats.clearCallCount == 1U,
        "Frame should record one indexed draw and one color clear."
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
        "Material descriptor set destruction should succeed."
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
        "Sampled texture destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyTexture(targetTexture.handle, error),
        "Render target texture destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(uniformBuffer.handle, error),
        "Uniform buffer destruction should succeed."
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
        << "[PASS] Vulkan textured Renderable, Material, indexed Mesh, "
        << "position/UV vertex input and descriptor binding.\n";

    return EXIT_SUCCESS;
}

#undef KATZ_REQUIRE_OPERATION
#undef KATZ_REQUIRE_CREATED
