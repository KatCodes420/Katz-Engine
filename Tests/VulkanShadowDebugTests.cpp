#include <Katz/Render/VulkanRenderDevice.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#ifndef KATZ_TEST_SHADOW_DEBUG_SHADER_DIR
#error KATZ_TEST_SHADOW_DEBUG_SHADER_DIR must be defined by CMake.
#endif

namespace
{
    constexpr std::uint32_t TargetWidth = 128U;
    constexpr std::uint32_t TargetHeight = 128U;
    constexpr std::size_t ShadowMapCount = 10U;
    constexpr std::uint64_t LightingUniformBytes = 512U;

    struct DebugVertex final
    {
        float x;
        float y;
        float u;
        float v;
    };

    bool Check(bool condition, const std::string& message)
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
            byteCount % static_cast<std::streamsize>(
                sizeof(std::uint32_t)
            ) != 0)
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

#define REQUIRE(condition, message) \
    do \
    { \
        if (!Check((condition), (message))) \
            return EXIT_FAILURE; \
    } while (false)

#define REQUIRE_OPERATION(expression, message) \
    do \
    { \
        if (!CheckOperation((expression), error, (message))) \
            return EXIT_FAILURE; \
    } while (false)

#define REQUIRE_CREATED(value, message) \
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

    std::string error;
    VulkanRenderDevice device;

    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = "Katz Vulkan Shadow Debug Tests";
    deviceDesc.maximumBufferBytes = 8192U;
    deviceDesc.maximumGraphicsPipelineCount = 2U;
    deviceDesc.maximumRenderTargetCount = 16U;

    REQUIRE_OPERATION(
        device.Initialize(deviceDesc, error),
        "Vulkan device initialization should succeed."
    );

    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADOW_DEBUG_SHADER_DIR
    };

    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "shadow_debug.vert.spv",
            vertexSpirv,
            error
        ),
        "Shadow debug vertex SPIR-V should load."
    );

    REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "shadow_debug.frag.spv",
            fragmentSpirv,
            error
        ),
        "Shadow debug fragment SPIR-V should load."
    );

    std::vector<std::uint32_t> cascadeTestFragmentSpirv;

    REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "shadow_cascade_debug_test.frag.spv",
            cascadeTestFragmentSpirv,
            error
        ),
        "Cascade debug test fragment SPIR-V should load."
    );

    ShaderDesc vertexShaderDesc{};
    vertexShaderDesc.stage = ShaderStage::Vertex;

    ShaderDesc fragmentShaderDesc{};
    fragmentShaderDesc.stage = ShaderStage::Fragment;

    const ShaderCreateResult vertexShader = device.CreateShader(
        vertexShaderDesc,
        std::as_bytes(std::span{vertexSpirv})
    );

    const ShaderCreateResult fragmentShader = device.CreateShader(
        fragmentShaderDesc,
        std::as_bytes(std::span{fragmentSpirv})
    );

    const ShaderCreateResult cascadeTestFragmentShader = device.CreateShader(
        fragmentShaderDesc,
        std::as_bytes(std::span{cascadeTestFragmentSpirv})
    );

    REQUIRE_CREATED(vertexShader, "Debug vertex shader should be created.");
    REQUIRE_CREATED(fragmentShader, "Debug fragment shader should be created.");
    REQUIRE_CREATED(
        cascadeTestFragmentShader,
        "Cascade test fragment shader should be created."
    );

    // Create ten real sampled D32 depth textures. Each receives a
    // different known clear value, allowing the shader's map selection
    // and depth conversion to be checked using rendered pixels.
    constexpr std::array<float, ShadowMapCount> depthValues{
        0.08F, 0.17F, 0.26F, 0.35F, 0.44F,
        0.53F, 0.62F, 0.71F, 0.80F, 0.89F
    };

    std::array<TextureHandle, ShadowMapCount> depthTextures{};
    std::array<RenderTargetHandle, ShadowMapCount> depthTargets{};

    constexpr std::uint32_t mapExtent = 8U;

    for (std::size_t index = 0U; index < ShadowMapCount; ++index)
    {
        TextureDesc depthDesc{};
        depthDesc.width = mapExtent;
        depthDesc.height = mapExtent;
        depthDesc.format = TextureFormat::Depth32_Float;

        const TextureCreateResult depth =
            device.CreateTexture(depthDesc);

        REQUIRE_CREATED(depth, "Shadow depth texture should be created.");
        depthTextures[index] = depth.handle;

        TextureDesc colorDesc{};
        colorDesc.width = mapExtent;
        colorDesc.height = mapExtent;
        colorDesc.format = TextureFormat::RGBA8_UNorm;

        const TextureCreateResult color =
            device.CreateTexture(colorDesc);

        REQUIRE_CREATED(color, "Shadow dummy color texture should be created.");

        RenderTargetDesc targetDesc{};
        targetDesc.colorAttachment = color.handle;
        targetDesc.depthAttachment = depth.handle;
        targetDesc.sampledDepthAttachment = true;

        const RenderTargetCreateResult target =
            device.CreateRenderTarget(targetDesc);

        REQUIRE_CREATED(target, "Sampled shadow render target should be created.");
        depthTargets[index] = target.handle;
    }

    const RenderViewport mapViewport{
        0.0F, 0.0F,
        static_cast<float>(mapExtent),
        static_cast<float>(mapExtent),
        0.0F, 1.0F
    };

    const ScissorRect mapScissor{
        0, 0, mapExtent, mapExtent
    };

    for (std::size_t index = 0U; index < ShadowMapCount; ++index)
    {
        REQUIRE_OPERATION(
            device.BeginFrame(error),
            "Shadow-map initialization frame should begin."
        );

        bool frameOk =
            device.BindRenderTarget(depthTargets[index], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(depthValues[index], error);

        if (!frameOk)
        {
            std::cerr << "[FAIL] Initializing shadow depth map "
                      << index << ": " << error << '\n';
            std::string abortError;
            device.AbortFrame(abortError);
            return EXIT_FAILURE;
        }

        REQUIRE_OPERATION(
            device.EndFrame(error),
            "Shadow depth initialization frame should complete."
        );
    }

    // Lighting block: the production shader has 496 bytes of lighting
    // fields followed by the 16-byte debug settings vec4.
    std::array<std::byte, LightingUniformBytes> initialUniform{};

    BufferDesc uniformDesc{};
    uniformDesc.sizeBytes = LightingUniformBytes;
    uniformDesc.usage = BufferUsage::Uniform;
    uniformDesc.dynamic = true;

    const BufferCreateResult uniformBuffer = device.CreateBuffer(
        uniformDesc,
        std::span<const std::byte>(initialUniform)
    );

    REQUIRE_CREATED(uniformBuffer, "Debug lighting uniform buffer should be created.");

    DescriptorSetLayoutDesc lightingLayoutDesc{};
    lightingLayoutDesc.bindings = {
        {
            0U,
            DescriptorResourceType::UniformBuffer,
            ShaderStageFlags::Fragment,
            1U
        }
    };

    const DescriptorSetLayoutCreateResult lightingLayout =
        device.CreateDescriptorSetLayout(lightingLayoutDesc);

    REQUIRE_CREATED(lightingLayout, "Debug lighting layout should be created.");

    DescriptorSetLayoutDesc shadowLayoutDesc{};

    for (std::uint32_t binding = 0U; binding <= 6U; ++binding)
    {
        shadowLayoutDesc.bindings.push_back({
            binding,
            DescriptorResourceType::SampledTexture,
            ShaderStageFlags::Fragment,
            1U
        });
    }

    shadowLayoutDesc.bindings.push_back({
        7U,
        DescriptorResourceType::Sampler,
        ShaderStageFlags::Fragment,
        1U
    });

    for (std::uint32_t binding = 8U; binding <= 10U; ++binding)
    {
        shadowLayoutDesc.bindings.push_back({
            binding,
            DescriptorResourceType::SampledTexture,
            ShaderStageFlags::Fragment,
            1U
        });
    }

    const DescriptorSetLayoutCreateResult shadowLayout =
        device.CreateDescriptorSetLayout(shadowLayoutDesc);

    REQUIRE_CREATED(shadowLayout, "Shadow texture layout should be created.");

    const DescriptorSetCreateResult lightingSet =
        device.CreateDescriptorSet(lightingLayout.handle);

    const DescriptorSetCreateResult shadowSet =
        device.CreateDescriptorSet(shadowLayout.handle);

    REQUIRE_CREATED(lightingSet, "Lighting descriptor set should be created.");
    REQUIRE_CREATED(shadowSet, "Shadow descriptor set should be created.");

    REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            lightingSet.handle,
            0U,
            0U,
            uniformBuffer.handle,
            0U,
            LightingUniformBytes,
            error
        ),
        "Debug lighting buffer descriptor should be written."
    );

    // Production binding order:
    // 0 = cascade 0, 1..6 = point faces, 8 = spot,
    // 9 = cascade 1, 10 = cascade 2.
    const auto writeMap = [&](std::uint32_t binding, std::size_t index)
    {
        return device.WriteDescriptorTexture(
            shadowSet.handle,
            binding,
            0U,
            depthTextures[index],
            error
        );
    };

    REQUIRE_OPERATION(writeMap(0U, 6U), "Cascade zero texture should bind.");
    for (std::size_t face = 0U; face < 6U; ++face)
    {
        REQUIRE_OPERATION(
            writeMap(static_cast<std::uint32_t>(face + 1U), face),
            "Point shadow face texture should bind."
        );
    }

    REQUIRE_OPERATION(writeMap(8U, 9U), "Spotlight depth texture should bind.");
    REQUIRE_OPERATION(writeMap(9U, 7U), "Cascade one texture should bind.");
    REQUIRE_OPERATION(writeMap(10U, 8U), "Cascade two texture should bind.");

    SamplerDesc samplerDesc{};
    samplerDesc.minFilter = SamplerFilter::Nearest;
    samplerDesc.magFilter = SamplerFilter::Nearest;
    samplerDesc.addressU = SamplerAddressMode::ClampToEdge;
    samplerDesc.addressV = SamplerAddressMode::ClampToEdge;

    const SamplerCreateResult sampler = device.CreateSampler(samplerDesc);
    REQUIRE_CREATED(sampler, "Shadow debug sampler should be created.");

    REQUIRE_OPERATION(
        device.WriteDescriptorSampler(
            shadowSet.handle, 7U, 0U, sampler.handle, error
        ),
        "Shadow debug sampler descriptor should be written."
    );

    REQUIRE(
        device.IsDescriptorSetComplete(lightingSet.handle) &&
        device.IsDescriptorSetComplete(shadowSet.handle),
        "Both shadow debug descriptor sets should be complete."
    );

    GraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = vertexShader.handle;
    pipelineDesc.fragmentShader = fragmentShader.handle;
    pipelineDesc.topology = PrimitiveTopology::TriangleList;

    pipelineDesc.vertexInput.strideBytes = sizeof(DebugVertex);
    pipelineDesc.vertexInput.attributes = {
        {
            0U,
            VertexAttributeFormat::Float32x2,
            static_cast<std::uint32_t>(offsetof(DebugVertex, x))
        },
        {
            1U,
            VertexAttributeFormat::Float32x2,
            static_cast<std::uint32_t>(offsetof(DebugVertex, u))
        }
    };

    pipelineDesc.rasterization.cullMode = CullMode::None;
    pipelineDesc.depthState.testEnable = false;
    pipelineDesc.depthState.writeEnable = false;
    pipelineDesc.colorBlend.enabled = false;
    pipelineDesc.descriptorSetLayouts = {
        lightingLayout.handle,
        shadowLayout.handle
    };

    const GraphicsPipelineCreateResult pipeline =
        device.CreateGraphicsPipeline(pipelineDesc);

    REQUIRE_CREATED(pipeline, "Shadow debug graphics pipeline should be created.");

    GraphicsPipelineDesc cascadeTestPipelineDesc = pipelineDesc;
    cascadeTestPipelineDesc.fragmentShader = cascadeTestFragmentShader.handle;
    cascadeTestPipelineDesc.descriptorSetLayouts = {
        lightingLayout.handle
    };

    const GraphicsPipelineCreateResult cascadeTestPipeline =
        device.CreateGraphicsPipeline(cascadeTestPipelineDesc);

    REQUIRE_CREATED(
        cascadeTestPipeline,
        "Cascade color test graphics pipeline should be created."
    );

    // Match the inset quad coordinates used by the runtime.
    constexpr std::array<DebugVertex, 6U> vertices{{
        {0.52F, 0.10F, 0.0F, 0.0F},
        {0.96F, 0.10F, 1.0F, 0.0F},
        {0.96F, 0.90F, 1.0F, 1.0F},
        {0.52F, 0.10F, 0.0F, 0.0F},
        {0.96F, 0.90F, 1.0F, 1.0F},
        {0.52F, 0.90F, 0.0F, 1.0F}
    }};

    BufferDesc vertexBufferDesc{};
    vertexBufferDesc.sizeBytes = sizeof(vertices);
    vertexBufferDesc.usage = BufferUsage::Vertex;

    const BufferCreateResult vertexBuffer = device.CreateBuffer(
        vertexBufferDesc,
        std::as_bytes(std::span{vertices})
    );

    REQUIRE_CREATED(vertexBuffer, "Preview quad vertex buffer should be created.");

    TextureDesc outputDesc{};
    outputDesc.width = TargetWidth;
    outputDesc.height = TargetHeight;
    outputDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult outputTexture =
        device.CreateTexture(outputDesc);

    REQUIRE_CREATED(outputTexture, "Preview output texture should be created.");

    RenderTargetDesc outputTargetDesc{};
    outputTargetDesc.colorAttachment = outputTexture.handle;

    const RenderTargetCreateResult outputTarget =
        device.CreateRenderTarget(outputTargetDesc);

    REQUIRE_CREATED(outputTarget, "Preview output target should be created.");

    const RenderViewport viewport{
        0.0F,
        0.0F,
        static_cast<float>(TargetWidth),
        static_cast<float>(TargetHeight),
        0.0F,
        1.0F
    };

    const ScissorRect scissor{
        0, 0, TargetWidth, TargetHeight
    };

    constexpr std::size_t outputByteCount =
        static_cast<std::size_t>(TargetWidth) *
        static_cast<std::size_t>(TargetHeight) * 4U;

    std::vector<std::byte> pixels(outputByteCount);

    const auto renderPreview = [&](
        std::size_t mapIndex,
        float updated,
        float valid
    ) -> bool
    {
        const std::array<float, 4U> settings{
            1.0F,
            static_cast<float>(mapIndex),
            updated,
            valid
        };

        if (!device.WriteBuffer(
            uniformBuffer.handle,
            496U,
            std::as_bytes(std::span{&settings, 1U}),
            error
        ))
        {
            return false;
        }

        if (!device.BeginFrame(error))
        {
            return false;
        }

        const bool drawOk =
            device.BindRenderTarget(outputTarget.handle, error) &&
            device.SetViewport(viewport, error) &&
            device.SetScissor(scissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.BindGraphicsPipeline(pipeline.handle, error) &&
            device.BindDescriptorSet(0U, lightingSet.handle, error) &&
            device.BindDescriptorSet(1U, shadowSet.handle, error) &&
            device.BindVertexBuffer(vertexBuffer.handle, 0U, error) &&
            device.Draw(6U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        if (!device.EndFrame(error))
        {
            return false;
        }

        return device.ReadTexture(
            outputTexture.handle,
            std::span<std::byte>(pixels),
            error
        );
    };

    const auto renderCascadeDepth = [&](float viewDepth) -> bool
    {
        // Two std140 vec4 values: cascade splits, then test view depth.
        const std::array<float, 8U> cascadeSettings{
            12.0F, 36.0F, 90.0F, 0.10F,
            viewDepth, 0.0F, 0.0F, 0.0F
        };

        if (!device.WriteBuffer(
            uniformBuffer.handle,
            0U,
            std::as_bytes(std::span{cascadeSettings}),
            error
        ))
        {
            return false;
        }

        if (!device.BeginFrame(error))
        {
            return false;
        }

        const bool drawOk =
            device.BindRenderTarget(outputTarget.handle, error) &&
            device.SetViewport(viewport, error) &&
            device.SetScissor(scissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.BindGraphicsPipeline(cascadeTestPipeline.handle, error) &&
            device.BindDescriptorSet(0U, lightingSet.handle, error) &&
            device.BindVertexBuffer(vertexBuffer.handle, 0U, error) &&
            device.Draw(6U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        if (!device.EndFrame(error))
        {
            return false;
        }

        return device.ReadTexture(
            outputTexture.handle,
            std::span<std::byte>(pixels),
            error
        );
    };

    const auto pixelOffset = [](std::uint32_t x, std::uint32_t y)
    {
        return (
            static_cast<std::size_t>(y) *
            static_cast<std::size_t>(TargetWidth) +
            static_cast<std::size_t>(x)
        ) * 4U;
    };

    const auto checkPixel = [&](
        std::uint32_t x,
        std::uint32_t y,
        const std::array<unsigned int, 4U>& expected,
        unsigned int tolerance,
        const std::string& description
    ) -> bool
    {
        const std::size_t offset = pixelOffset(x, y);

        for (std::size_t component = 0U; component < 4U; ++component)
        {
            const unsigned int actual = std::to_integer<unsigned int>(
                pixels[offset + component]
            );

            const int difference = std::abs(
                static_cast<int>(actual) -
                static_cast<int>(expected[component])
            );

            if (difference > static_cast<int>(tolerance))
            {
                std::cerr
                    << "[FAIL] " << description
                    << " at pixel (" << x << ", " << y << "), channel "
                    << component << ": expected "
                    << expected[component] << ", received "
                    << actual << ".\n";
                return false;
            }
        }

        return true;
    };

    // Pixel (111, 96) is inside the preview quad.
    // Pixel (97, 96) is on its left border.
    constexpr std::uint32_t interiorX = 111U;
    constexpr std::uint32_t borderX = 97U;
    constexpr std::uint32_t sampleY = 96U;

    // Check that all ten descriptor bindings select their own depth map.
    for (std::size_t index = 0U; index < ShadowMapCount; ++index)
    {
        REQUIRE_OPERATION(
            renderPreview(index, 0.0F, 1.0F),
            "Rendering and reading back selected shadow map should succeed."
        );

        const unsigned int expected = static_cast<unsigned int>(
            std::lround(
                std::pow(
                    static_cast<double>(depthValues[index]),
                    0.75
                ) * 255.0
            )
        );

        const std::array<unsigned int, 4U> expectedPixel{
            expected, expected, expected, 255U
        };

        REQUIRE(
            checkPixel(
                interiorX,
                sampleY,
                expectedPixel,
                4U,
                "Depth sampling for shadow map " + std::to_string(index)
            ),
            "Selected depth texture should produce its expected grayscale value."
        );
    }

    std::cout << "[PASS] All ten shadow-map bindings produce their expected depth values.\n";

    // Refresh border: red = never rendered, amber = valid but unchanged,
    // green = refreshed this frame.
    REQUIRE_OPERATION(
        renderPreview(6U, 0.0F, 0.0F),
        "Red refresh-border preview should render."
    );

    REQUIRE(
        checkPixel(
            borderX, sampleY,
            {255U, 31U, 31U, 255U},
            5U,
            "Unrendered shadow map red border"
        ),
        "An unrendered map should have a red border."
    );

    REQUIRE_OPERATION(
        renderPreview(6U, 0.0F, 1.0F),
        "Amber refresh-border preview should render."
    );

    REQUIRE(
        checkPixel(
            borderX, sampleY,
            {255U, 166U, 20U, 255U},
            5U,
            "Valid unchanged shadow map amber border"
        ),
        "A valid unchanged map should have an amber border."
    );

    REQUIRE_OPERATION(
        renderPreview(6U, 1.0F, 1.0F),
        "Green refresh-border preview should render."
    );

    REQUIRE(
        checkPixel(
            borderX, sampleY,
            {26U, 255U, 51U, 255U},
            5U,
            "Recently updated shadow map green border"
        ),
        "A map refreshed this frame should have a green border."
    );

    std::cout << "[PASS] Red, amber, and green refresh-border pixels match expected values.\n";

    struct CascadePixelCase final
    {
        float viewDepth;
        std::array<unsigned int, 4U> expected;
        const char* description;
    };

    constexpr std::array<CascadePixelCase, 6U> cascadeCases{{
        {5.0F,   {255U, 41U, 31U, 255U}, "near cascade"},
        {12.0F,  {143U, 148U, 47U, 255U}, "near-to-middle blend midpoint"},
        {24.0F,  {31U, 255U, 64U, 255U}, "middle cascade"},
        {36.0F,  {38U, 176U, 159U, 255U}, "middle-to-far blend midpoint"},
        {60.0F,  {46U, 97U, 255U, 255U}, "far cascade"},
        {100.0F, {41U, 41U, 41U, 255U}, "beyond-far cutoff"}
    }};

    for (const CascadePixelCase& testCase : cascadeCases)
    {
        REQUIRE_OPERATION(
            renderCascadeDepth(testCase.viewDepth),
            "Cascade debug color should render and read back."
        );

        REQUIRE(
            checkPixel(
                interiorX,
                sampleY,
                testCase.expected,
                4U,
                std::string("Cascade visualization: ") + testCase.description
            ),
            "Cascade visualization pixel should match its expected color."
        );
    }

    std::cout
        << "[PASS] Six cascade regions and blend/cutoff colors match expected pixels.\n";
    std::cout << "Katz.Render.VulkanShadowDebug: PASS\n";

    return EXIT_SUCCESS;
}
