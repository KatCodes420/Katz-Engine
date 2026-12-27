#include <Katz/Math/Camera.hpp>
#include <Katz/Math/Transform3D.hpp>
#include <Katz/Render/DirectionalShadowCascades.hpp>
#include <Katz/Render/RenderUniforms.hpp>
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

    struct SceneVertex final
    {
        float x, y, z;
        float r, g, b;
        float nx, ny, nz;
    };

    struct ShadowCasterVertex final
    {
        float x, y, z;
    };

    struct alignas(16) SceneLightingBlockData final
    {
        Katz::Render::LightingUniformData lighting{};
        std::array<float, 4U> shadowDebugSettings{};
    };

    struct alignas(16) SceneShadowCameraBlockData final
    {
        std::array<std::array<float, 16U>, 3U>
            directionalLightViewProjection{};
        std::array<float, 4U> directionalCascadeSplits{};
        std::array<float, 4U> pointLightPositionRange{};
        std::array<std::array<float, 16U>, 6U>
            pointLightViewProjection{};
        std::array<float, 16U> spotLightViewProjection{};
        std::array<float, 4U> spotLightPositionRange{};
    };

    static_assert(sizeof(Katz::Render::CameraUniformData) == 80U);
    static_assert(sizeof(Katz::Render::ObjectUniformData) == 64U);
    static_assert(sizeof(SceneLightingBlockData) == 512U);
    static_assert(
        offsetof(SceneLightingBlockData, shadowDebugSettings) == 496U
    );
    static_assert(sizeof(SceneShadowCameraBlockData) == 688U);
    static_assert(
        offsetof(SceneShadowCameraBlockData, directionalCascadeSplits) == 192U
    );
    static_assert(
        offsetof(SceneShadowCameraBlockData, pointLightViewProjection) == 224U
    );
    static_assert(
        offsetof(SceneShadowCameraBlockData, spotLightViewProjection) == 608U
    );

    void SetIdentity(std::array<float, 16U>& matrix)
    {
        matrix.fill(0.0F);
        matrix[0] = 1.0F;
        matrix[5] = 1.0F;
        matrix[10] = 1.0F;
        matrix[15] = 1.0F;
    }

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
    deviceDesc.maximumGraphicsPipelineCount = 4U;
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

    std::vector<std::uint32_t> sceneVertexSpirv;
    std::vector<std::uint32_t> sceneFragmentSpirv;
    std::vector<std::uint32_t> shadowVertexSpirv;
    std::vector<std::uint32_t> shadowFragmentSpirv;

    REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "scene.vert.spv",
            sceneVertexSpirv,
            error
        ),
        "Production scene vertex SPIR-V should load."
    );
    REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "scene.frag.spv",
            sceneFragmentSpirv,
            error
        ),
        "Production scene fragment SPIR-V should load."
    );
    REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "shadow.vert.spv",
            shadowVertexSpirv,
            error
        ),
        "Production shadow vertex SPIR-V should load."
    );
    REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "shadow.frag.spv",
            shadowFragmentSpirv,
            error
        ),
        "Production shadow fragment SPIR-V should load."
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

    ShaderDesc sceneVertexShaderDesc{};
    sceneVertexShaderDesc.stage = ShaderStage::Vertex;
    ShaderDesc sceneFragmentShaderDesc{};
    sceneFragmentShaderDesc.stage = ShaderStage::Fragment;

    const ShaderCreateResult sceneVertexShader = device.CreateShader(
        sceneVertexShaderDesc,
        std::as_bytes(std::span{sceneVertexSpirv})
    );
    const ShaderCreateResult sceneFragmentShader = device.CreateShader(
        sceneFragmentShaderDesc,
        std::as_bytes(std::span{sceneFragmentSpirv})
    );

    REQUIRE_CREATED(
        sceneVertexShader,
        "Production scene vertex shader should be created."
    );
    REQUIRE_CREATED(
        sceneFragmentShader,
        "Production scene fragment shader should be created."
    );

    const ShaderCreateResult shadowVertexShader = device.CreateShader(
        sceneVertexShaderDesc,
        std::as_bytes(std::span{shadowVertexSpirv})
    );
    const ShaderCreateResult shadowFragmentShader = device.CreateShader(
        sceneFragmentShaderDesc,
        std::as_bytes(std::span{shadowFragmentSpirv})
    );

    REQUIRE_CREATED(
        shadowVertexShader,
        "Production shadow vertex shader should be created."
    );
    REQUIRE_CREATED(
        shadowFragmentShader,
        "Production shadow fragment shader should be created."
    );

    // Create ten real sampled D32 depth textures. Each receives a
    // different known clear value, allowing the shader's map selection
    // and depth conversion to be checked using rendered pixels.
    constexpr std::array<float, ShadowMapCount> depthValues{
        0.08F, 0.17F, 0.26F, 0.35F, 0.44F,
        0.53F, 0.62F, 0.71F, 0.80F, 0.89F
    };

    std::array<TextureHandle, ShadowMapCount> depthTextures{};
    std::array<TextureHandle, ShadowMapCount> colorTextures{};
    std::array<RenderTargetHandle, ShadowMapCount> depthTargets{};

    std::uint32_t mapExtent = 64U;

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
        colorTextures[index] = color.handle;

        RenderTargetDesc targetDesc{};
        targetDesc.colorAttachment = color.handle;
        targetDesc.depthAttachment = depth.handle;
        targetDesc.sampledDepthAttachment = true;

        const RenderTargetCreateResult target =
            device.CreateRenderTarget(targetDesc);

        REQUIRE_CREATED(target, "Sampled shadow render target should be created.");
        depthTargets[index] = target.handle;
    }

    RenderViewport mapViewport{
        0.0F, 0.0F,
        static_cast<float>(mapExtent),
        static_cast<float>(mapExtent),
        0.0F, 1.0F
    };

    ScissorRect mapScissor{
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

    // Replace one shadow map while keeping its texture, render target,
    // descriptor binding, viewport, and scissor dimensions synchronized.
    const auto replaceShadowMap =
        [&](std::size_t index,
            std::uint32_t descriptorBinding,
            std::uint32_t extent) -> bool
    {
        if (index >= ShadowMapCount || extent == 0U)
        {
            error = "Invalid shadow-map replacement index or extent.";
            return false;
        }

        TextureDesc depthDesc{};
        depthDesc.width = extent;
        depthDesc.height = extent;
        depthDesc.format = TextureFormat::Depth32_Float;

        const TextureCreateResult newDepth =
            device.CreateTexture(depthDesc);

        if (!newDepth.Succeeded())
        {
            error = newDepth.error.empty()
                ? "Failed to create replacement shadow depth texture."
                : newDepth.error;
            return false;
        }

        TextureDesc colorDesc{};
        colorDesc.width = extent;
        colorDesc.height = extent;
        colorDesc.format = TextureFormat::RGBA8_UNorm;

        const TextureCreateResult newColor =
            device.CreateTexture(colorDesc);

        if (!newColor.Succeeded())
        {
            std::string cleanupError;
            device.DestroyTexture(newDepth.handle, cleanupError);
            error = newColor.error.empty()
                ? "Failed to create replacement shadow color texture."
                : newColor.error;
            return false;
        }

        RenderTargetDesc targetDesc{};
        targetDesc.colorAttachment = newColor.handle;
        targetDesc.depthAttachment = newDepth.handle;
        targetDesc.sampledDepthAttachment = true;

        const RenderTargetCreateResult newTarget =
            device.CreateRenderTarget(targetDesc);

        if (!newTarget.Succeeded())
        {
            std::string cleanupError;
            device.DestroyTexture(newColor.handle, cleanupError);
            device.DestroyTexture(newDepth.handle, cleanupError);
            error = newTarget.error.empty()
                ? "Failed to create replacement shadow render target."
                : newTarget.error;
            return false;
        }

        if (!device.WriteDescriptorTexture(
                shadowSet.handle,
                descriptorBinding,
                0U,
                newDepth.handle,
                error
            ))
        {
            std::string cleanupError;
            device.DestroyRenderTarget(newTarget.handle, cleanupError);
            device.DestroyTexture(newColor.handle, cleanupError);
            device.DestroyTexture(newDepth.handle, cleanupError);
            return false;
        }

        if (!device.DestroyRenderTarget(depthTargets[index], error))
        {
            std::string restoreError;
            device.WriteDescriptorTexture(
                shadowSet.handle,
                descriptorBinding,
                0U,
                depthTextures[index],
                restoreError
            );

            std::string cleanupError;
            device.DestroyRenderTarget(newTarget.handle, cleanupError);
            device.DestroyTexture(newColor.handle, cleanupError);
            device.DestroyTexture(newDepth.handle, cleanupError);
            return false;
        }

        std::string cleanupError;
        const bool oldDepthDestroyed =
            device.DestroyTexture(depthTextures[index], cleanupError);
        const bool oldColorDestroyed =
            device.DestroyTexture(colorTextures[index], cleanupError);

        depthTextures[index] = newDepth.handle;
        colorTextures[index] = newColor.handle;
        depthTargets[index] = newTarget.handle;

        mapExtent = extent;
        mapViewport = {
            0.0F, 0.0F,
            static_cast<float>(extent),
            static_cast<float>(extent),
            0.0F, 1.0F
        };
        mapScissor = {0, 0, extent, extent};

        if (!oldDepthDestroyed || !oldColorDestroyed)
        {
            error = "Failed to release the previous shadow-map attachments.";
            return false;
        }

        return true;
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

    // Production scene uniform data. The camera and object transforms are
    // identity matrices; the receiver is inside directional cascade zero.
    CameraUniformData sceneCameraData{};
    SetIdentity(sceneCameraData.viewProjection);
    sceneCameraData.cameraPosition = {0.0F, 0.0F, 2.0F, 1.0F};

    ObjectUniformData sceneObjectData{};
    SetIdentity(sceneObjectData.model);

    SceneLightingBlockData sceneLightingData{};
    sceneLightingData.lighting.lightDirection = {
        0.0F, 0.0F, 1.0F, 0.0F
    };
    sceneLightingData.lighting.lightColorIntensity = {
        1.0F, 1.0F, 1.0F, 1.0F
    };
    // Ambient = 0, diffuse = 1, point-light count = 0,
    // spotlight count = 0. This isolates directional shadow visibility.
    sceneLightingData.lighting.surfaceResponse = {
        0.0F, 1.0F, 0.0F, 0.0F
    };
    sceneLightingData.shadowDebugSettings = {
        0.0F, 0.0F, 0.0F, 0.0F
    };

    SceneShadowCameraBlockData sceneShadowData{};
    for (auto& matrix : sceneShadowData.directionalLightViewProjection)
    {
        SetIdentity(matrix);
    }
    for (auto& matrix : sceneShadowData.pointLightViewProjection)
    {
        SetIdentity(matrix);
    }
    SetIdentity(sceneShadowData.spotLightViewProjection);
    sceneShadowData.directionalCascadeSplits = {
        12.0F, 36.0F, 90.0F, 0.10F
    };
    sceneShadowData.pointLightPositionRange = {
        0.0F, 0.0F, 0.0F, 10.0F
    };
    sceneShadowData.spotLightPositionRange = {
        0.0F, 0.0F, 0.0F, 10.0F
    };

    BufferDesc sceneCameraBufferDesc{};
    sceneCameraBufferDesc.sizeBytes = sizeof(sceneCameraData);
    sceneCameraBufferDesc.usage = BufferUsage::Uniform;
    sceneCameraBufferDesc.dynamic = true;
    const BufferCreateResult sceneCameraBuffer = device.CreateBuffer(
        sceneCameraBufferDesc,
        std::as_bytes(std::span{&sceneCameraData, 1U})
    );
    REQUIRE_CREATED(
        sceneCameraBuffer,
        "Production scene camera buffer should be created."
    );

    BufferDesc sceneObjectBufferDesc{};
    sceneObjectBufferDesc.sizeBytes = sizeof(sceneObjectData);
    sceneObjectBufferDesc.usage = BufferUsage::Uniform;
    sceneObjectBufferDesc.dynamic = true;
    const BufferCreateResult sceneObjectBuffer = device.CreateBuffer(
        sceneObjectBufferDesc,
        std::as_bytes(std::span{&sceneObjectData, 1U})
    );
    REQUIRE_CREATED(
        sceneObjectBuffer,
        "Production scene object buffer should be created."
    );

    BufferDesc sceneShadowBufferDesc{};
    sceneShadowBufferDesc.sizeBytes = sizeof(sceneShadowData);
    sceneShadowBufferDesc.usage = BufferUsage::Uniform;
    sceneShadowBufferDesc.dynamic = true;
    const BufferCreateResult sceneShadowBuffer = device.CreateBuffer(
        sceneShadowBufferDesc,
        std::as_bytes(std::span{&sceneShadowData, 1U})
    );
    REQUIRE_CREATED(
        sceneShadowBuffer,
        "Production scene shadow-camera buffer should be created."
    );

    DescriptorSetLayoutDesc sceneVertexLayoutDesc{};
    sceneVertexLayoutDesc.bindings = {{
        0U,
        DescriptorResourceType::UniformBuffer,
        ShaderStageFlags::Vertex,
        1U
    }};
    const DescriptorSetLayoutCreateResult sceneVertexLayout =
        device.CreateDescriptorSetLayout(sceneVertexLayoutDesc);
    REQUIRE_CREATED(
        sceneVertexLayout,
        "Production scene vertex uniform layout should be created."
    );

    DescriptorSetLayoutDesc sceneShadowLayoutDesc{};
    sceneShadowLayoutDesc.bindings = {{
        0U,
        DescriptorResourceType::UniformBuffer,
        ShaderStageFlags::Fragment,
        1U
    }};
    const DescriptorSetLayoutCreateResult sceneShadowLayout =
        device.CreateDescriptorSetLayout(sceneShadowLayoutDesc);
    REQUIRE_CREATED(
        sceneShadowLayout,
        "Production scene shadow uniform layout should be created."
    );

    const DescriptorSetCreateResult sceneCameraSet =
        device.CreateDescriptorSet(sceneVertexLayout.handle);
    const DescriptorSetCreateResult sceneObjectSet =
        device.CreateDescriptorSet(sceneVertexLayout.handle);
    const DescriptorSetCreateResult sceneShadowSet =
        device.CreateDescriptorSet(sceneShadowLayout.handle);

    REQUIRE_CREATED(
        sceneCameraSet,
        "Production scene camera descriptor set should be created."
    );
    REQUIRE_CREATED(
        sceneObjectSet,
        "Production scene object descriptor set should be created."
    );
    REQUIRE_CREATED(
        sceneShadowSet,
        "Production scene shadow descriptor set should be created."
    );

    REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            sceneCameraSet.handle, 0U, 0U,
            sceneCameraBuffer.handle, 0U, sizeof(sceneCameraData), error
        ),
        "Production scene camera descriptor should be written."
    );
    REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            sceneObjectSet.handle, 0U, 0U,
            sceneObjectBuffer.handle, 0U, sizeof(sceneObjectData), error
        ),
        "Production scene object descriptor should be written."
    );
    REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            sceneShadowSet.handle, 0U, 0U,
            sceneShadowBuffer.handle, 0U, sizeof(sceneShadowData), error
        ),
        "Production scene shadow descriptor should be written."
    );

    REQUIRE(
        device.IsDescriptorSetComplete(sceneCameraSet.handle) &&
        device.IsDescriptorSetComplete(sceneObjectSet.handle) &&
        device.IsDescriptorSetComplete(sceneShadowSet.handle),
        "Production scene uniform descriptor sets should be complete."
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

    // Third pipeline: the actual production scene vertex and fragment shaders.
    GraphicsPipelineDesc scenePipelineDesc{};
    scenePipelineDesc.vertexShader = sceneVertexShader.handle;
    scenePipelineDesc.fragmentShader = sceneFragmentShader.handle;
    scenePipelineDesc.topology = PrimitiveTopology::TriangleList;
    scenePipelineDesc.vertexInput.strideBytes = sizeof(SceneVertex);
    scenePipelineDesc.vertexInput.attributes = {
        {
            0U,
            VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(offsetof(SceneVertex, x))
        },
        {
            1U,
            VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(offsetof(SceneVertex, r))
        },
        {
            2U,
            VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(offsetof(SceneVertex, nx))
        }
    };
    scenePipelineDesc.rasterization.cullMode = CullMode::None;
    scenePipelineDesc.depthState.testEnable = false;
    scenePipelineDesc.depthState.writeEnable = false;
    scenePipelineDesc.colorBlend.enabled = false;
    scenePipelineDesc.descriptorSetLayouts = {
        sceneVertexLayout.handle,
        sceneVertexLayout.handle,
        lightingLayout.handle,
        sceneShadowLayout.handle,
        shadowLayout.handle
    };

    const GraphicsPipelineCreateResult scenePipeline =
        device.CreateGraphicsPipeline(scenePipelineDesc);
    REQUIRE_CREATED(
        scenePipeline,
        "Production scene graphics pipeline should be created."
    );

    constexpr std::array<SceneVertex, 3U> sceneVertices{{
        {-0.80F, -0.80F, 0.50F, 1.0F, 1.0F, 1.0F, 0.0F, 0.0F, 1.0F},
        { 0.80F, -0.80F, 0.50F, 1.0F, 1.0F, 1.0F, 0.0F, 0.0F, 1.0F},
        { 0.00F,  0.80F, 0.50F, 1.0F, 1.0F, 1.0F, 0.0F, 0.0F, 1.0F}
    }};

    BufferDesc sceneVertexBufferDesc{};
    sceneVertexBufferDesc.sizeBytes = sizeof(sceneVertices);
    sceneVertexBufferDesc.usage = BufferUsage::Vertex;
    const BufferCreateResult sceneVertexBuffer = device.CreateBuffer(
        sceneVertexBufferDesc,
        std::as_bytes(std::span{sceneVertices})
    );
    REQUIRE_CREATED(
        sceneVertexBuffer,
        "Production scene vertex buffer should be created."
    );

    // The +Z point-shadow face test needs a receiver facing -Z.
    std::array<SceneVertex, 3U> negativeNormalSceneVertices = sceneVertices;
    for (SceneVertex& vertex : negativeNormalSceneVertices)
    {
        vertex.nz = -1.0F;
    }

    BufferDesc negativeNormalSceneVertexBufferDesc{};
    negativeNormalSceneVertexBufferDesc.sizeBytes =
        sizeof(negativeNormalSceneVertices);
    negativeNormalSceneVertexBufferDesc.usage = BufferUsage::Vertex;

    const BufferCreateResult negativeNormalSceneVertexBuffer =
        device.CreateBuffer(
            negativeNormalSceneVertexBufferDesc,
            std::as_bytes(std::span{negativeNormalSceneVertices})
        );
    REQUIRE_CREATED(
        negativeNormalSceneVertexBuffer,
        "Negative-normal receiver vertex buffer should be created."
    );

    // Tilt the receiver around Y. Its normal has a 0.5 dot product
    // with the +Z directional light, increasing the required bias.
    constexpr std::array<SceneVertex, 3U> slopedSceneVertices{{
        {-0.25F, -0.80F, 0.0669873F, 1.0F, 1.0F, 1.0F, -0.8660254F, 0.0F, 0.5F},
        { 0.25F, -0.80F, 0.9330127F, 1.0F, 1.0F, 1.0F, -0.8660254F, 0.0F, 0.5F},
        { 0.00F,  0.80F, 0.5000000F, 1.0F, 1.0F, 1.0F, -0.8660254F, 0.0F, 0.5F}
    }};

    BufferDesc slopedSceneVertexBufferDesc{};
    slopedSceneVertexBufferDesc.sizeBytes = sizeof(slopedSceneVertices);
    slopedSceneVertexBufferDesc.usage = BufferUsage::Vertex;

    const BufferCreateResult slopedSceneVertexBuffer =
        device.CreateBuffer(
            slopedSceneVertexBufferDesc,
            std::as_bytes(std::span{slopedSceneVertices})
        );
    REQUIRE_CREATED(
        slopedSceneVertexBuffer,
        "Sloped receiver vertex buffer should be created."
    );

    // Match the runtime's depth-only shadow pipeline.
    GraphicsPipelineDesc shadowCasterPipelineDesc{};
    shadowCasterPipelineDesc.vertexShader = shadowVertexShader.handle;
    shadowCasterPipelineDesc.fragmentShader = shadowFragmentShader.handle;
    shadowCasterPipelineDesc.topology = PrimitiveTopology::TriangleList;
    shadowCasterPipelineDesc.vertexInput.strideBytes =
        sizeof(ShadowCasterVertex);
    shadowCasterPipelineDesc.vertexInput.attributes = {{
        0U,
        VertexAttributeFormat::Float32x3,
        static_cast<std::uint32_t>(offsetof(ShadowCasterVertex, x))
    }};
    shadowCasterPipelineDesc.rasterization.cullMode = CullMode::None;
    shadowCasterPipelineDesc.depthState.testEnable = true;
    shadowCasterPipelineDesc.depthState.writeEnable = true;
    shadowCasterPipelineDesc.depthState.compareOperation =
        CompareOperation::Less;
    shadowCasterPipelineDesc.colorBlend.enabled = false;
    shadowCasterPipelineDesc.colorBlend.writeMask = ColorWriteMask::None;
    shadowCasterPipelineDesc.descriptorSetLayouts = {
        sceneVertexLayout.handle,
        sceneVertexLayout.handle
    };

    const GraphicsPipelineCreateResult shadowCasterPipeline =
        device.CreateGraphicsPipeline(shadowCasterPipelineDesc);
    REQUIRE_CREATED(
        shadowCasterPipeline,
        "Production depth-only shadow pipeline should be created."
    );

    // Two triangles form a square in the local XY plane.
    // The directional test uses identity; point tests orient it per face.
    constexpr std::array<ShadowCasterVertex, 6U> shadowCasterVertices{{
        {-0.18F, -0.18F, 0.0F},
        { 0.18F, -0.18F, 0.0F},
        { 0.18F,  0.18F, 0.0F},
        {-0.18F, -0.18F, 0.0F},
        { 0.18F,  0.18F, 0.0F},
        {-0.18F,  0.18F, 0.0F}
    }};

    BufferDesc shadowCasterBufferDesc{};
    shadowCasterBufferDesc.sizeBytes = sizeof(shadowCasterVertices);
    shadowCasterBufferDesc.usage = BufferUsage::Vertex;
    const BufferCreateResult shadowCasterBuffer = device.CreateBuffer(
        shadowCasterBufferDesc,
        std::as_bytes(std::span{shadowCasterVertices})
    );
    REQUIRE_CREATED(
        shadowCasterBuffer,
        "Shadow caster vertex buffer should be created."
    );

    // Match the sloped receiver triangle so the depth map contains
    // the same world-space plane used by the production scene shader.
    constexpr std::array<ShadowCasterVertex, 3U> slopedShadowCasterVertices{{
        {-0.25F, -0.80F, 0.0669873F},
        { 0.25F, -0.80F, 0.9330127F},
        { 0.00F,  0.80F, 0.5000000F}
    }};

    BufferDesc slopedShadowCasterBufferDesc{};
    slopedShadowCasterBufferDesc.sizeBytes =
        sizeof(slopedShadowCasterVertices);
    slopedShadowCasterBufferDesc.usage = BufferUsage::Vertex;

    const BufferCreateResult slopedShadowCasterBuffer =
        device.CreateBuffer(
            slopedShadowCasterBufferDesc,
            std::as_bytes(std::span{slopedShadowCasterVertices})
        );
    REQUIRE_CREATED(
        slopedShadowCasterBuffer,
        "Sloped depth-only caster vertex buffer should be created."
    );

    // Update both buffers with matching geometry for a chosen surface angle.
    // The center remains at z=0.5; the triangle narrows as the slope increases
    // so its depth remains inside the normalized clip range.
    const auto updateSlopedReceiverAngle =
        [&](float angleRadians) -> bool
    {
        const float sine = std::sin(angleRadians);
        const float cosine = std::cos(angleRadians);

        if (!std::isfinite(sine) ||
            !std::isfinite(cosine) ||
            sine <= 0.0F ||
            cosine <= 0.0F)
        {
            return false;
        }

        const float slope = sine / cosine;
        constexpr float maximumDepthExcursion = 0.4330127F;
        const float candidateHalfWidth =
            maximumDepthExcursion / slope;
        constexpr float maximumHalfWidth = 0.25F;
        const float halfWidth =
            candidateHalfWidth < maximumHalfWidth
                ? candidateHalfWidth
                : maximumHalfWidth;

        if (!std::isfinite(slope) ||
            !std::isfinite(halfWidth) ||
            slope <= 0.0F ||
            halfWidth <= 0.0F)
        {
            return false;
        }

        const std::array<SceneVertex, 3U> receiverVertices{{
            {
                -halfWidth, -0.80F, 0.5F - slope * halfWidth,
                1.0F, 1.0F, 1.0F, -sine, 0.0F, cosine
            },
            {
                halfWidth, -0.80F, 0.5F + slope * halfWidth,
                1.0F, 1.0F, 1.0F, -sine, 0.0F, cosine
            },
            {
                0.0F, 0.80F, 0.5F,
                1.0F, 1.0F, 1.0F, -sine, 0.0F, cosine
            }
        }};

        const std::array<ShadowCasterVertex, 3U> casterVertices{{
            {-halfWidth, -0.80F, 0.5F - slope * halfWidth},
            { halfWidth, -0.80F, 0.5F + slope * halfWidth},
            { 0.0F,       0.80F, 0.5F}
        }};

        return (
            device.WriteBuffer(
                slopedSceneVertexBuffer.handle,
                0U,
                std::as_bytes(std::span{receiverVertices}),
                error
            ) &&
            device.WriteBuffer(
                slopedShadowCasterBuffer.handle,
                0U,
                std::as_bytes(std::span{casterVertices}),
                error
            )
        );
    };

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

    // Upload the production lighting block. Set 2 in scene.frag uses the
    // same 512-byte buffer and descriptor layout already created above.
    REQUIRE_OPERATION(
        device.WriteBuffer(
            uniformBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneLightingData, 1U}),
            error
        ),
        "Production scene lighting uniforms should upload."
    );

    const auto clearDirectionalCascade = [&](
        std::size_t cascade,
        float depth
    ) -> bool
    {
        if (cascade >= 3U || !device.BeginFrame(error))
        {
            return false;
        }

        const bool clearOk =
            device.BindRenderTarget(depthTargets[6U + cascade], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(depth, error);

        if (!clearOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    const auto clearCascadeZero = [&](float depth) -> bool
    {
        return clearDirectionalCascade(0U, depth);
    };

    const auto renderProductionScene = [&](
        bool useNegativeZNormal = false,
        bool useSlopedReceiver = false
    ) -> bool
    {
        if (!device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneCameraData, 1U}),
                error
            ) ||
            !device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneObjectData, 1U}),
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
            device.BindGraphicsPipeline(scenePipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindDescriptorSet(2U, lightingSet.handle, error) &&
            device.BindDescriptorSet(3U, sceneShadowSet.handle, error) &&
            device.BindDescriptorSet(4U, shadowSet.handle, error) &&
            device.BindVertexBuffer(
                useSlopedReceiver
                    ? slopedSceneVertexBuffer.handle
                    : (useNegativeZNormal
                        ? negativeNormalSceneVertexBuffer.handle
                        : sceneVertexBuffer.handle),
                0U,
                error
            ) &&
            device.Draw(3U, 1U, 0U, 0U, error);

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

    // Exercise production directional cascade selection and blending.
    constexpr std::uint32_t cascadeTestCenterX = TargetWidth / 2U;
    constexpr std::uint32_t cascadeTestCenterY = TargetHeight / 2U;
    // The test camera keeps the receiver at the same screen size while
    // changing its actual perspective view depth (gl_Position.w).
    const CameraUniformData defaultCascadeTestCameraData = sceneCameraData;

    const auto setCascadeTestViewDepth = [&](float viewDepth) -> bool
    {
        if (!std::isfinite(viewDepth) || viewDepth <= 0.0F)
        {
            error = "Cascade test view depth must be finite and positive.";
            return false;
        }

        Katz::Math::CameraDesc cameraDesc{};
        cameraDesc.transform.position = {
            0.0F, 0.0F, viewDepth + 0.5F
        };
        cameraDesc.transform.rotation =
            Katz::Math::Quaternion::FromEulerRadians({
                0.0F, 0.0F, 0.0F
            });
        cameraDesc.projectionType =
            Katz::Math::CameraProjectionType::Perspective;
        cameraDesc.verticalFovRadians =
            2.0F * std::atan(0.80F / viewDepth);
        cameraDesc.aspectRatio =
            static_cast<float>(TargetWidth) /
            static_cast<float>(TargetHeight);
        cameraDesc.nearPlane = 0.1F;
        cameraDesc.farPlane = 120.0F;

        const auto camera = Katz::Math::Camera::Create(cameraDesc, error);
        if (!camera.has_value())
        {
            return false;
        }

        if (Katz::Math::Dot(
                camera->GetForward(),
                Katz::Math::Vector3{0.0F, 0.0F, -1.0F}
            ) < 0.999F)
        {
            error = "Cascade test camera must look along negative Z.";
            return false;
        }

        Katz::Render::CameraUniformData cameraData{};
        if (!Katz::Render::BuildCameraUniformData(
                *camera,
                cameraData,
                error
            ))
        {
            return false;
        }

        sceneCameraData = cameraData;
        return true;
    };

    struct ProductionCascadeSelectionCase final
    {
        float viewDepth;
        std::size_t selectedCascade;
        const char* label;
    };

    constexpr std::array<ProductionCascadeSelectionCase, 3U>
        productionCascadeSelectionCases{{
            {5.0F,  0U, "near"},
            {24.0F, 1U, "middle"},
            {60.0F, 2U, "far"}
        }};

    // Each cascade must independently control its own part of the view.
    // A shadow in the next cascade must not affect the current cascade.
    for (const ProductionCascadeSelectionCase& testCase :
         productionCascadeSelectionCases)
    {
        REQUIRE_OPERATION(
            setCascadeTestViewDepth(testCase.viewDepth),
            "Production cascade test camera should be configured."
        );

        for (std::size_t cascade = 0U; cascade < 3U; ++cascade)
        {
            REQUIRE_OPERATION(
                clearDirectionalCascade(cascade, 1.0F),
                "All production cascade maps should initialize as fully lit."
            );
        }

        const std::size_t nonSelectedCascade =
            (testCase.selectedCascade + 1U) % 3U;

        REQUIRE_OPERATION(
            clearDirectionalCascade(nonSelectedCascade, 0.0F),
            "Non-selected cascade should receive the shadow test depth."
        );

        REQUIRE_OPERATION(
            renderProductionScene(),
            "Production scene should render the non-selected cascade case."
        );

        REQUIRE(
            checkPixel(
                cascadeTestCenterX,
                cascadeTestCenterY,
                {255U, 255U, 255U, 255U},
                8U,
                std::string("Non-selected cascade isolation: ") +
                    testCase.label
            ),
            "A shadow in a non-selected cascade must not shadow this receiver."
        );

        REQUIRE_OPERATION(
            clearDirectionalCascade(nonSelectedCascade, 1.0F),
            "Non-selected cascade should return to fully lit depth."
        );

        REQUIRE_OPERATION(
            clearDirectionalCascade(testCase.selectedCascade, 0.0F),
            "Selected cascade should receive the shadow test depth."
        );

        REQUIRE_OPERATION(
            renderProductionScene(),
            "Production scene should render the selected cascade case."
        );

        REQUIRE(
            checkPixel(
                cascadeTestCenterX,
                cascadeTestCenterY,
                {0U, 0U, 0U, 255U},
                8U,
                std::string("Selected production cascade: ") +
                    testCase.label
            ),
            "The selected cascade must shadow its receiver."
        );

        std::cout
            << "[PASS] Production "
            << testCase.label
            << " cascade selection at view depth "
            << testCase.viewDepth
            << ".\n";
    }

    // At the center of each blend band, smoothstep must combine the two
    // neighboring cascade visibilities equally (50% shadow, 50% lit).
    constexpr std::array<float, 2U> cascadeBlendMidpoints{
        12.0F, 36.0F
    };

    for (std::size_t blendIndex = 0U;
         blendIndex < cascadeBlendMidpoints.size();
         ++blendIndex)
    {
        const float viewDepth = cascadeBlendMidpoints[blendIndex];
        const std::size_t nearCascade = blendIndex;
        const std::size_t farCascade = blendIndex + 1U;

        REQUIRE_OPERATION(
            setCascadeTestViewDepth(viewDepth),
            "Cascade blend midpoint camera should be configured."
        );

        REQUIRE_OPERATION(
            clearDirectionalCascade(0U, 1.0F),
            "Cascade zero should initialize for blend testing."
        );
        REQUIRE_OPERATION(
            clearDirectionalCascade(1U, 1.0F),
            "Cascade one should initialize for blend testing."
        );
        REQUIRE_OPERATION(
            clearDirectionalCascade(2U, 1.0F),
            "Cascade two should initialize for blend testing."
        );

        REQUIRE_OPERATION(
            clearDirectionalCascade(nearCascade, 0.0F),
            "Near side of cascade blend should be shadowed."
        );

        REQUIRE_OPERATION(
            renderProductionScene(),
            "Production scene should render the first cascade blend midpoint."
        );

        REQUIRE(
            checkPixel(
                cascadeTestCenterX,
                cascadeTestCenterY,
                {128U, 128U, 128U, 255U},
                12U,
                std::string("Cascade blend midpoint at view depth ") +
                    std::to_string(viewDepth)
            ),
            "Cascade midpoint should blend shadowed and lit maps equally."
        );

        REQUIRE_OPERATION(
            clearDirectionalCascade(nearCascade, 1.0F),
            "Near side of cascade blend should return to fully lit."
        );

        REQUIRE_OPERATION(
            clearDirectionalCascade(farCascade, 0.0F),
            "Far side of cascade blend should become shadowed."
        );

        REQUIRE_OPERATION(
            renderProductionScene(),
            "Production scene should render the reversed cascade blend midpoint."
        );

        REQUIRE(
            checkPixel(
                cascadeTestCenterX,
                cascadeTestCenterY,
                {128U, 128U, 128U, 255U},
                12U,
                std::string("Reversed cascade blend midpoint at view depth ") +
                    std::to_string(viewDepth)
            ),
            "Reversing the cascade shadow maps should preserve the 50% blend."
        );

        std::cout
            << "[PASS] Production cascade blend midpoint at view depth "
            << viewDepth << ".\n";
    }

    // Sweep both production cascade blend bands while keeping the receiver
    // fixed in world space. Compare actual Vulkan pixel brightness against
    // the smoothstep visibility expected from the production shader.
    const float savedCascadeBlendFraction =
        sceneShadowData.directionalCascadeSplits[3];

    sceneShadowData.directionalCascadeSplits[3] =
        Katz::Render::DirectionalShadowCascadeBlendFraction;

    REQUIRE_OPERATION(
        device.WriteBuffer(
            sceneShadowBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneShadowData, 1U}),
            error
        ),
        "Production cascade blend fraction should be uploaded."
    );

    constexpr std::array<float, 2U> cascadeTransitionSplits{
        12.0F, 36.0F
    };
    constexpr std::array<const char*, 2U> cascadeTransitionLabels{
        "first", "second"
    };
    constexpr std::size_t cascadeTransitionSampleCount = 9U;
    constexpr unsigned int cascadeTransitionBrightnessTolerance = 8U;

    for (std::size_t transition = 0U;
         transition < cascadeTransitionSplits.size();
         ++transition)
    {
        const float splitDistance = cascadeTransitionSplits[transition];
        const float blendWidth =
            splitDistance *
            Katz::Render::DirectionalShadowCascadeBlendFraction;
        const float blendStart = splitDistance - blendWidth;
        const float blendEnd = splitDistance + blendWidth;
        const std::size_t nearCascade = transition;
        const std::size_t farCascade = transition + 1U;

        for (std::size_t direction = 0U; direction < 2U; ++direction)
        {
            // First sweep: near shadow to far lit.
            // Second sweep: near lit to far shadow.
            const bool nearIsShadowed = direction == 0U;
            const float nearDepth = nearIsShadowed ? 0.0F : 1.0F;
            const float farDepth = nearIsShadowed ? 1.0F : 0.0F;

            for (std::size_t cascade = 0U; cascade < 3U; ++cascade)
            {
                REQUIRE_OPERATION(
                    clearDirectionalCascade(cascade, 1.0F),
                    "Cascade transition sweep maps should initialize as lit."
                );
            }

            REQUIRE_OPERATION(
                clearDirectionalCascade(nearCascade, nearDepth),
                "Near cascade should receive its transition sweep depth."
            );
            REQUIRE_OPERATION(
                clearDirectionalCascade(farCascade, farDepth),
                "Far cascade should receive its transition sweep depth."
            );

            unsigned int previousBrightness = 0U;

            for (std::size_t sample = 0U;
                 sample < cascadeTransitionSampleCount;
                 ++sample)
            {
                const float sampleFraction =
                    static_cast<float>(sample) /
                    static_cast<float>(cascadeTransitionSampleCount - 1U);

                const float viewDepth =
                    blendStart + (blendEnd - blendStart) * sampleFraction;

                REQUIRE_OPERATION(
                    setCascadeTestViewDepth(viewDepth),
                    "Camera should move to the requested cascade blend sample."
                );

                REQUIRE_OPERATION(
                    renderProductionScene(),
                    "Production scene should render a cascade transition sample."
                );

                const unsigned int actualBrightness =
                    std::to_integer<unsigned int>(
                        pixels[pixelOffset(
                            cascadeTestCenterX,
                            cascadeTestCenterY
                        )]
                    );

                // GLSL smoothstep: t*t*(3 - 2*t).
                const float smoothBlend =
                    sampleFraction * sampleFraction *
                    (3.0F - 2.0F * sampleFraction);

                const float expectedVisibility = nearIsShadowed
                    ? smoothBlend
                    : 1.0F - smoothBlend;

                const unsigned int expectedBrightness =
                    static_cast<unsigned int>(
                        std::lround(expectedVisibility * 255.0F)
                    );

                const unsigned int brightnessDifference =
                    actualBrightness > expectedBrightness
                    ? actualBrightness - expectedBrightness
                    : expectedBrightness - actualBrightness;

                const std::string sampleDescription =
                    std::string(cascadeTransitionLabels[transition]) +
                    " cascade transition, " +
                    (nearIsShadowed ? "shadow-to-lit" : "lit-to-shadow") +
                    ", sample " + std::to_string(sample) +
                    ", depth " + std::to_string(viewDepth);

                REQUIRE(
                    brightnessDifference <=
                        cascadeTransitionBrightnessTolerance,
                    sampleDescription +
                        ": rendered brightness should match smoothstep. "
                        "Expected " + std::to_string(expectedBrightness) +
                        ", received " + std::to_string(actualBrightness) + "."
                );

                if (sample > 0U)
                {
                    const bool monotonic = nearIsShadowed
                        ? actualBrightness >= previousBrightness
                        : actualBrightness <= previousBrightness;

                    REQUIRE(
                        monotonic,
                        sampleDescription +
                            ": cascade transition brightness should be monotonic."
                    );
                }

                previousBrightness = actualBrightness;
            }

            std::cout
                << "[PASS] "
                << cascadeTransitionLabels[transition]
                << " cascade transition "
                << (nearIsShadowed ? "shadow-to-lit" : "lit-to-shadow")
                << " follows the expected smoothstep profile across "
                << cascadeTransitionSampleCount << " samples.\n";
        }
    }

    // Restore the original blend fraction and camera used by later tests.
    sceneShadowData.directionalCascadeSplits[3] =
        savedCascadeBlendFraction;

    REQUIRE_OPERATION(
        device.WriteBuffer(
            sceneShadowBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneShadowData, 1U}),
            error
        ),
        "Original cascade blend fraction should be restored."
    );

    // Restore the original camera used by the remaining shadow tests.
    sceneCameraData = defaultCascadeTestCameraData;

    std::cout
        << "[PASS] All three production cascades and both blend bands.\n";

    // Exercise the runtime's actual fitted directional cascade cameras
    // with real caster geometry and the production scene shadow shader.
    const CameraUniformData savedFittedCascadeSceneCameraData =
        sceneCameraData;
    const ObjectUniformData savedFittedCascadeSceneObjectData =
        sceneObjectData;
    const SceneShadowCameraBlockData savedFittedCascadeShadowData =
        sceneShadowData;
    const SceneLightingBlockData savedFittedCascadeLightingData =
        sceneLightingData;

    constexpr std::array<float, 3U> fittedCascadeSplits{
        12.0F, 36.0F, 90.0F
    };
    constexpr float fittedCascadeBlendFraction =
        Katz::Render::DirectionalShadowCascadeBlendFraction;
    constexpr Katz::Math::Vector3 fittedCascadeLightDirection{
        0.0F, 0.0F, 1.0F
    };

    Katz::Math::CameraDesc fittedViewCameraDesc{};
    fittedViewCameraDesc.transform.position = {0.0F, 3.0F, 12.0F};
    fittedViewCameraDesc.transform.rotation =
        Katz::Math::Quaternion::FromAxisAngle(
            {1.0F, 0.0F, 0.0F},
            0.0F
        );
    fittedViewCameraDesc.projectionType =
        Katz::Math::CameraProjectionType::Perspective;
    fittedViewCameraDesc.verticalFovRadians = 1.0471975512F;
    fittedViewCameraDesc.aspectRatio = 16.0F / 9.0F;
    fittedViewCameraDesc.nearPlane = 0.1F;
    fittedViewCameraDesc.farPlane = 200.0F;

    const auto fittedViewCamera = Katz::Math::Camera::Create(
        fittedViewCameraDesc,
        error
    );

    REQUIRE(
        fittedViewCamera.has_value(),
        "Runtime-style perspective camera should be valid for fitted cascades."
    );

    std::array<
        Katz::Render::DirectionalShadowCascadeRange,
        Katz::Render::DirectionalShadowCascadeCount
    > fittedCascadeRanges{};

    REQUIRE_OPERATION(
        Katz::Render::BuildDirectionalShadowCascadeRanges(
            fittedViewCameraDesc.nearPlane,
            fittedCascadeSplits,
            fittedCascadeBlendFraction,
            fittedCascadeRanges,
            error
        ),
        "Production cascade ranges should be built for the runtime camera."
    );

    std::array<
        std::optional<Katz::Math::Camera>,
        Katz::Render::DirectionalShadowCascadeCount
    > fittedDirectionalCameras{};

    std::array<
        Katz::Math::CameraDesc,
        Katz::Render::DirectionalShadowCascadeCount
    > fittedDirectionalCameraDescs{};

    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        const auto& range = fittedCascadeRanges[cascade];

        REQUIRE_OPERATION(
            Katz::Render::BuildDirectionalShadowCascadeCameraDesc(
                *fittedViewCamera,
                fittedCascadeLightDirection,
                range.nearDistance,
                range.farDistance,
                mapExtent,
                fittedDirectionalCameraDescs[cascade],
                error
            ),
            "Production cascade camera fitter should create a valid camera description."
        );

        const auto fittedCamera = Katz::Math::Camera::Create(
            fittedDirectionalCameraDescs[cascade],
            error
        );

        REQUIRE(
            fittedCamera.has_value(),
            "Fitted directional cascade camera should be valid."
        );

        fittedDirectionalCameras[cascade].emplace(*fittedCamera);

        // Shadow sampling uses the raw runtime view-projection matrix.
        // BuildCameraUniformData applies the Vulkan Y flip only to caster
        // rasterization, matching the runtime's shader sampling convention.
        sceneShadowData.directionalLightViewProjection[cascade] =
            fittedCamera->GetViewProjectionMatrix().Data();
    }

    sceneShadowData.directionalCascadeSplits = {
        fittedCascadeSplits[0],
        fittedCascadeSplits[1],
        fittedCascadeSplits[2],
        fittedCascadeBlendFraction
    };

    sceneLightingData.lighting.lightDirection = {
        fittedCascadeLightDirection.x,
        fittedCascadeLightDirection.y,
        fittedCascadeLightDirection.z,
        0.0F
    };
    sceneLightingData.lighting.lightColorIntensity = {
        1.0F, 1.0F, 1.0F, 1.0F
    };
    sceneLightingData.lighting.surfaceResponse = {
        0.0F, 1.0F, 0.0F, 0.0F
    };

    Katz::Render::CameraUniformData fittedReceiverCameraData{};

    REQUIRE_OPERATION(
        Katz::Render::BuildCameraUniformData(
            *fittedViewCamera,
            fittedReceiverCameraData,
            error
        ),
        "Runtime view camera uniform data should build."
    );

    sceneCameraData = fittedReceiverCameraData;

    REQUIRE_OPERATION(
        device.WriteBuffer(
            uniformBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneLightingData, 1U}),
            error
        ) &&
        device.WriteBuffer(
            sceneShadowBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneShadowData, 1U}),
            error
        ),
        "Fitted cascade lighting and matrices should upload."
    );

    // Initialize every directional depth image before sampling any of them.
    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        REQUIRE_OPERATION(
            clearDirectionalCascade(cascade, 1.0F),
            "Fitted cascade depth map should initialize as fully lit."
        );
    }

    // Render a real square caster into each fitted orthographic camera.
    // The receiver is placed at the center of that cascade's perspective
    // slice, and the caster is offset toward the directional light.
    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        const auto& range = fittedCascadeRanges[cascade];
        const auto& cascadeCamera =
            *fittedDirectionalCameras[cascade];
        const auto& cascadeCameraDesc =
            fittedDirectionalCameraDescs[cascade];

        const float receiverViewDepth =
            (range.nearDistance + range.farDistance) * 0.5F;

        const Katz::Math::Vector3 receiverPosition =
            fittedViewCamera->GetPosition() +
            fittedViewCamera->GetForward() * receiverViewDepth;

        // The scene triangle is centered at local Z=0.5.
        Katz::Math::Transform3D receiverTransform{};
        receiverTransform.position = {
            receiverPosition.x,
            receiverPosition.y,
            receiverPosition.z - 0.5F
        };
        sceneObjectData.model = receiverTransform.GetMatrix().Data();

        const float worldUnitsPerTexel =
            cascadeCameraDesc.orthographicWidth /
            static_cast<float>(mapExtent);

        const float casterHalfExtent = worldUnitsPerTexel * 3.0F;
        const float casterScale = casterHalfExtent / 0.18F;

        // This normalized orthographic depth offset is 0.01, comfortably
        // greater than the production directional minimum bias of 0.0002.
        const float casterLightOffset =
            cascadeCameraDesc.farPlane * 0.01F;

        Katz::Math::Transform3D casterTransform{};
        casterTransform.position =
            receiverPosition +
            fittedCascadeLightDirection * casterLightOffset;
        casterTransform.scale = {
            casterScale,
            casterScale,
            1.0F
        };

        Katz::Render::ObjectUniformData casterObjectData{};
        casterObjectData.model = casterTransform.GetMatrix().Data();

        Katz::Render::CameraUniformData casterCameraData{};

        REQUIRE_OPERATION(
            Katz::Render::BuildCameraUniformData(
                cascadeCamera,
                casterCameraData,
                error
            ),
            "Fitted orthographic cascade camera uniforms should build."
        );

        REQUIRE_OPERATION(
            device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&casterCameraData, 1U}),
                error
            ) &&
            device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{&casterObjectData, 1U}),
                error
            ),
            "Fitted cascade caster camera and object uniforms should upload."
        );

        REQUIRE_OPERATION(
            device.BeginFrame(error),
            "Fitted cascade caster frame should begin."
        );

        const bool cascadeDrawOk =
            device.BindRenderTarget(depthTargets[6U + cascade], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(
                shadowCasterBuffer.handle,
                0U,
                error
            ) &&
            device.Draw(6U, 1U, 0U, 0U, error);

        if (!cascadeDrawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            error += " Fitted cascade caster rendering failed.";
            if (!abortError.empty())
            {
                error += " " + abortError;
            }
            return EXIT_FAILURE;
        }

        REQUIRE_OPERATION(
            device.EndFrame(error),
            "Fitted cascade caster frame should end."
        );

        // The production scene shader now samples the newly rendered map
        // using the matching fitted matrix and the real perspective depth.
        REQUIRE_OPERATION(
            renderProductionScene(),
            "Production scene should render the fitted cascade receiver."
        );

        REQUIRE(
            checkPixel(
                cascadeTestCenterX,
                cascadeTestCenterY,
                {0U, 0U, 0U, 255U},
                12U,
                std::string("Real fitted cascade caster shadow, cascade ") +
                    std::to_string(cascade)
            ),
            "Each fitted directional cascade should shadow its real receiver."
        );

        std::cout
            << "[PASS] Real fitted directional cascade "
            << cascade
            << " caster and receiver at view depth "
            << receiverViewDepth << ".\n";
    }

    std::cout
        << "[PASS] All three fitted directional cascade cameras render and sample real shadows.\n";

    // Rotate the directional light while keeping each caster and receiver
    // fixed in world space. Refit and rerender every cascade for each angle.
    struct DirectionalLightRotationCase final
    {
        const char* label;
        Katz::Math::Vector3 direction;
    };

    constexpr std::array<DirectionalLightRotationCase, 5U>
        directionalLightRotationCases{{
            {"baseline", { 0.0000000F,  0.0000000F, 0.9659258F}},
            {"yaw +15 degrees", { 0.2588190F,  0.0000000F, 0.9659258F}},
            {"yaw -15 degrees", {-0.2588190F,  0.0000000F, 0.9659258F}},
            {"pitch +15 degrees", { 0.0000000F,  0.2588190F, 0.9659258F}},
            {"pitch -15 degrees", { 0.0000000F, -0.2588190F, 0.9659258F}}
        }};

    // Keep the original caster positions and sizes fixed for the whole
    // sweep. Only the light direction and fitted shadow cameras change.
    std::array<
        Katz::Render::ObjectUniformData,
        Katz::Render::DirectionalShadowCascadeCount
    > stationaryRotationCasterObjects{};

    std::array<
        Katz::Math::Vector3,
        Katz::Render::DirectionalShadowCascadeCount
    > stationaryRotationReceiverPositions{};

    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        const auto& range = fittedCascadeRanges[cascade];
        const float receiverViewDepth =
            (range.nearDistance + range.farDistance) * 0.5F;

        const Katz::Math::Vector3 receiverPosition =
            fittedViewCamera->GetPosition() +
            fittedViewCamera->GetForward() * receiverViewDepth;

        stationaryRotationReceiverPositions[cascade] =
            receiverPosition;

        const auto& baseCascadeDesc =
            fittedDirectionalCameraDescs[cascade];

        const float worldUnitsPerTexel =
            baseCascadeDesc.orthographicWidth /
            static_cast<float>(mapExtent);
        const float casterHalfExtent = worldUnitsPerTexel * 3.0F;
        const float casterScale = casterHalfExtent / 0.18F;
        const float casterLightOffset =
            baseCascadeDesc.farPlane * 0.01F;

        Katz::Math::Transform3D stationaryCasterTransform{};
        stationaryCasterTransform.position =
            receiverPosition +
            fittedCascadeLightDirection * casterLightOffset;
        stationaryCasterTransform.scale = {
            casterScale,
            casterScale,
            1.0F
        };

        stationaryRotationCasterObjects[cascade].model =
            stationaryCasterTransform.GetMatrix().Data();
    }

    // Render one fixed caster into a selected directional cascade.
    const auto renderStationaryDirectionalCaster = [&](
        std::size_t cascade,
        const Katz::Math::Camera& shadowCamera
    ) -> bool
    {
        Katz::Render::CameraUniformData casterCameraData{};

        if (!Katz::Render::BuildCameraUniformData(
                shadowCamera,
                casterCameraData,
                error
            ))
        {
            return false;
        }

        if (!device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&casterCameraData, 1U}),
                error
            ) ||
            !device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{
                    &stationaryRotationCasterObjects[cascade], 1U
                }),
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
            device.BindRenderTarget(depthTargets[6U + cascade], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(shadowCasterBuffer.handle, 0U, error) &&
            device.Draw(6U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);

            if (!abortError.empty())
            {
                error += " " + abortError;
            }

            return false;
        }

        return device.EndFrame(error);
    };

    sceneCameraData = fittedReceiverCameraData;

    for (const DirectionalLightRotationCase& rotationCase :
         directionalLightRotationCases)
    {
        const Katz::Math::Vector3 rotatedLightDirection =
            Katz::Math::Normalize(rotationCase.direction);

        sceneLightingData.lighting.lightDirection = {
            rotatedLightDirection.x,
            rotatedLightDirection.y,
            rotatedLightDirection.z,
            0.0F
        };

        REQUIRE_OPERATION(
            device.WriteBuffer(
                uniformBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneLightingData, 1U}),
                error
            ),
            "Rotated directional-light settings should upload."
        );

        for (std::size_t cascade = 0U;
             cascade < Katz::Render::DirectionalShadowCascadeCount;
             ++cascade)
        {
            const auto& range = fittedCascadeRanges[cascade];

            Katz::Math::CameraDesc rotatedCascadeDesc{};

            REQUIRE_OPERATION(
                Katz::Render::BuildDirectionalShadowCascadeCameraDesc(
                    *fittedViewCamera,
                    rotatedLightDirection,
                    range.nearDistance,
                    range.farDistance,
                    mapExtent,
                    rotatedCascadeDesc,
                    error
                ),
                "Rotated directional light should produce a valid fitted cascade."
            );

            const auto rotatedCascadeCamera = Katz::Math::Camera::Create(
                rotatedCascadeDesc,
                error
            );

            REQUIRE(
                rotatedCascadeCamera.has_value(),
                "Rotated directional cascade camera should be valid."
            );

            sceneShadowData.directionalLightViewProjection[cascade] =
                rotatedCascadeCamera->GetViewProjectionMatrix().Data();

            REQUIRE_OPERATION(
                device.WriteBuffer(
                    sceneShadowBuffer.handle,
                    0U,
                    std::as_bytes(std::span{&sceneShadowData, 1U}),
                    error
                ),
                "Rotated directional cascade matrix should upload."
            );

            REQUIRE_OPERATION(
                renderStationaryDirectionalCaster(
                    cascade,
                    *rotatedCascadeCamera
                ),
                "Stationary caster should render with the rotated light."
            );

            Katz::Math::Transform3D stationaryReceiverTransform{};
            stationaryReceiverTransform.position = {
                stationaryRotationReceiverPositions[cascade].x,
                stationaryRotationReceiverPositions[cascade].y,
                stationaryRotationReceiverPositions[cascade].z - 0.5F
            };

            Katz::Render::ObjectUniformData stationaryReceiverObject{};
            stationaryReceiverObject.model =
                stationaryReceiverTransform.GetMatrix().Data();

            sceneCameraData = fittedReceiverCameraData;
            sceneObjectData = stationaryReceiverObject;

            REQUIRE_OPERATION(
                renderProductionScene(),
                "Stationary receiver should render after directional-light rotation."
            );

            REQUIRE(
                checkPixel(
                    cascadeTestCenterX,
                    cascadeTestCenterY,
                    {0U, 0U, 0U, 255U},
                    20U,
                    std::string("Stationary caster and receiver, ") +
                        rotationCase.label + ", cascade " +
                        std::to_string(cascade)
                ),
                "Rotating the directional light should preserve the real caster shadow on the stationary receiver."
            );
        }

        std::cout
            << "[PASS] Directional light "
            << rotationCase.label
            << " preserves real stationary caster/receiver shadows in all three cascades.\n";
    }

    // Restore the baseline directional-light settings, fitted matrices,
    // and depth maps for the subsequent camera-stability regressions.
    sceneLightingData.lighting.lightDirection = {
        fittedCascadeLightDirection.x,
        fittedCascadeLightDirection.y,
        fittedCascadeLightDirection.z,
        0.0F
    };

    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        sceneShadowData.directionalLightViewProjection[cascade] =
            fittedDirectionalCameras[cascade]
                ->GetViewProjectionMatrix().Data();
    }

    REQUIRE_OPERATION(
        device.WriteBuffer(
            uniformBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneLightingData, 1U}),
            error
        ) &&
        device.WriteBuffer(
            sceneShadowBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneShadowData, 1U}),
            error
        ),
        "Baseline directional-light settings and cascade matrices should restore."
    );

    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        REQUIRE_OPERATION(
            renderStationaryDirectionalCaster(
                cascade,
                *fittedDirectionalCameras[cascade]
            ),
            "Baseline directional cascade caster map should restore."
        );
    }

    sceneCameraData = fittedReceiverCameraData;

    std::cout
        << "[PASS] Directional-light rotation regression completed for all cascades and restored the baseline shadow maps.\n";

    // Move a fixed-size caster laterally across each stationary receiver.
    // The light and fitted shadow camera remain fixed throughout each sweep.
    constexpr std::array<float, 7U> movingCasterOffsetMultipliers{
        -3.0F, -2.0F, -1.0F, 0.0F, 1.0F, 2.0F, 3.0F
    };

    constexpr unsigned int movingCasterDarkThreshold = 20U;
    constexpr unsigned int movingCasterLitThreshold = 235U;

    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        const auto& baseCascadeCamera =
            *fittedDirectionalCameras[cascade];
        const auto& baseCascadeDesc =
            fittedDirectionalCameraDescs[cascade];
        const Katz::Math::Vector3 receiverPosition =
            stationaryRotationReceiverPositions[cascade];

        const float worldUnitsPerTexel =
            baseCascadeDesc.orthographicWidth /
            static_cast<float>(mapExtent);
        const float casterHalfExtent = worldUnitsPerTexel * 3.0F;
        const float casterScale = casterHalfExtent / 0.18F;
        const float casterLightOffset =
            baseCascadeDesc.farPlane * 0.01F;

        Katz::Math::Transform3D movingCasterTransform{};
        movingCasterTransform.scale = {
            casterScale,
            casterScale,
            1.0F
        };

        Katz::Render::ObjectUniformData movingReceiverObject{};
        Katz::Math::Transform3D movingReceiverTransform{};
        movingReceiverTransform.position = {
            receiverPosition.x,
            receiverPosition.y,
            receiverPosition.z - 0.5F
        };
        movingReceiverObject.model =
            movingReceiverTransform.GetMatrix().Data();

        sceneCameraData = fittedReceiverCameraData;
        sceneObjectData = movingReceiverObject;

        std::array<unsigned int, movingCasterOffsetMultipliers.size()>
            measuredBrightness{};

        for (std::size_t sample = 0U;
             sample < movingCasterOffsetMultipliers.size();
             ++sample)
        {
            const float lateralOffset =
                movingCasterOffsetMultipliers[sample] *
                casterHalfExtent;

            movingCasterTransform.position =
                receiverPosition +
                fittedCascadeLightDirection * casterLightOffset +
                baseCascadeCamera.GetRight() * lateralOffset;

            stationaryRotationCasterObjects[cascade].model =
                movingCasterTransform.GetMatrix().Data();

            REQUIRE_OPERATION(
                renderStationaryDirectionalCaster(
                    cascade,
                    baseCascadeCamera
                ),
                "Moving caster should render into the stationary cascade."
            );

            REQUIRE_OPERATION(
                renderProductionScene(),
                "Stationary receiver should render after caster translation."
            );

            measuredBrightness[sample] =
                std::to_integer<unsigned int>(
                    pixels[pixelOffset(
                        cascadeTestCenterX,
                        cascadeTestCenterY
                    )]
                );
        }

        REQUIRE(
            measuredBrightness[3U] <= movingCasterDarkThreshold,
            "Caster centered over the receiver should produce a dark center pixel."
        );

        REQUIRE(
            measuredBrightness[0U] >= movingCasterLitThreshold &&
            measuredBrightness[1U] >= movingCasterLitThreshold &&
            measuredBrightness[5U] >= movingCasterLitThreshold &&
            measuredBrightness[6U] >= movingCasterLitThreshold,
            "Caster moved at least two half-extents away should leave the receiver lit."
        );

        REQUIRE(
            measuredBrightness[2U] > movingCasterDarkThreshold &&
            measuredBrightness[2U] < movingCasterLitThreshold &&
            measuredBrightness[4U] > movingCasterDarkThreshold &&
            measuredBrightness[4U] < movingCasterLitThreshold,
            "Both intermediate caster positions should produce partial PCF shadowing."
        );

        std::cout
            << "[PASS] Moving caster crosses stationary cascade "
            << cascade
            << " receiver. Center-pixel profile:";

        for (const unsigned int brightness : measuredBrightness)
        {
            std::cout << " " << brightness;
        }

        std::cout << ".\n";

        // Restore the original stationary caster and depth map so later
        // camera-stability tests begin with the baseline shadow contents.
        movingCasterTransform.position =
            receiverPosition +
            fittedCascadeLightDirection * casterLightOffset;
        stationaryRotationCasterObjects[cascade].model =
            movingCasterTransform.GetMatrix().Data();

        REQUIRE_OPERATION(
            renderStationaryDirectionalCaster(
                cascade,
                baseCascadeCamera
            ),
            "Baseline stationary caster shadow map should be restored."
        );
    }

    sceneCameraData = fittedReceiverCameraData;

    // Move the caster toward and away from the fixed directional light.
    // Positive offsets follow the light direction (+Z), placing the caster
    // between the light and receiver. Negative offsets put it behind receiver.
    constexpr std::array<float, 7U> casterDepthOffsetFractions{
        -0.020F, -0.010F, -0.005F,
         0.0025F, 0.005F, 0.010F, 0.020F
    };

    constexpr unsigned int casterDepthLitThreshold = 235U;
    constexpr unsigned int casterDepthShadowThreshold = 20U;

    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        const auto& baseCascadeCamera =
            *fittedDirectionalCameras[cascade];
        const auto& baseCascadeDesc =
            fittedDirectionalCameraDescs[cascade];
        const Katz::Math::Vector3 receiverPosition =
            stationaryRotationReceiverPositions[cascade];

        const float casterHalfExtent =
            (baseCascadeDesc.orthographicWidth /
                static_cast<float>(mapExtent)) * 3.0F;
        const float casterScale = casterHalfExtent / 0.18F;

        Katz::Math::Transform3D depthMovingCasterTransform{};
        depthMovingCasterTransform.scale = {
            casterScale,
            casterScale,
            1.0F
        };

        Katz::Math::Transform3D depthSweepReceiverTransform{};
        depthSweepReceiverTransform.position = {
            receiverPosition.x,
            receiverPosition.y,
            receiverPosition.z - 0.5F
        };

        Katz::Render::ObjectUniformData depthSweepReceiverObject{};
        depthSweepReceiverObject.model =
            depthSweepReceiverTransform.GetMatrix().Data();

        sceneCameraData = fittedReceiverCameraData;
        sceneObjectData = depthSweepReceiverObject;

        std::array<unsigned int, casterDepthOffsetFractions.size()>
            measuredDepthBrightness{};

        for (std::size_t sample = 0U;
             sample < casterDepthOffsetFractions.size();
             ++sample)
        {
            const float lightAxisOffset =
                casterDepthOffsetFractions[sample] *
                baseCascadeDesc.farPlane;

            depthMovingCasterTransform.position =
                receiverPosition +
                fittedCascadeLightDirection * lightAxisOffset;

            stationaryRotationCasterObjects[cascade].model =
                depthMovingCasterTransform.GetMatrix().Data();

            REQUIRE_OPERATION(
                renderStationaryDirectionalCaster(
                    cascade,
                    baseCascadeCamera
                ),
                "Caster should render at its requested light-axis depth."
            );

            REQUIRE_OPERATION(
                renderProductionScene(),
                "Fixed receiver should render after caster depth movement."
            );

            measuredDepthBrightness[sample] =
                std::to_integer<unsigned int>(
                    pixels[pixelOffset(
                        cascadeTestCenterX,
                        cascadeTestCenterY
                    )]
                );
        }

        // All three negative offsets place the caster behind the receiver.
        REQUIRE(
            measuredDepthBrightness[0U] >= casterDepthLitThreshold &&
            measuredDepthBrightness[1U] >= casterDepthLitThreshold &&
            measuredDepthBrightness[2U] >= casterDepthLitThreshold,
            "A caster behind the receiver should not cast a directional shadow onto it."
        );

        // Every positive offset places the caster between the light and
        // receiver, with enough separation to exceed the production bias.
        REQUIRE(
            measuredDepthBrightness[3U] <= casterDepthShadowThreshold &&
            measuredDepthBrightness[4U] <= casterDepthShadowThreshold &&
            measuredDepthBrightness[5U] <= casterDepthShadowThreshold &&
            measuredDepthBrightness[6U] <= casterDepthShadowThreshold,
            "A caster between the directional light and receiver should shadow it at every tested distance."
        );

        std::cout
            << "[PASS] Cascade " << cascade
            << " caster depth sweep (negative=behind, positive=toward light):";

        for (const unsigned int brightness : measuredDepthBrightness)
        {
            std::cout << " " << brightness;
        }

        std::cout << ".\n";

        // Restore the original caster depth and shadow map.
        depthMovingCasterTransform.position =
            receiverPosition +
            fittedCascadeLightDirection *
                (baseCascadeDesc.farPlane * 0.01F);

        stationaryRotationCasterObjects[cascade].model =
            depthMovingCasterTransform.GetMatrix().Data();

        REQUIRE_OPERATION(
            renderStationaryDirectionalCaster(
                cascade,
                baseCascadeCamera
            ),
            "Baseline caster depth should be restored after the depth sweep."
        );
    }

    sceneCameraData = fittedReceiverCameraData;

    std::cout
        << "[PASS] Caster movement toward and away from the directional light preserves correct shadow depth ordering in all three cascades.\n";

    // Move the receiver through a stationary caster's shadow. Translate the
    // view camera by the same amount so the receiver remains at the center
    // output pixel. The caster, light, shadow camera, and depth map do not move.
    constexpr std::array<float, 7U> movingReceiverOffsetMultipliers{
        -3.0F, -2.0F, -1.0F, 0.0F, 1.0F, 2.0F, 3.0F
    };

    constexpr unsigned int movingReceiverDarkThreshold = 20U;
    constexpr unsigned int movingReceiverLitThreshold = 235U;

    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        const auto& baseCascadeCamera =
            *fittedDirectionalCameras[cascade];
        const auto& baseCascadeDesc =
            fittedDirectionalCameraDescs[cascade];
        const Katz::Math::Vector3 receiverPosition =
            stationaryRotationReceiverPositions[cascade];

        const float casterHalfExtent =
            (baseCascadeDesc.orthographicWidth /
                static_cast<float>(mapExtent)) * 3.0F;

        Katz::Math::Transform3D movingReceiverTransform{};
        Katz::Render::ObjectUniformData movingReceiverObject{};

        std::array<unsigned int, movingReceiverOffsetMultipliers.size()>
            measuredReceiverBrightness{};

        for (std::size_t sample = 0U;
             sample < movingReceiverOffsetMultipliers.size();
             ++sample)
        {
            const float lateralOffset =
                movingReceiverOffsetMultipliers[sample] *
                casterHalfExtent;

            const Katz::Math::Vector3 receiverOffset =
                baseCascadeCamera.GetRight() * lateralOffset;

            Katz::Math::CameraDesc movedViewCameraDesc =
                fittedViewCameraDesc;
            movedViewCameraDesc.transform.position =
                movedViewCameraDesc.transform.position + receiverOffset;

            const auto movedViewCamera = Katz::Math::Camera::Create(
                movedViewCameraDesc,
                error
            );

            REQUIRE(
                movedViewCamera.has_value(),
                "Translated receiver view camera should be valid."
            );

            Katz::Render::CameraUniformData movedCameraData{};

            REQUIRE_OPERATION(
                Katz::Render::BuildCameraUniformData(
                    *movedViewCamera,
                    movedCameraData,
                    error
                ),
                "Translated receiver camera uniforms should build."
            );

            movingReceiverTransform.position = {
                receiverPosition.x + receiverOffset.x,
                receiverPosition.y + receiverOffset.y,
                receiverPosition.z + receiverOffset.z - 0.5F
            };

            movingReceiverObject.model =
                movingReceiverTransform.GetMatrix().Data();

            sceneCameraData = movedCameraData;
            sceneObjectData = movingReceiverObject;

            // Deliberately do not render or clear the shadow map here:
            // the stationary caster's depth map must remain unchanged.
            REQUIRE_OPERATION(
                renderProductionScene(),
                "Moving receiver should render against the stationary caster map."
            );

            measuredReceiverBrightness[sample] =
                std::to_integer<unsigned int>(
                    pixels[pixelOffset(
                        cascadeTestCenterX,
                        cascadeTestCenterY
                    )]
                );
        }

        REQUIRE(
            measuredReceiverBrightness[3U] <= movingReceiverDarkThreshold,
            "Receiver directly beneath the stationary caster should be shadowed."
        );

        REQUIRE(
            measuredReceiverBrightness[0U] >= movingReceiverLitThreshold &&
            measuredReceiverBrightness[1U] >= movingReceiverLitThreshold &&
            measuredReceiverBrightness[5U] >= movingReceiverLitThreshold &&
            measuredReceiverBrightness[6U] >= movingReceiverLitThreshold,
            "Receiver moved outside the stationary caster shadow should be lit."
        );

        REQUIRE(
            measuredReceiverBrightness[2U] > movingReceiverDarkThreshold &&
            measuredReceiverBrightness[2U] < movingReceiverLitThreshold &&
            measuredReceiverBrightness[4U] > movingReceiverDarkThreshold &&
            measuredReceiverBrightness[4U] < movingReceiverLitThreshold,
            "Intermediate receiver positions should show partial PCF shadowing."
        );

        std::cout
            << "[PASS] Moving receiver crosses stationary cascade "
            << cascade
            << " shadow. Center-pixel profile:";

        for (const unsigned int brightness : measuredReceiverBrightness)
        {
            std::cout << " " << brightness;
        }

        std::cout << ".\n";
    }

    sceneCameraData = fittedReceiverCameraData;

    std::cout
        << "[PASS] Moving receivers cross stationary caster shadows in all three cascades without modifying shadow maps.\n";

    std::cout
        << "[PASS] Moving directional casters cross all three stationary receivers and restore their baseline maps.\n";

    // Verify real shadow stability while the view camera moves by less than
    // one shadow-map texel. The world-space caster and receiver stay fixed.
    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        const auto& range = fittedCascadeRanges[cascade];
        const auto& baseCascadeCamera = *fittedDirectionalCameras[cascade];
        const auto& baseCascadeDesc = fittedDirectionalCameraDescs[cascade];

        const float receiverViewDepth =
            (range.nearDistance + range.farDistance) * 0.5F;
        const Katz::Math::Vector3 receiverPosition =
            fittedViewCamera->GetPosition() +
            fittedViewCamera->GetForward() * receiverViewDepth;

        // Enlarge the fixed receiver so the center output pixel remains
        // over its surface as the view camera moves.
        Katz::Math::Transform3D stableReceiverTransform{};
        stableReceiverTransform.position = {
            receiverPosition.x,
            receiverPosition.y,
            receiverPosition.z - 0.5F
        };
        stableReceiverTransform.scale = {4.0F, 4.0F, 1.0F};

        Katz::Render::ObjectUniformData stableReceiverObjectData{};
        stableReceiverObjectData.model =
            stableReceiverTransform.GetMatrix().Data();
        sceneObjectData = stableReceiverObjectData;
        sceneCameraData = fittedReceiverCameraData;

        REQUIRE_OPERATION(
            renderProductionScene(),
            "Stationary cascade receiver should render before camera movement."
        );
        REQUIRE(
            checkPixel(
                cascadeTestCenterX,
                cascadeTestCenterY,
                {0U, 0U, 0U, 255U},
                12U,
                std::string("Stationary receiver baseline, cascade ") +
                    std::to_string(cascade)
            ),
            "The fixed receiver should be shadowed before camera movement."
        );

        const float worldUnitsPerTexel =
            baseCascadeDesc.orthographicWidth /
            static_cast<float>(mapExtent);
        const Katz::Math::Vector3 sliceCenter =
            fittedViewCamera->GetPosition() +
            fittedViewCamera->GetForward() * receiverViewDepth;

        const std::array<Katz::Math::Vector3, 2U> lightAxes{
            baseCascadeCamera.GetRight(),
            baseCascadeCamera.GetUp()
        };
        constexpr std::array<const char*, 2U> lightAxisNames{
            "light-right", "light-up"
        };

        for (std::size_t axisIndex = 0U;
             axisIndex < lightAxes.size();
             ++axisIndex)
        {
            const Katz::Math::Vector3& lightAxis = lightAxes[axisIndex];
            const float centerCoordinate =
                Katz::Math::Dot(sliceCenter, lightAxis);
            const float snappedCoordinate =
                std::round(centerCoordinate / worldUnitsPerTexel) *
                worldUnitsPerTexel;
            const float snapResidual =
                centerCoordinate - snappedCoordinate;

            // Move toward the snapped coordinate to stay inside its snap cell.
            const float movementDirection =
                snapResidual > 0.0F ? -1.0F : 1.0F;
            const float movementDistance = worldUnitsPerTexel * 0.20F;

            Katz::Math::CameraDesc movedViewCameraDesc =
                fittedViewCameraDesc;
            movedViewCameraDesc.transform.position =
                movedViewCameraDesc.transform.position +
                lightAxis * (movementDirection * movementDistance);

            const auto movedViewCamera = Katz::Math::Camera::Create(
                movedViewCameraDesc,
                error
            );
            REQUIRE(
                movedViewCamera.has_value(),
                "Sub-texel translated perspective camera should be valid."
            );

            Katz::Math::CameraDesc movedCascadeDesc{};
            REQUIRE_OPERATION(
                Katz::Render::BuildDirectionalShadowCascadeCameraDesc(
                    *movedViewCamera,
                    fittedCascadeLightDirection,
                    range.nearDistance,
                    range.farDistance,
                    mapExtent,
                    movedCascadeDesc,
                    error
                ),
                "Sub-texel moved view should produce a valid fitted cascade."
            );

            const Katz::Math::Vector3 fittedCameraDelta =
                movedCascadeDesc.transform.position -
                baseCascadeDesc.transform.position;
            REQUIRE(
                Katz::Math::LengthSquared(fittedCameraDelta) <= 1.0e-8F &&
                std::abs(
                    movedCascadeDesc.orthographicWidth -
                    baseCascadeDesc.orthographicWidth
                ) <= 1.0e-5F &&
                std::abs(
                    movedCascadeDesc.orthographicHeight -
                    baseCascadeDesc.orthographicHeight
                ) <= 1.0e-5F,
                "Sub-texel camera movement should preserve the fitted shadow camera."
            );

            Katz::Render::CameraUniformData movedReceiverCameraData{};
            REQUIRE_OPERATION(
                Katz::Render::BuildCameraUniformData(
                    *movedViewCamera,
                    movedReceiverCameraData,
                    error
                ),
                "Sub-texel moved receiver camera uniforms should build."
            );

            // The world-space caster, receiver, shadow matrix and depth map
            // are unchanged. Only the view camera moves before scene sampling.
            sceneCameraData = movedReceiverCameraData;
            sceneObjectData = stableReceiverObjectData;

            REQUIRE_OPERATION(
                renderProductionScene(),
                "Stationary receiver should render after sub-texel camera movement."
            );
            REQUIRE(
                checkPixel(
                    cascadeTestCenterX,
                    cascadeTestCenterY,
                    {0U, 0U, 0U, 255U},
                    12U,
                    std::string("Stationary receiver after ") +
                        lightAxisNames[axisIndex] + " movement, cascade " +
                        std::to_string(cascade)
                ),
                "Sub-texel view movement should not make a stationary shadow disappear."
            );

            std::cout
                << "[PASS] Stationary cascade " << cascade
                << " shadow remains stable after " << lightAxisNames[axisIndex]
                << " camera movement of " << movementDistance
                << " world units (0.20 texel).\n";

            // Move a further full texel from the stable sub-texel position.
            // This should advance the fitted shadow projection by exactly
            // one texel while the world-space caster and receiver stay fixed.
            Katz::Math::CameraDesc oneTexelViewDesc = movedViewCameraDesc;
            oneTexelViewDesc.transform.position =
                oneTexelViewDesc.transform.position +
                lightAxis * worldUnitsPerTexel;

            const auto oneTexelViewCamera = Katz::Math::Camera::Create(
                oneTexelViewDesc,
                error
            );
            REQUIRE(
                oneTexelViewCamera.has_value(),
                "One-texel translated view camera should be valid."
            );

            Katz::Math::CameraDesc oneTexelCascadeDesc{};
            REQUIRE_OPERATION(
                Katz::Render::BuildDirectionalShadowCascadeCameraDesc(
                    *oneTexelViewCamera,
                    fittedCascadeLightDirection,
                    range.nearDistance,
                    range.farDistance,
                    mapExtent,
                    oneTexelCascadeDesc,
                    error
                ),
                "One-texel moved view should produce a valid fitted cascade."
            );

            const Katz::Math::Vector3 oneTexelCameraDelta =
                oneTexelCascadeDesc.transform.position -
                baseCascadeDesc.transform.position;
            const Katz::Math::Vector3& perpendicularAxis =
                lightAxes[1U - axisIndex];

            const float measuredTexelShift =
                Katz::Math::Dot(oneTexelCameraDelta, lightAxis);
            const float perpendicularShift =
                Katz::Math::Dot(oneTexelCameraDelta, perpendicularAxis);
            const float lightDepthShift =
                Katz::Math::Dot(
                    oneTexelCameraDelta,
                    fittedCascadeLightDirection
                );

            constexpr float texelShiftTolerance = 2.0e-4F;
            REQUIRE(
                std::abs(measuredTexelShift - worldUnitsPerTexel) <=
                    texelShiftTolerance &&
                std::abs(perpendicularShift) <= texelShiftTolerance &&
                std::abs(lightDepthShift) <= texelShiftTolerance &&
                std::abs(
                    oneTexelCascadeDesc.orthographicWidth -
                    baseCascadeDesc.orthographicWidth
                ) <= texelShiftTolerance &&
                std::abs(
                    oneTexelCascadeDesc.orthographicHeight -
                    baseCascadeDesc.orthographicHeight
                ) <= texelShiftTolerance,
                "One-texel view movement should shift the fitted projection by exactly one light-space texel."
            );

            const auto oneTexelCascadeCamera = Katz::Math::Camera::Create(
                oneTexelCascadeDesc,
                error
            );
            REQUIRE(
                oneTexelCascadeCamera.has_value(),
                "One-texel fitted cascade camera should be valid."
            );

            // Recreate the same world-space caster used by the base fitted
            // cascade. Its transform does not depend on camera position.
            const float casterHalfExtent = worldUnitsPerTexel * 3.0F;
            const float casterScale = casterHalfExtent / 0.18F;
            const float casterLightOffset =
                baseCascadeDesc.farPlane * 0.01F;

            Katz::Math::Transform3D stableCasterTransform{};
            stableCasterTransform.position =
                receiverPosition +
                fittedCascadeLightDirection * casterLightOffset;
            stableCasterTransform.scale = {
                casterScale,
                casterScale,
                1.0F
            };

            Katz::Render::ObjectUniformData stableCasterObjectData{};
            stableCasterObjectData.model =
                stableCasterTransform.GetMatrix().Data();

            // Render the same caster into the selected cascade using the
            // supplied fitted camera. This is used for both the shifted map
            // and restoration of the original map.
            const auto renderCascadeCasterWithCamera = [&](
                const Katz::Math::Camera& shadowCamera
            ) -> bool
            {
                Katz::Render::CameraUniformData casterCameraData{};

                if (!Katz::Render::BuildCameraUniformData(
                        shadowCamera,
                        casterCameraData,
                        error
                    ))
                {
                    return false;
                }

                if (!device.WriteBuffer(
                        sceneCameraBuffer.handle,
                        0U,
                        std::as_bytes(std::span{&casterCameraData, 1U}),
                        error
                    ) ||
                    !device.WriteBuffer(
                        sceneObjectBuffer.handle,
                        0U,
                        std::as_bytes(std::span{&stableCasterObjectData, 1U}),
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
                    device.BindRenderTarget(depthTargets[6U + cascade], error) &&
                    device.SetViewport(mapViewport, error) &&
                    device.SetScissor(mapScissor, error) &&
                    device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
                    device.ClearDepth(1.0F, error) &&
                    device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
                    device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
                    device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
                    device.BindVertexBuffer(shadowCasterBuffer.handle, 0U, error) &&
                    device.Draw(6U, 1U, 0U, 0U, error);

                if (!drawOk)
                {
                    std::string abortError;
                    device.AbortFrame(abortError);
                    if (!abortError.empty())
                    {
                        error += " " + abortError;
                    }
                    return false;
                }

                return device.EndFrame(error);
            };

            // Update the production shader's matrix before sampling the
            // newly rendered shadow map.
            sceneShadowData.directionalLightViewProjection[cascade] =
                oneTexelCascadeCamera->GetViewProjectionMatrix().Data();

            REQUIRE_OPERATION(
                device.WriteBuffer(
                    sceneShadowBuffer.handle,
                    0U,
                    std::as_bytes(std::span{&sceneShadowData, 1U}),
                    error
                ),
                "One-texel shifted cascade matrix should upload."
            );

            REQUIRE_OPERATION(
                renderCascadeCasterWithCamera(*oneTexelCascadeCamera),
                "Stationary caster should render into the one-texel shifted cascade."
            );

            Katz::Render::CameraUniformData oneTexelReceiverCameraData{};

            REQUIRE_OPERATION(
                Katz::Render::BuildCameraUniformData(
                    *oneTexelViewCamera,
                    oneTexelReceiverCameraData,
                    error
                ),
                "One-texel moved receiver camera uniforms should build."
            );

            sceneCameraData = oneTexelReceiverCameraData;
            sceneObjectData = stableReceiverObjectData;

            REQUIRE_OPERATION(
                renderProductionScene(),
                "Stationary receiver should render after one-texel camera movement."
            );

            REQUIRE(
                checkPixel(
                    cascadeTestCenterX,
                    cascadeTestCenterY,
                    {0U, 0U, 0U, 255U},
                    12U,
                    std::string("Stationary receiver after one-texel ") +
                        lightAxisNames[axisIndex] + " movement, cascade " +
                        std::to_string(cascade)
                ),
                "Rerendering the cascade after one-texel camera movement should preserve the stationary shadow."
            );

            std::cout
                << "[PASS] Stationary cascade " << cascade
                << " shadow remains stable after one-texel "
                << lightAxisNames[axisIndex]
                << " movement (measured shift "
                << measuredTexelShift << " world units).\n";

            // Restore the original fitted matrix and depth map so the next
            // axis and the subsequent frustum-edge tests use the base setup.
            sceneShadowData.directionalLightViewProjection[cascade] =
                baseCascadeCamera.GetViewProjectionMatrix().Data();

            REQUIRE_OPERATION(
                device.WriteBuffer(
                    sceneShadowBuffer.handle,
                    0U,
                    std::as_bytes(std::span{&sceneShadowData, 1U}),
                    error
                ),
                "Original fitted cascade matrix should be restored."
            );

            REQUIRE_OPERATION(
                renderCascadeCasterWithCamera(baseCascadeCamera),
                "Original fitted cascade caster map should be restored."
            );

            sceneCameraData = fittedReceiverCameraData;
            sceneObjectData = stableReceiverObjectData;
        }
    }

    // Verify that the real fitted shadow-map frusta reject receivers
    // beyond their horizontal and vertical projection boundaries.
    // Move the scene camera and receiver together so the tested receiver
    // remains at the center pixel and retains the same view depth.
    const auto renderCascadeOutsideReceiver = [&](
        std::size_t cascade,
        const Katz::Math::Vector3& offset
    ) -> bool
    {
        if (cascade >= Katz::Render::DirectionalShadowCascadeCount)
        {
            error = "Invalid cascade index for frustum-edge test.";
            return false;
        }

        Katz::Math::CameraDesc edgeCameraDesc = fittedViewCameraDesc;
        edgeCameraDesc.transform.position =
            fittedViewCameraDesc.transform.position + offset;

        const auto edgeCamera = Katz::Math::Camera::Create(
            edgeCameraDesc,
            error
        );

        if (!edgeCamera.has_value())
        {
            return false;
        }

        Katz::Render::CameraUniformData edgeCameraData{};

        if (!Katz::Render::BuildCameraUniformData(
                *edgeCamera,
                edgeCameraData,
                error
            ))
        {
            return false;
        }

        const auto& range = fittedCascadeRanges[cascade];
        const float receiverViewDepth =
            (range.nearDistance + range.farDistance) * 0.5F;

        const Katz::Math::Vector3 receiverPosition =
            fittedViewCamera->GetPosition() +
            fittedViewCamera->GetForward() * receiverViewDepth +
            offset;

        Katz::Math::Transform3D receiverTransform{};
        receiverTransform.position = {
            receiverPosition.x,
            receiverPosition.y,
            receiverPosition.z - 0.5F
        };

        Katz::Render::ObjectUniformData receiverObjectData{};
        receiverObjectData.model = receiverTransform.GetMatrix().Data();

        sceneCameraData = edgeCameraData;
        sceneObjectData = receiverObjectData;

        return renderProductionScene();
    };

    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        const auto& cascadeCamera =
            *fittedDirectionalCameras[cascade];
        const auto& cascadeCameraDesc =
            fittedDirectionalCameraDescs[cascade];

        // The caster remains in the middle of the map from the preceding
        // fitted-cascade test. Move the receiver more than half the map width
        // or height while preserving its perspective view depth.
        const float outsideHorizontalDistance =
            cascadeCameraDesc.orthographicWidth * 0.60F;
        const float outsideVerticalDistance =
            cascadeCameraDesc.orthographicHeight * 0.60F;

        const std::array<Katz::Math::Vector3, 2U> edgeOffsets{
            cascadeCamera.GetRight() * outsideHorizontalDistance,
            cascadeCamera.GetUp() * outsideVerticalDistance
        };

        constexpr std::array<const char*, 2U> edgeLabels{
            "horizontal", "vertical"
        };

        for (std::size_t edge = 0U; edge < edgeOffsets.size(); ++edge)
        {
            REQUIRE_OPERATION(
                renderCascadeOutsideReceiver(cascade, edgeOffsets[edge]),
                "Cascade receiver outside the fitted frustum should render."
            );

            REQUIRE(
                checkPixel(
                    cascadeTestCenterX,
                    cascadeTestCenterY,
                    {255U, 255U, 255U, 255U},
                    12U,
                    std::string("Outside fitted cascade ") +
                        std::to_string(cascade) + " " + edgeLabels[edge]
                ),
                "A receiver outside a fitted cascade's XY bounds must remain lit."
            );
        }

        std::cout
            << "[PASS] Fitted cascade " << cascade
            << " rejects receivers beyond horizontal and vertical map edges.\n";
    }

    // Receivers beyond the last directional split must remain lit even
    // when every cascade contains a depth value that would shadow them.
    for (std::size_t cascade = 0U;
         cascade < Katz::Render::DirectionalShadowCascadeCount;
         ++cascade)
    {
        REQUIRE_OPERATION(
            clearDirectionalCascade(cascade, 0.0F),
            "Far-distance test should initialize every cascade as shadowed."
        );
    }

    constexpr float beyondFinalCascadeViewDepth = 95.0F;
    const Katz::Math::Vector3 beyondRangeReceiverPosition =
        fittedViewCamera->GetPosition() +
        fittedViewCamera->GetForward() * beyondFinalCascadeViewDepth;

    const Katz::Math::Vector4 beyondRangeReceiverClip =
        fittedViewCamera->GetViewProjectionMatrix().Transform({
            beyondRangeReceiverPosition.x,
            beyondRangeReceiverPosition.y,
            beyondRangeReceiverPosition.z,
            1.0F
        });

    const float measuredBeyondRangeViewDepth =
        Katz::Math::Dot(
            beyondRangeReceiverPosition - fittedViewCamera->GetPosition(),
            fittedViewCamera->GetForward()
        );

    std::cout
        << "[INFO] Beyond-range receiver view depth: "
        << measuredBeyondRangeViewDepth
        << ", clip W: " << beyondRangeReceiverClip.w
        << ", cascade far distance: "
        << sceneShadowData.directionalCascadeSplits[2]
        << static_cast<char>(10);

    REQUIRE(
        std::isfinite(beyondRangeReceiverClip.w) &&
            beyondRangeReceiverClip.w > fittedCascadeSplits[2],
        "Beyond-range receiver clip W should exceed the final cascade distance."
    );

    // At 95 units, the original 1.6-unit triangle becomes subpixel-sized.
    // Enlarge it while compensating for its local centroid at Y = -4/15,
    // keeping the sampled center pixel covered and the receiver depth at 95.
    constexpr float beyondRangeReceiverScale = 50.0F;

    Katz::Math::Transform3D beyondRangeReceiverTransform{};
    beyondRangeReceiverTransform.position = {
        beyondRangeReceiverPosition.x,
        beyondRangeReceiverPosition.y +
            (4.0F / 15.0F) * beyondRangeReceiverScale,
        beyondRangeReceiverPosition.z - 0.5F
    };
    beyondRangeReceiverTransform.scale = {
        beyondRangeReceiverScale,
        beyondRangeReceiverScale,
        1.0F
    };

    Katz::Render::ObjectUniformData beyondRangeReceiverObjectData{};
    beyondRangeReceiverObjectData.model =
        beyondRangeReceiverTransform.GetMatrix().Data();

    sceneCameraData = fittedReceiverCameraData;
    sceneObjectData = beyondRangeReceiverObjectData;

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Receiver beyond the final cascade distance should render."
    );

    REQUIRE(
        checkPixel(
            cascadeTestCenterX,
            cascadeTestCenterY,
            {255U, 255U, 255U, 255U},
            12U,
            "Receiver beyond final directional cascade distance"
        ),
        "A receiver beyond 90 units should remain lit even when all cascade maps are shadowed."
    );

    std::cout
        << "[PASS] Receiver beyond the final 90-unit cascade distance remains lit.\n";

    // Restore the identity-matrix fixtures used by the remaining tests.
    sceneCameraData = savedFittedCascadeSceneCameraData;
    sceneObjectData = savedFittedCascadeSceneObjectData;
    sceneShadowData = savedFittedCascadeShadowData;
    sceneLightingData = savedFittedCascadeLightingData;

    REQUIRE_OPERATION(
        device.WriteBuffer(
            uniformBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneLightingData, 1U}),
            error
        ) &&
        device.WriteBuffer(
            sceneShadowBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneShadowData, 1U}),
            error
        ),
        "Original cascade regression uniforms should be restored."
    );

    // Render actual caster geometry into directional cascade zero using
    // the same depth-only pipeline as the runtime.
    const auto renderShadowCaster = [&]() -> bool
    {
        if (!device.BeginFrame(error))
        {
            return false;
        }

        const bool drawOk =
            device.BindRenderTarget(depthTargets[6U], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(shadowCasterBuffer.handle, 0U, error) &&
            device.Draw(6U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    // Render the same sloped plane used by the receiver into cascade zero.
    const auto renderSlopedShadowCaster = [&]() -> bool
    {
        if (!device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneCameraData, 1U}),
                error
            ) ||
            !device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneObjectData, 1U}),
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
            device.BindRenderTarget(depthTargets[6U], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(
                slopedShadowCasterBuffer.handle,
                0U,
                error
            ) &&
            device.Draw(3U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    // Point-shadow fixtures use production-style perspective light matrices
    // and real receiver projections while exercising all six faces.
    const auto clearPointShadowFaceAtDepth =
        [&](std::size_t face, float depth) -> bool
    {
        if (face >= 6U || !device.BeginFrame(error))
        {
            return false;
        }

        const bool clearOk =
            device.BindRenderTarget(depthTargets[face], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(depth, error);

        if (!clearOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    const auto clearPointShadowFace = [&](std::size_t face) -> bool
    {
        return clearPointShadowFaceAtDepth(face, 1.0F);
    };

    const auto clearAllPointShadowFaces = [&]() -> bool
    {
        for (std::size_t face = 0U; face < 6U; ++face)
        {
            if (!clearPointShadowFace(face))
            {
                return false;
            }
        }

        return true;
    };

    // Each light position makes the receiver select the corresponding
    // dominant-axis face in the production point-shadow shader.
    constexpr std::array<std::array<float, 3U>, 6U> pointLightPositions{{
        {-1.0F,  0.0F, 1.25F}, // +X
        { 1.0F,  0.0F, 1.25F}, // -X
        { 0.0F, -1.0F, 1.25F}, // +Y
        { 0.0F,  1.0F, 1.25F}, // -Y
        { 0.0F,  0.0F, -0.5F}, // +Z
        { 0.0F,  0.0F,  1.5F}  // -Z
    }};

    // Keep the face ordering and camera construction identical to main.cpp.
    constexpr std::array<Katz::Math::Vector3, 6U> pointShadowDirections{{
        { 1.0F,  0.0F,  0.0F},
        {-1.0F,  0.0F,  0.0F},
        { 0.0F,  1.0F,  0.0F},
        { 0.0F, -1.0F,  0.0F},
        { 0.0F,  0.0F,  1.0F},
        { 0.0F,  0.0F, -1.0F}
    }};

    std::array<std::optional<Katz::Math::Camera>, 6U> pointShadowCameras{};
    Katz::Math::Vector3 activePointLightPosition{};
    std::size_t activePointShadowFace = 0U;

    const auto renderPointShadowCasterFace = [&](std::size_t face) -> bool
    {
        if (face >= 6U || !pointShadowCameras[face].has_value())
        {
            return false;
        }

        const Katz::Math::Camera& faceCamera = *pointShadowCameras[face];

        // Put the selected-face caster halfway along the receiver ray so
        // its projected UV matches the receiver exactly. For a non-selected
        // face, put a real caster down that face's camera center instead.
        constexpr Katz::Math::Vector3 receiverPosition{
            0.0F, 0.0F, 0.5F
        };

        Katz::Math::Vector3 casterPosition{};
        if (face == activePointShadowFace)
        {
            casterPosition =
                activePointLightPosition +
                (receiverPosition - activePointLightPosition) * 0.5F;
        }
        else
        {
            casterPosition =
                activePointLightPosition +
                pointShadowDirections[face] * 0.5F;
        }

        Katz::Math::Transform3D casterTransform{};
        casterTransform.position = casterPosition;
        casterTransform.rotation = faceCamera.GetDesc().transform.rotation;

        Katz::Render::ObjectUniformData casterObjectData{};
        casterObjectData.model = casterTransform.GetMatrix().Data();

        Katz::Render::CameraUniformData casterCameraData{};
        if (!Katz::Render::BuildCameraUniformData(
                faceCamera,
                casterCameraData,
                error
            ))
        {
            return false;
        }

        if (!device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&casterCameraData, 1U}),
                error
            ) ||
            !device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{&casterObjectData, 1U}),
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
            device.BindRenderTarget(depthTargets[face], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(shadowCasterBuffer.handle, 0U, error) &&
            device.Draw(6U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    // Render the matching sloped triangle into a point-light face using
    // its actual perspective camera and the production depth-only pipeline.
    const auto renderSlopedPointShadowCasterFace =
        [&](std::size_t face) -> bool
    {
        if (face >= 6U || !pointShadowCameras[face].has_value())
        {
            return false;
        }

        Katz::Render::CameraUniformData casterCameraData{};
        if (!Katz::Render::BuildCameraUniformData(
                *pointShadowCameras[face],
                casterCameraData,
                error
            ))
        {
            return false;
        }

        if (!device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&casterCameraData, 1U}),
                error
            ) ||
            !device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneObjectData, 1U}),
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
            device.BindRenderTarget(depthTargets[face], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(
                slopedShadowCasterBuffer.handle,
                0U,
                error
            ) &&
            device.Draw(3U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    const auto configurePointLightForFace = [&](std::size_t face) -> bool
    {
        if (face >= pointLightPositions.size())
        {
            return false;
        }

        const auto& position = pointLightPositions[face];
        const Katz::Math::Vector3 lightPosition{
            position[0], position[1], position[2]
        };

        for (std::size_t cameraFace = 0U; cameraFace < 6U; ++cameraFace)
        {
            const Katz::Math::Vector3 direction =
                pointShadowDirections[cameraFace];

            Katz::Math::CameraDesc cameraDesc{};
            cameraDesc.transform.position = lightPosition;
            cameraDesc.transform.rotation =
                Katz::Math::Quaternion::FromEulerRadians({
                    std::asin(direction.y),
                    std::atan2(-direction.x, -direction.z),
                    0.0F
                });
            cameraDesc.projectionType =
                Katz::Math::CameraProjectionType::Perspective;
            cameraDesc.verticalFovRadians = 1.57079632679F;
            cameraDesc.aspectRatio = 1.0F;
            cameraDesc.nearPlane = 0.1F;
            cameraDesc.farPlane = 10.0F;

            auto camera = Katz::Math::Camera::Create(cameraDesc, error);
            if (!camera.has_value() ||
                Katz::Math::Dot(camera->GetForward(), direction) < 0.999F)
            {
                return false;
            }

            // Match runtime behavior: store the raw camera matrix.
            // The production shader converts projected Y to Vulkan UVs.
            sceneShadowData.pointLightViewProjection[cameraFace] =
                camera->GetViewProjectionMatrix().Data();

            pointShadowCameras[cameraFace].emplace(*camera);
        }

        activePointLightPosition = lightPosition;
        activePointShadowFace = face;

        sceneLightingData.lighting.lightColorIntensity = {
            0.0F, 0.0F, 0.0F, 0.0F
        };
        // Ambient = 0, diffuse = 1, point-light count = 1,
        // spotlight count = 0.
        sceneLightingData.lighting.surfaceResponse = {
            0.0F, 1.0F, 1.0F, 0.0F
        };

        auto& pointLight = sceneLightingData.lighting.pointLights[0U];
        pointLight.positionRange = {
            position[0], position[1], position[2], 10.0F
        };
        pointLight.colorIntensity = {
            1.0F, 1.0F, 1.0F, 1.0F
        };
        pointLight.attenuation = {
            1.0F, 0.0F, 0.0F, 0.0F
        };

        sceneShadowData.pointLightPositionRange = {
            position[0], position[1], position[2], 10.0F
        };

        return
            device.WriteBuffer(
                uniformBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneLightingData, 1U}),
                error
            ) &&
            device.WriteBuffer(
                sceneShadowBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneShadowData, 1U}),
                error
            );
    };

    constexpr std::uint32_t sceneCenterX = TargetWidth / 2U;
    constexpr std::uint32_t sceneCenterY = TargetHeight / 2U;

    struct SlopedBiasAngleCase
    {
        const char* label;
        float radians;
    };

    constexpr std::array<SlopedBiasAngleCase, 4U> slopedBiasAngleCases{{
        {"30 degrees", 0.523598776F},
        {"45 degrees", 0.785398163F},
        {"60 degrees", 1.047197551F},
        {"75 degrees", 1.308996939F}
    }};

    constexpr float baselineSlopedAngleRadians = 1.047197551F;
    const float slopedNormalLightDot = std::cos(baselineSlopedAngleRadians);
    constexpr float slopedDepthGradient = 1.7320508F;

    const float sceneCenterNdcX =
        (2.0F * (static_cast<float>(sceneCenterX) + 0.5F) /
            static_cast<float>(TargetWidth)) - 1.0F;

    struct SlopedSelfShadowProfile
    {
        unsigned int minimum{255U};
        unsigned int maximum{0U};
        float average{0.0F};
        unsigned int fullyShadowed{0U};
    };

    const auto measureSlopedSelfShadowProfile =
        [&](const char* lightType) -> SlopedSelfShadowProfile
    {
        constexpr std::uint32_t profileStartX = 60U;
        constexpr std::size_t profileSampleCount = 9U;

        std::array<unsigned int, profileSampleCount> profile{};
        SlopedSelfShadowProfile measurements{};
        unsigned int sum = 0U;

        for (std::size_t sample = 0U;
             sample < profileSampleCount;
             ++sample)
        {
            const std::uint32_t x =
                profileStartX + static_cast<std::uint32_t>(sample);
            const unsigned int brightness =
                std::to_integer<unsigned int>(
                    pixels[pixelOffset(x, sceneCenterY)]
                );

            profile[sample] = brightness;
            measurements.minimum =
                brightness < measurements.minimum
                    ? brightness
                    : measurements.minimum;
            measurements.maximum =
                brightness > measurements.maximum
                    ? brightness
                    : measurements.maximum;
            sum += brightness;

            if (brightness <= 8U)
            {
                ++measurements.fullyShadowed;
            }
        }

        measurements.average =
            static_cast<float>(sum) /
            static_cast<float>(profileSampleCount);

        std::cout << "[INFO] " << lightType
                  << " sloped self-shadow profile:";
        for (const unsigned int brightness : profile)
        {
            std::cout << " " << brightness;
        }

        std::cout
            << " | min=" << measurements.minimum
            << " max=" << measurements.maximum
            << " avg=" << measurements.average
            << " fully-shadowed=" << measurements.fullyShadowed
            << static_cast<char>(10);

        return measurements;
    };


    // The production directional matrix is identity, so the receiver's
    // projected depth is 0.5. A stored depth of 1.0 must be fully lit.
    REQUIRE_OPERATION(
        clearCascadeZero(1.0F),
        "Fully-lit directional depth map should be initialized."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Production scene should render using the fully-lit depth map."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {255U, 255U, 255U, 255U},
            5U,
            "Production directional shadow fully-lit receiver"
        ),
        "A receiver in front of a clear depth map should be fully lit."
    );

    std::cout
        << "[PASS] Production scene shader renders a fully-lit directional receiver.\n";

    // A stored depth of zero is in front of the receiver. All nine PCF
    // samples must therefore classify it as shadowed.
    REQUIRE_OPERATION(
        clearCascadeZero(0.0F),
        "Fully-shadowed directional depth map should be initialized."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Production scene should render using the fully-shadowed depth map."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {0U, 0U, 0U, 255U},
            5U,
            "Production directional shadow fully-shadowed receiver"
        ),
        "A receiver behind the stored depth should be fully shadowed."
    );

    std::cout
        << "[PASS] Production scene shader renders a fully-shadowed directional receiver.\n";

    // Bias must suppress a small depth mismatch without detaching
    // shadows when the caster is meaningfully closer to the light.
    REQUIRE_OPERATION(
        clearCascadeZero(0.4999F),
        "Small depth-offset fixture should initialize."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Scene should render the small depth-offset fixture."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {255U, 255U, 255U, 255U},
            5U,
            "Shadow acne suppression at depth offset 0.0001"
        ),
        "A depth discrepancy smaller than the bias should remain illuminated."
    );

    REQUIRE_OPERATION(
        clearCascadeZero(0.4995F),
        "Large depth-offset fixture should initialize."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Scene should render the large depth-offset fixture."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {0U, 0U, 0U, 255U},
            5U,
            "Shadow retention at depth offset 0.0005"
        ),
        "A depth discrepancy larger than the bias should remain shadowed."
    );

    std::cout
        << "[PASS] Directional shadow bias suppresses small depth errors "
        << "without erasing larger shadows.\n";

    // Verify directional angle-dependent bias at four surface angles.
    constexpr float minimumDirectionalBias = 0.0002F;

    for (const SlopedBiasAngleCase& angleCase : slopedBiasAngleCases)
    {
        REQUIRE_OPERATION(
            updateSlopedReceiverAngle(angleCase.radians),
            "Directional angle case should update matching receiver and caster geometry."
        );

        const float slope = std::tan(angleCase.radians);
        const float receiverDepth =
            0.5F + slope * sceneCenterNdcX;
        const float normalLightDot = std::cos(angleCase.radians);

        const float biasCandidate =
            0.0010F * (1.0F - normalLightDot);
        const float expectedBias =
            biasCandidate > minimumDirectionalBias
                ? biasCandidate
                : minimumDirectionalBias;

        const float belowBiasOffset = expectedBias * 0.75F;
        const float aboveBiasOffset = expectedBias * 1.25F;

        REQUIRE(
            receiverDepth > aboveBiasOffset &&
                belowBiasOffset < expectedBias &&
                expectedBias < aboveBiasOffset,
            "Directional angle test offsets should bracket the calculated bias."
        );

        const unsigned int expectedBrightness =
            static_cast<unsigned int>(
                normalLightDot * 255.0F + 0.5F
            );
        const std::array<unsigned int, 4U> expectedPixel{
            expectedBrightness,
            expectedBrightness,
            expectedBrightness,
            255U
        };

        // A clear depth of 1.0 establishes the unshadowed diffuse response.
        REQUIRE_OPERATION(
            clearCascadeZero(1.0F),
            "Directional angle baseline depth map should initialize."
        );

        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Directional angle baseline receiver should render."
        );

        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                expectedPixel,
                18U,
                "Unshadowed directional receiver at " +
                    std::string(angleCase.label)
            ),
            "Directional receiver should have the expected diffuse brightness."
        );

        // A depth discrepancy below the calculated bias must remain lit.
        REQUIRE_OPERATION(
            clearCascadeZero(receiverDepth - belowBiasOffset),
            "Directional below-bias depth map should initialize."
        );

        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Directional below-bias receiver should render."
        );

        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                expectedPixel,
                18U,
                "Directional receiver below bias at " +
                    std::string(angleCase.label)
            ),
            "Directional bias should preserve receivers below its threshold."
        );

        // A depth discrepancy above the calculated bias must be shadowed.
        REQUIRE_OPERATION(
            clearCascadeZero(receiverDepth - aboveBiasOffset),
            "Directional above-bias depth map should initialize."
        );

        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Directional above-bias receiver should render."
        );

        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {0U, 0U, 0U, 255U},
                5U,
                "Directional receiver above bias at " +
                    std::string(angleCase.label)
            ),
            "Directional bias should not erase shadows above its threshold."
        );

        std::cout
            << "[PASS] Directional bias threshold at "
            << angleCase.label << ".\n";
    }

    REQUIRE_OPERATION(
        updateSlopedReceiverAngle(baselineSlopedAngleRadians),
        "The standard 60-degree receiver geometry should be restored."
    );

    std::cout
        << "[PASS] Directional angle-dependent bias protects receivers "
        << "from 30 through 75 degrees.\n";

    // Measure self-shadowing with identical sloped caster and receiver
    // geometry rendered through the production depth and scene pipelines.
    REQUIRE_OPERATION(
        clearCascadeZero(1.0F),
        "Sloped self-shadow depth map should initialize."
    );

    REQUIRE_OPERATION(
        renderSlopedShadowCaster(),
        "Production depth pipeline should render the sloped caster."
    );

    REQUIRE_OPERATION(
        renderProductionScene(false, true),
        "Production scene should render the matching sloped receiver."
    );

    constexpr float expectedSlopedPcfVisibility = 0.75F;
    const unsigned int expectedSlopedSelfShadowBrightness =
        static_cast<unsigned int>(
            slopedNormalLightDot *
            expectedSlopedPcfVisibility *
            255.0F + 0.5F
        );

    REQUIRE(
        expectedSlopedSelfShadowBrightness == 96U,
        "Sloped self-shadow expected brightness should match the weighted PCF calculation."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {
                expectedSlopedSelfShadowBrightness,
                expectedSlopedSelfShadowBrightness,
                expectedSlopedSelfShadowBrightness,
                255U
            },
            16U,
            "Real sloped caster and receiver self-shadow profile"
        ),
        "Matching sloped geometry should produce the expected partial PCF self-shadow profile."
    );

    // Measure self-shadowing across nine interior pixels of the slope.
    constexpr std::uint32_t slopeProfileStartX = 60U;
    constexpr std::size_t slopeProfileSampleCount = 9U;

    std::array<unsigned int, slopeProfileSampleCount> slopeProfile{};
    unsigned int slopeProfileMinimum = 255U;
    unsigned int slopeProfileMaximum = 0U;
    unsigned int slopeProfileSum = 0U;
    unsigned int fullyShadowedSlopeSamples = 0U;

    for (std::size_t sample = 0U;
         sample < slopeProfileSampleCount;
         ++sample)
    {
        const std::uint32_t x =
            slopeProfileStartX + static_cast<std::uint32_t>(sample);
        const std::size_t offset = pixelOffset(x, sceneCenterY);

        const unsigned int brightness =
            std::to_integer<unsigned int>(pixels[offset]);

        slopeProfile[sample] = brightness;
        slopeProfileMinimum =
            brightness < slopeProfileMinimum
                ? brightness
                : slopeProfileMinimum;
        slopeProfileMaximum =
            brightness > slopeProfileMaximum
                ? brightness
                : slopeProfileMaximum;
        slopeProfileSum += brightness;

        if (brightness <= 8U)
        {
            ++fullyShadowedSlopeSamples;
        }
    }

    const float slopeProfileAverage =
        static_cast<float>(slopeProfileSum) /
        static_cast<float>(slopeProfileSampleCount);

    std::cout << "[INFO] Directional sloped self-shadow profile:";
    for (const unsigned int brightness : slopeProfile)
    {
        std::cout << " " << brightness;
    }
    std::cout
        << " | min=" << slopeProfileMinimum
        << " max=" << slopeProfileMaximum
        << " avg=" << slopeProfileAverage
        << " fully-shadowed=" << fullyShadowedSlopeSamples
        << '\n';

    REQUIRE(
        fullyShadowedSlopeSamples == 0U,
        "Interior sloped receiver samples should not be fully shadowed."
    );

    REQUIRE(
        slopeProfileMinimum >= 24U &&
            slopeProfileMinimum <= 40U,
        "Sloped self-shadow minimum brightness should remain in the measured partial-shadow range."
    );

    REQUIRE(
        slopeProfileMaximum >= 88U &&
            slopeProfileMaximum <= 112U,
        "Sloped self-shadow profile should retain substantially illuminated samples."
    );

    REQUIRE(
        slopeProfileMaximum - slopeProfileMinimum >= 48U,
        "Sloped self-shadow profile should expose measurable spatial variation."
    );

    REQUIRE(
        slopeProfileAverage >= 45.0F &&
            slopeProfileAverage <= 80.0F,
        "Average sloped self-shadow brightness should remain within the measured PCF range."
    );

    std::cout
        << "[PASS] Nine-pixel directional sloped self-shadow profile "
        << "measured across the receiver.\n";

    // Generate the cascade depth map by drawing the actual square caster.
    REQUIRE_OPERATION(
        renderShadowCaster(),
        "Production shadow pipeline should render the square caster."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Production scene should render using the generated caster depth map."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {0U, 0U, 0U, 255U},
            5U,
            "Receiver directly beneath the rendered shadow caster"
        ),
        "A real caster should produce a dark receiver pixel beneath it."
    );

    REQUIRE(
        checkPixel(
            84U,
            sceneCenterY,
            {255U, 255U, 255U, 255U},
            5U,
            "Receiver outside the rendered shadow caster"
        ),
        "A receiver outside the caster projection should remain lit."
    );

    // Verify that two independent casters can move without disturbing
    // the other caster or the stationary receiver.
    const CameraUniformData savedIndependentCasterCameraData =
        sceneCameraData;
    const ObjectUniformData savedIndependentCasterObjectData =
        sceneObjectData;
    const SceneLightingBlockData savedIndependentCasterLightingData =
        sceneLightingData;
    const SceneShadowCameraBlockData savedIndependentCasterShadowData =
        sceneShadowData;

    // Place two square casters at separate horizontal positions.
    // The receiver and camera remain fixed throughout all three samples.
    std::array<ShadowCasterVertex, 12U> twoCasterVertices{};

    for (std::size_t vertex = 0U;
         vertex < shadowCasterVertices.size();
         ++vertex)
    {
        twoCasterVertices[vertex] = shadowCasterVertices[vertex];
        twoCasterVertices[vertex].x -= 0.25F;

        twoCasterVertices[vertex + 6U] = shadowCasterVertices[vertex];
        twoCasterVertices[vertex + 6U].x += 0.25F;
    }

    BufferDesc twoCasterBufferDesc{};
    twoCasterBufferDesc.sizeBytes = sizeof(twoCasterVertices);
    twoCasterBufferDesc.usage = BufferUsage::Vertex;
    twoCasterBufferDesc.dynamic = true;

    const BufferCreateResult twoCasterBuffer = device.CreateBuffer(
        twoCasterBufferDesc,
        std::as_bytes(std::span{twoCasterVertices})
    );

    REQUIRE_CREATED(
        twoCasterBuffer,
        "Independent shadow caster vertex buffer should be created."
    );

    // Use identity camera and receiver transforms. Cascade zero is selected
    // at this view depth, and the directional light points along +Z.
    sceneCameraData = {};
    SetIdentity(sceneCameraData.viewProjection);
    sceneCameraData.cameraPosition = {0.0F, 0.0F, 2.0F, 1.0F};

    sceneObjectData = {};
    SetIdentity(sceneObjectData.model);

    sceneLightingData.lighting.lightDirection = {
        0.0F, 0.0F, 1.0F, 0.0F
    };
    sceneLightingData.lighting.lightColorIntensity = {
        1.0F, 1.0F, 1.0F, 1.0F
    };
    sceneLightingData.lighting.surfaceResponse = {
        0.0F, 1.0F, 0.0F, 0.0F
    };

    SetIdentity(sceneShadowData.directionalLightViewProjection[0U]);

    const auto writeTwoCasterVertices = [&]() -> bool
    {
        return device.WriteBuffer(
            twoCasterBuffer.handle,
            0U,
            std::as_bytes(std::span{twoCasterVertices}),
            error
        );
    };

    const auto renderTwoCasterDepthMap = [&]() -> bool
    {
        if (!device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneCameraData, 1U}),
                error
            ) ||
            !device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneObjectData, 1U}),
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
            device.BindRenderTarget(depthTargets[6U], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(twoCasterBuffer.handle, 0U, error) &&
            device.Draw(12U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);

            if (!abortError.empty())
            {
                error += " " + abortError;
            }

            return false;
        }

        return device.EndFrame(error);
    };

    REQUIRE_OPERATION(
        device.WriteBuffer(
            uniformBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneLightingData, 1U}),
            error
        ) &&
        device.WriteBuffer(
            sceneShadowBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneShadowData, 1U}),
            error
        ),
        "Independent caster lighting and shadow uniforms should upload."
    );

    REQUIRE_OPERATION(
        writeTwoCasterVertices(),
        "Both independent caster vertex ranges should upload."
    );

    constexpr std::uint32_t firstCasterSampleX = 48U;
    constexpr std::uint32_t secondCasterSampleX = 80U;
    constexpr unsigned int casterPixelTolerance = 5U;

    const std::array<unsigned int, 4U> expectedShadowPixel{
        0U, 0U, 0U, 255U
    };
    const std::array<unsigned int, 4U> expectedLitPixel{
        255U, 255U, 255U, 255U
    };

    const auto renderAndReadTwoCasters = [&]() -> bool
    {
        return
            renderTwoCasterDepthMap() &&
            renderProductionScene();
    };

    REQUIRE_OPERATION(
        renderAndReadTwoCasters(),
        "Both casters should render and shadow the stationary receiver."
    );

    REQUIRE(
        checkPixel(
            firstCasterSampleX,
            sceneCenterY,
            expectedShadowPixel,
            casterPixelTolerance,
            "First caster baseline shadow"
        ) &&
        checkPixel(
            secondCasterSampleX,
            sceneCenterY,
            expectedShadowPixel,
            casterPixelTolerance,
            "Second caster baseline shadow"
        ),
        "Both separated casters should shadow their own receiver regions."
    );

    const auto stationaryReceiverModel = sceneObjectData.model;
    const auto stationaryReceiverViewProjection =
        sceneCameraData.viewProjection;

    // Move only the first caster away from its original receiver location.
    for (std::size_t vertex = 0U; vertex < 6U; ++vertex)
    {
        twoCasterVertices[vertex].x -= 0.45F;
    }

    REQUIRE_OPERATION(
        device.WriteBuffer(
            twoCasterBuffer.handle,
            0U,
            std::as_bytes(std::span{twoCasterVertices}.first(6U)),
            error
        ),
        "Only the first caster's vertices should update."
    );

    REQUIRE_OPERATION(
        renderAndReadTwoCasters(),
        "The first caster movement should render and read back."
    );

    REQUIRE(
        checkPixel(
            firstCasterSampleX,
            sceneCenterY,
            expectedLitPixel,
            casterPixelTolerance,
            "First receiver after moving its caster"
        ) &&
        checkPixel(
            secondCasterSampleX,
            sceneCenterY,
            expectedShadowPixel,
            casterPixelTolerance,
            "Stationary second caster after first caster movement"
        ),
        "Moving the first caster should remove only its shadow."
    );

    REQUIRE(
        sceneObjectData.model == stationaryReceiverModel &&
        sceneCameraData.viewProjection == stationaryReceiverViewProjection,
        "The receiver model and camera should remain unchanged during first-caster movement."
    );

    // Restore the first caster and move only the second caster.
    for (std::size_t vertex = 0U; vertex < 6U; ++vertex)
    {
        twoCasterVertices[vertex].x += 0.45F;
        twoCasterVertices[vertex + 6U].x += 0.45F;
    }

    REQUIRE_OPERATION(
        writeTwoCasterVertices(),
        "Restored first and moved second caster vertices should upload."
    );

    REQUIRE_OPERATION(
        renderAndReadTwoCasters(),
        "The second caster movement should render and read back."
    );

    REQUIRE(
        checkPixel(
            firstCasterSampleX,
            sceneCenterY,
            expectedShadowPixel,
            casterPixelTolerance,
            "Stationary first caster after second caster movement"
        ) &&
        checkPixel(
            secondCasterSampleX,
            sceneCenterY,
            expectedLitPixel,
            casterPixelTolerance,
            "Second receiver after moving its caster"
        ),
        "Moving the second caster should remove only its shadow."
    );

    REQUIRE(
        sceneObjectData.model == stationaryReceiverModel &&
        sceneCameraData.viewProjection == stationaryReceiverViewProjection,
        "The receiver model and camera should remain unchanged during second-caster movement."
    );

    std::cout
        << "[PASS] Two Vulkan casters independently move their shadows while "
        << "the other caster and stationary receiver remain unchanged.\n";

    // Restore all production uniforms and the original single-caster depth
    // map so the following PCF regression checks retain their baseline.
    sceneCameraData = savedIndependentCasterCameraData;
    sceneObjectData = savedIndependentCasterObjectData;
    sceneLightingData = savedIndependentCasterLightingData;
    sceneShadowData = savedIndependentCasterShadowData;

    REQUIRE_OPERATION(
        device.WriteBuffer(
            sceneCameraBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneCameraData, 1U}),
            error
        ) &&
        device.WriteBuffer(
            sceneObjectBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneObjectData, 1U}),
            error
        ) &&
        device.WriteBuffer(
            uniformBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneLightingData, 1U}),
            error
        ) &&
        device.WriteBuffer(
            sceneShadowBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneShadowData, 1U}),
            error
        ),
        "Original scene, lighting, and shadow uniforms should be restored."
    );

    REQUIRE_OPERATION(
        renderShadowCaster(),
        "Original directional caster depth map should be restored."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Original production receiver image should be restored."
    );

    std::cout
        << "[PASS] Real caster produces a shadow; outside receiver remains lit.\n";


    // Measure directional PCF brightness across the caster's right edge.
    constexpr std::uint32_t edgeProfileStartX = 64U;
    constexpr std::size_t edgeProfileSampleCount = 21U;

    std::array<unsigned int, edgeProfileSampleCount> edgeProfile{};
    unsigned int intermediatePixelCount = 0U;
    bool edgeProfileMonotonic = true;

    for (std::size_t sample = 0U;
         sample < edgeProfileSampleCount;
         ++sample)
    {
        const std::uint32_t x =
            edgeProfileStartX + static_cast<std::uint32_t>(sample);
        const std::size_t offset = pixelOffset(x, sceneCenterY);

        const unsigned int brightness =
            std::to_integer<unsigned int>(pixels[offset]);

        edgeProfile[sample] = brightness;

        if (brightness > 8U && brightness < 247U)
        {
            ++intermediatePixelCount;
        }

        if (sample > 0U &&
            edgeProfile[sample - 1U] > brightness + 1U)
        {
            edgeProfileMonotonic = false;
        }
    }

    if (!edgeProfileMonotonic || intermediatePixelCount == 0U)
    {
        std::cerr << "[INFO] Directional PCF edge profile:";
        for (const unsigned int brightness : edgeProfile)
        {
            std::cerr << " " << brightness;
        }
        std::cerr << '\n';
    }

    REQUIRE(
        edgeProfileMonotonic,
        "Directional PCF edge brightness should increase monotonically."
    );

    REQUIRE(
        intermediatePixelCount >= 1U,
        "Directional PCF should produce intermediate edge brightness."
    );

    std::cout
        << "[PASS] Directional PCF edge profile contains "
        << intermediatePixelCount << " partially illuminated pixels.\n";

    // End-to-end point-light shadow verification for all six faces.
    REQUIRE_OPERATION(
        clearAllPointShadowFaces(),
        "All six point-shadow faces should start fully lit."
    );

    for (std::size_t face = 0U; face < 6U; ++face)
    {
        REQUIRE_OPERATION(
            configurePointLightForFace(face),
            "Point-light uniforms should update for the selected face."
        );

        const std::size_t otherFace = face ^ std::size_t{1U};
        const bool useNegativeZNormal = face == 4U;

        // A caster on a different face must not shadow this receiver.
        REQUIRE_OPERATION(
            renderPointShadowCasterFace(otherFace),
            "Caster should render on the non-selected point-shadow face."
        );

        REQUIRE_OPERATION(
            renderProductionScene(useNegativeZNormal),
            "Production scene should render the point-shadow lit case."
        );

        // Side faces have a 0.6 diffuse term; +/-Z have a 1.0 term.
        const unsigned int expectedLit = face < 4U ? 153U : 255U;

        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {expectedLit, expectedLit, expectedLit, 255U},
                18U,
                "Point-shadow face isolation, face " + std::to_string(face)
            ),
            "A caster on another face must not shadow the selected receiver."
        );

        REQUIRE_OPERATION(
            clearPointShadowFace(otherFace),
            "The non-selected point-shadow face should reset to lit."
        );

        // The -Z face places the point light directly above the receiver.
        // Its +Z normal faces the light, so the shader uses its minimum
        // point-shadow bias of 0.00025. Derive depth from the actual camera.
        if (face == 5U)
        {
            REQUIRE(
                pointShadowCameras[face].has_value(),
                "The selected point-shadow camera should exist."
            );

            const Katz::Math::Vector4 receiverClip =
                pointShadowCameras[face]->GetViewProjectionMatrix().Transform({
                    0.0F, 0.0F, 0.5F, 1.0F
                });

            REQUIRE(
                std::isfinite(receiverClip.w) && receiverClip.w > 0.0001F,
                "The point-shadow receiver should be in front of the camera."
            );

            const float receiverDepth =
                receiverClip.z / receiverClip.w;

            REQUIRE(
                std::isfinite(receiverDepth) &&
                    receiverDepth > 0.0F &&
                    receiverDepth < 1.0F,
                "The point-shadow receiver depth should be inside the clip range."
            );

            REQUIRE_OPERATION(
                clearPointShadowFaceAtDepth(
                    face,
                    receiverDepth - 0.0001F
                ),
                "Small point-shadow depth-offset fixture should initialize."
            );

            REQUIRE_OPERATION(
                renderProductionScene(useNegativeZNormal),
                "Scene should render the small point-shadow depth offset."
            );

            REQUIRE(
                checkPixel(
                    sceneCenterX,
                    sceneCenterY,
                    {255U, 255U, 255U, 255U},
                    5U,
                    "Point-shadow acne suppression at depth offset 0.0001"
                ),
                "A point-shadow depth discrepancy smaller than the bias should remain lit."
            );

            REQUIRE_OPERATION(
                clearPointShadowFaceAtDepth(
                    face,
                    receiverDepth - 0.0005F
                ),
                "Large point-shadow depth-offset fixture should initialize."
            );

            REQUIRE_OPERATION(
                renderProductionScene(useNegativeZNormal),
                "Scene should render the large point-shadow depth offset."
            );

            REQUIRE(
                checkPixel(
                    sceneCenterX,
                    sceneCenterY,
                    {0U, 0U, 0U, 255U},
                    5U,
                    "Point-shadow retention at depth offset 0.0005"
                ),
                "A point-shadow depth discrepancy larger than the bias should remain shadowed."
            );

            std::cout
                << "[PASS] Point-shadow bias suppresses small depth errors "
                << "without erasing larger shadows.\n";
        }

        // Verify angle-dependent point-shadow bias on the sloped receiver.
        if (face == 5U)
        {
            constexpr float minimumPointBias = 0.00025F;
            constexpr float slopedPointDepthOffset = 0.0004F;
            constexpr float excessivePointDepthOffset = 0.0007F;

            const float sceneCenterNdcY =
                (2.0F * (static_cast<float>(sceneCenterY) + 0.5F) /
                    static_cast<float>(TargetHeight)) - 1.0F;

            const Katz::Math::Vector3 slopedPointReceiverPosition{
                sceneCenterNdcX,
                sceneCenterNdcY,
                0.5F + slopedDepthGradient * sceneCenterNdcX
            };

            const Katz::Math::Vector4 slopedPointReceiverClip =
                pointShadowCameras[face]->GetViewProjectionMatrix().Transform({
                    slopedPointReceiverPosition.x,
                    slopedPointReceiverPosition.y,
                    slopedPointReceiverPosition.z,
                    1.0F
                });

            REQUIRE(
                std::isfinite(slopedPointReceiverClip.w) &&
                    slopedPointReceiverClip.w > 0.0001F,
                "Sloped point-shadow receiver should be in front of the camera."
            );

            const float slopedPointReceiverDepth =
                slopedPointReceiverClip.z / slopedPointReceiverClip.w;

            REQUIRE(
                std::isfinite(slopedPointReceiverDepth) &&
                    slopedPointReceiverDepth > 0.0F &&
                    slopedPointReceiverDepth < 1.0F,
                "Sloped point-shadow receiver depth should be inside the clip range."
            );

            const Katz::Math::Vector3 slopedReceiverNormal{
                -0.8660254F, 0.0F, 0.5F
            };

            Katz::Math::Vector3 pointDirectionToLight{};
            REQUIRE(
                Katz::Math::TryNormalize(
                    activePointLightPosition - slopedPointReceiverPosition,
                    pointDirectionToLight
                ),
                "Sloped point-light direction should be normalizable."
            );

            const float pointNormalLightDot =
                Katz::Math::Dot(
                    slopedReceiverNormal,
                    pointDirectionToLight
                );

            REQUIRE(
                pointNormalLightDot > 0.0F &&
                    pointNormalLightDot < 1.0F,
                "Sloped receiver should have a positive, non-maximum light-facing dot product."
            );

            const float pointBiasCandidate =
                0.0012F * (1.0F - pointNormalLightDot);
            const float expectedSlopedPointBias =
                pointBiasCandidate > minimumPointBias
                    ? pointBiasCandidate
                    : minimumPointBias;

            REQUIRE(
                minimumPointBias < slopedPointDepthOffset &&
                    slopedPointDepthOffset < expectedSlopedPointBias &&
                    expectedSlopedPointBias < excessivePointDepthOffset,
                "Point-shadow depth offsets should bracket the angle-dependent bias."
            );

            const unsigned int expectedSlopedPointBrightness =
                static_cast<unsigned int>(
                    pointNormalLightDot * 255.0F + 0.5F
                );

            const std::array<unsigned int, 4U> expectedSlopedPointPixel{
                expectedSlopedPointBrightness,
                expectedSlopedPointBrightness,
                expectedSlopedPointBrightness,
                255U
            };

            REQUIRE_OPERATION(
                clearPointShadowFaceAtDepth(face, 1.0F),
                "Sloped point-shadow baseline depth map should initialize."
            );

            REQUIRE_OPERATION(
                renderProductionScene(false, true),
                "Sloped point-shadow baseline should render."
            );

            REQUIRE(
                checkPixel(
                    sceneCenterX,
                    sceneCenterY,
                    expectedSlopedPointPixel,
                    18U,
                    "Unshadowed sloped point-light receiver"
                ),
                "Sloped point receiver should produce its expected diffuse brightness."
            );

            // The offset exceeds the minimum bias but remains below
            // the slope-adjusted bias, so the receiver should stay lit.
            REQUIRE_OPERATION(
                clearPointShadowFaceAtDepth(
                    face,
                    slopedPointReceiverDepth - slopedPointDepthOffset
                ),
                "Sloped point-shadow bias-threshold fixture should initialize."
            );

            REQUIRE_OPERATION(
                renderProductionScene(false, true),
                "Sloped point receiver should render with the bias-threshold map."
            );

            REQUIRE(
                checkPixel(
                    sceneCenterX,
                    sceneCenterY,
                    expectedSlopedPointPixel,
                    18U,
                    "Angle-dependent point bias on sloped receiver"
                ),
                "Angle-dependent point bias should keep the sloped receiver illuminated."
            );

            // A discrepancy larger than the angle-dependent bias
            // must still produce a shadow.
            REQUIRE_OPERATION(
                clearPointShadowFaceAtDepth(
                    face,
                    slopedPointReceiverDepth - excessivePointDepthOffset
                ),
                "Large sloped point-shadow depth-offset fixture should initialize."
            );

            REQUIRE_OPERATION(
                renderProductionScene(false, true),
                "Sloped point receiver should render with the larger depth offset."
            );

            REQUIRE(
                checkPixel(
                    sceneCenterX,
                    sceneCenterY,
                    {0U, 0U, 0U, 255U},
                    5U,
                    "Sloped point receiver beyond angle-dependent bias"
                ),
                "A depth discrepancy larger than the point angle-dependent bias should remain shadowed."
            );

            std::cout
                << "[PASS] Point-shadow angle-dependent bias protects sloped receivers.\n";
        }

        // Extend point-light bias coverage across four receiver angles.
        if (face == 5U)
        {
            constexpr float multiAngleMinimumPointBias = 0.00025F;

            const float multiAnglePointNdcY =
                (2.0F * (static_cast<float>(sceneCenterY) + 0.5F) /
                    static_cast<float>(TargetHeight)) - 1.0F;

            for (const SlopedBiasAngleCase& angleCase : slopedBiasAngleCases)
            {
                REQUIRE_OPERATION(
                    updateSlopedReceiverAngle(angleCase.radians),
                    "Point multi-angle geometry should update."
                );

                const float slope = std::tan(angleCase.radians);
                const Katz::Math::Vector3 receiverPosition{
                    sceneCenterNdcX,
                    multiAnglePointNdcY,
                    0.5F + slope * sceneCenterNdcX
                };

                const Katz::Math::Vector4 receiverClip =
                    pointShadowCameras[face]->GetViewProjectionMatrix().Transform({
                        receiverPosition.x,
                        receiverPosition.y,
                        receiverPosition.z,
                        1.0F
                    });

                REQUIRE(
                    std::isfinite(receiverClip.w) &&
                        receiverClip.w > 0.0001F,
                    "Point multi-angle receiver should be in front of its camera."
                );

                const float receiverDepth =
                    receiverClip.z / receiverClip.w;

                REQUIRE(
                    std::isfinite(receiverDepth) &&
                        receiverDepth > 0.0F &&
                        receiverDepth < 1.0F,
                    "Point multi-angle receiver depth should be inside the clip range."
                );

                const Katz::Math::Vector3 receiverNormal{
                    -std::sin(angleCase.radians),
                    0.0F,
                    std::cos(angleCase.radians)
                };

                Katz::Math::Vector3 directionToLight{};
                REQUIRE(
                    Katz::Math::TryNormalize(
                        activePointLightPosition - receiverPosition,
                        directionToLight
                    ),
                    "Point multi-angle light direction should be normalizable."
                );

                const float normalLightDot =
                    Katz::Math::Dot(receiverNormal, directionToLight);

                REQUIRE(
                    normalLightDot > 0.0F && normalLightDot < 1.0F,
                    "Point multi-angle receiver should face its light."
                );

                const float biasCandidate =
                    0.0012F * (1.0F - normalLightDot);
                const float expectedBias =
                    biasCandidate > multiAngleMinimumPointBias
                        ? biasCandidate
                        : multiAngleMinimumPointBias;

                const float belowBiasOffset = expectedBias * 0.75F;
                const float aboveBiasOffset = expectedBias * 1.25F;

                REQUIRE(
                    std::isfinite(expectedBias) &&
                        receiverDepth > aboveBiasOffset,
                    "Point multi-angle bias offsets should be valid."
                );

                const unsigned int expectedBrightness =
                    static_cast<unsigned int>(
                        normalLightDot * 255.0F + 0.5F
                    );
                const std::array<unsigned int, 4U> expectedPixel{
                    expectedBrightness,
                    expectedBrightness,
                    expectedBrightness,
                    255U
                };

                REQUIRE_OPERATION(
                    clearPointShadowFaceAtDepth(face, 1.0F),
                    "Point multi-angle baseline depth should initialize."
                );
                REQUIRE_OPERATION(
                    renderProductionScene(false, true),
                    "Point multi-angle baseline should render."
                );
                REQUIRE(
                    checkPixel(
                        sceneCenterX,
                        sceneCenterY,
                        expectedPixel,
                        18U,
                        "Point multi-angle unshadowed receiver at " +
                            std::string(angleCase.label)
                    ),
                    "Point multi-angle baseline brightness should match its normal."
                );

                REQUIRE_OPERATION(
                    clearPointShadowFaceAtDepth(
                        face,
                        receiverDepth - belowBiasOffset
                    ),
                    "Point multi-angle below-bias depth should initialize."
                );
                REQUIRE_OPERATION(
                    renderProductionScene(false, true),
                    "Point multi-angle below-bias receiver should render."
                );
                REQUIRE(
                    checkPixel(
                        sceneCenterX,
                        sceneCenterY,
                        expectedPixel,
                        18U,
                        "Point receiver below bias at " +
                            std::string(angleCase.label)
                    ),
                    "Point bias should preserve receivers below its threshold."
                );

                REQUIRE_OPERATION(
                    clearPointShadowFaceAtDepth(
                        face,
                        receiverDepth - aboveBiasOffset
                    ),
                    "Point multi-angle above-bias depth should initialize."
                );
                REQUIRE_OPERATION(
                    renderProductionScene(false, true),
                    "Point multi-angle above-bias receiver should render."
                );
                REQUIRE(
                    checkPixel(
                        sceneCenterX,
                        sceneCenterY,
                        {0U, 0U, 0U, 255U},
                        5U,
                        "Point receiver above bias at " +
                            std::string(angleCase.label)
                    ),
                    "Point bias should preserve shadows above its threshold."
                );

                std::cout
                    << "[PASS] Point-shadow bias threshold at "
                    << angleCase.label << ".\n";
            }

            REQUIRE_OPERATION(
                updateSlopedReceiverAngle(baselineSlopedAngleRadians),
                "Point receiver should return to the 60-degree baseline."
            );
        }

        // Measure self-shadowing from matching sloped geometry rendered
        // through the real point-light perspective depth pipeline.
        if (face == 5U)
        {
            const float sceneCenterNdcY =
                (2.0F * (static_cast<float>(sceneCenterY) + 0.5F) /
                    static_cast<float>(TargetHeight)) - 1.0F;

            const Katz::Math::Vector3 slopedPointReceiverPosition{
                sceneCenterNdcX,
                sceneCenterNdcY,
                0.5F + slopedDepthGradient * sceneCenterNdcX
            };

            const Katz::Math::Vector3 slopedReceiverNormal{
                -0.8660254F, 0.0F, 0.5F
            };

            Katz::Math::Vector3 pointDirectionToLight{};
            REQUIRE(
                Katz::Math::TryNormalize(
                    activePointLightPosition - slopedPointReceiverPosition,
                    pointDirectionToLight
                ),
                "Sloped point receiver light direction should be normalizable."
            );

            const float slopedPointDiffuse =
                Katz::Math::Dot(
                    slopedReceiverNormal,
                    pointDirectionToLight
                );

            REQUIRE(
                slopedPointDiffuse > 0.0F,
                "Sloped point receiver should face the light."
            );

            REQUIRE_OPERATION(
                renderSlopedPointShadowCasterFace(face),
                "Production point-shadow pipeline should render the sloped caster."
            );

            REQUIRE_OPERATION(
                renderProductionScene(false, true),
                "Production scene should render the matching sloped point receiver."
            );

            // Nearest sampling and the directional slope produce one lit
            // PCF column out of four weighted columns: 25% visibility.
            constexpr float expectedSlopedPointPcfVisibility = 0.25F;
            const unsigned int expectedSlopedPointSelfShadowBrightness =
                static_cast<unsigned int>(
                    slopedPointDiffuse *
                    expectedSlopedPointPcfVisibility *
                    255.0F + 0.5F
                );

            REQUIRE(
                expectedSlopedPointSelfShadowBrightness >= 31U &&
                    expectedSlopedPointSelfShadowBrightness <= 33U,
                "Sloped point self-shadow brightness should match the weighted PCF calculation."
            );

            REQUIRE(
                checkPixel(
                    sceneCenterX,
                    sceneCenterY,
                    {
                        expectedSlopedPointSelfShadowBrightness,
                        expectedSlopedPointSelfShadowBrightness,
                        expectedSlopedPointSelfShadowBrightness,
                        255U
                    },
                    16U,
                    "Real sloped point caster and receiver self-shadow profile"
                ),
                "Matching sloped point geometry should produce the expected partial PCF self-shadow profile."
            );

            const SlopedSelfShadowProfile pointProfile =
                measureSlopedSelfShadowProfile("Point-light");

            REQUIRE(
                pointProfile.fullyShadowed == 0U,
                "Interior point-light slope samples should not be fully shadowed."
            );
            REQUIRE(
                pointProfile.minimum >= 24U &&
                    pointProfile.minimum <= 40U,
                "Point-light sloped self-shadow minimum should remain in the measured partial-shadow range."
            );
            REQUIRE(
                pointProfile.maximum >= 96U &&
                    pointProfile.maximum <= 120U,
                "Point-light sloped self-shadow maximum should retain substantially illuminated samples."
            );
            REQUIRE(
                pointProfile.maximum - pointProfile.minimum >= 48U,
                "Point-light sloped self-shadow profile should expose measurable spatial variation."
            );
            REQUIRE(
                pointProfile.average >= 65.0F &&
                    pointProfile.average <= 90.0F,
                "Point-light sloped self-shadow average should remain within the measured PCF range."
            );

            std::cout
                << "[PASS] Real sloped point caster produces "
                << expectedSlopedPointSelfShadowBrightness
                << "/255 self-shadow PCF brightness.\n";
        }

        // A caster on the selected face must shadow the receiver.
        REQUIRE_OPERATION(
            renderPointShadowCasterFace(face),
            "Caster should render on the selected point-shadow face."
        );

        REQUIRE_OPERATION(
            renderProductionScene(useNegativeZNormal),
            "Production scene should render the point-shadowed case."
        );

        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {0U, 0U, 0U, 255U},
                5U,
                "Point-shadow selected face, face " + std::to_string(face)
            ),
            "A caster on the selected point-shadow face must shadow the receiver."
        );

        REQUIRE_OPERATION(
            clearPointShadowFace(face),
            "The selected point-shadow face should reset after its test."
        );
    }

    std::cout
        << "[PASS] All six point-shadow faces pass lit-isolation and shadowed-pixel tests.\n";


    // End-to-end spotlight shadow test using the production camera,
    // depth-only caster pipeline, scene shader, and Vulkan pixel readback.
    constexpr Katz::Math::Vector3 spotlightPosition{0.0F, 0.0F, 2.0F};
    constexpr Katz::Math::Vector3 spotlightDirection{0.0F, 0.0F, -1.0F};
    constexpr float spotlightOuterAngle = 0.18F;
    constexpr float spotlightInnerAngle = 0.10F;
    constexpr float spotlightRange = 10.0F;

    Katz::Math::CameraDesc spotlightCameraDesc{};
    spotlightCameraDesc.transform.position = spotlightPosition;
    spotlightCameraDesc.transform.rotation =
        Katz::Math::Quaternion::FromEulerRadians({
            std::asin(spotlightDirection.y),
            std::atan2(-spotlightDirection.x, -spotlightDirection.z),
            0.0F
        });
    spotlightCameraDesc.projectionType =
        Katz::Math::CameraProjectionType::Perspective;
    spotlightCameraDesc.verticalFovRadians = spotlightOuterAngle * 2.0F;
    spotlightCameraDesc.aspectRatio = 1.0F;
    spotlightCameraDesc.nearPlane = 0.1F;
    spotlightCameraDesc.farPlane = spotlightRange;

    const auto spotlightCamera = Katz::Math::Camera::Create(
        spotlightCameraDesc,
        error
    );

    REQUIRE(
        spotlightCamera.has_value(),
        "Production-style spotlight camera should be valid."
    );

    REQUIRE(
        Katz::Math::Dot(
            spotlightCamera->GetForward(),
            spotlightDirection
        ) > 0.999F,
        "Spotlight camera should look along the configured light direction."
    );

    sceneShadowData.spotLightViewProjection =
        spotlightCamera->GetViewProjectionMatrix().Data();
    sceneShadowData.spotLightPositionRange = {
        spotlightPosition.x,
        spotlightPosition.y,
        spotlightPosition.z,
        spotlightRange
    };

    // Disable directional and point lighting. Only spotlight zero contributes.
    sceneLightingData.lighting.lightColorIntensity = {
        0.0F, 0.0F, 0.0F, 0.0F
    };
    sceneLightingData.lighting.surfaceResponse = {
        0.0F, 1.0F, 0.0F, 1.0F
    };

    auto& spotlightUniform = sceneLightingData.lighting.spotLights[0U];
    spotlightUniform.positionRange = {
        spotlightPosition.x,
        spotlightPosition.y,
        spotlightPosition.z,
        spotlightRange
    };
    spotlightUniform.directionOuterCos = {
        spotlightDirection.x,
        spotlightDirection.y,
        spotlightDirection.z,
        std::cos(spotlightOuterAngle)
    };
    spotlightUniform.colorIntensity = {
        1.0F, 1.0F, 1.0F, 1.0F
    };
    spotlightUniform.attenuationInnerCos = {
        1.0F,
        0.0F,
        0.0F,
        std::cos(spotlightInnerAngle)
    };

    REQUIRE_OPERATION(
        device.WriteBuffer(
            uniformBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneLightingData, 1U}),
            error
        ) &&
        device.WriteBuffer(
            sceneShadowBuffer.handle,
            0U,
            std::as_bytes(std::span{&sceneShadowData, 1U}),
            error
        ),
        "Spotlight lighting and camera uniforms should upload."
    );

    const auto clearSpotlightShadowAtDepth =
        [&](float depth) -> bool
    {
        if (!device.BeginFrame(error))
        {
            return false;
        }

        const bool clearOk =
            device.BindRenderTarget(depthTargets[9U], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(depth, error);

        if (!clearOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    const auto clearSpotlightShadow = [&]() -> bool
    {
        return clearSpotlightShadowAtDepth(1.0F);
    };

    REQUIRE_OPERATION(
        clearSpotlightShadow(),
        "Spotlight depth map should start fully lit."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Scene should render with an empty spotlight shadow map."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {255U, 255U, 255U, 255U},
            8U,
            "Unshadowed spotlight center receiver"
        ),
        "Receiver inside an unobstructed spotlight cone should be illuminated."
    );

    // Derive the receiver depth from the actual production spotlight camera.
    // The +Z receiver normal faces the light, giving the minimum 0.00025 bias.
    const Katz::Math::Vector4 spotlightReceiverClip =
        spotlightCamera->GetViewProjectionMatrix().Transform({
            0.0F, 0.0F, 0.5F, 1.0F
        });

    REQUIRE(
        std::isfinite(spotlightReceiverClip.w) &&
            spotlightReceiverClip.w > 0.0001F,
        "The spotlight receiver should be in front of the camera."
    );

    const float spotlightReceiverDepth =
        spotlightReceiverClip.z / spotlightReceiverClip.w;

    REQUIRE(
        std::isfinite(spotlightReceiverDepth) &&
            spotlightReceiverDepth > 0.0F &&
            spotlightReceiverDepth < 1.0F,
        "The spotlight receiver depth should be inside the clip range."
    );

    REQUIRE_OPERATION(
        clearSpotlightShadowAtDepth(
            spotlightReceiverDepth - 0.0001F
        ),
        "Small spotlight depth-offset fixture should initialize."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Scene should render the small spotlight depth offset."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {255U, 255U, 255U, 255U},
            8U,
            "Spotlight acne suppression at depth offset 0.0001"
        ),
        "A spotlight depth discrepancy smaller than the bias should remain lit."
    );

    REQUIRE_OPERATION(
        clearSpotlightShadowAtDepth(
            spotlightReceiverDepth - 0.0005F
        ),
        "Large spotlight depth-offset fixture should initialize."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Scene should render the large spotlight depth offset."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {0U, 0U, 0U, 255U},
            5U,
            "Spotlight shadow retention at depth offset 0.0005"
        ),
        "A spotlight depth discrepancy larger than the bias should remain shadowed."
    );

    std::cout
        << "[PASS] Spotlight shadow bias suppresses small depth errors "
        << "without erasing larger shadows.\n";

    // Verify angle-dependent spotlight bias on the sloped receiver.
    constexpr float minimumSpotlightBias = 0.00025F;
    constexpr float slopedSpotlightDepthOffset = 0.0004F;
    constexpr float excessiveSpotlightDepthOffset = 0.0007F;

    const float sceneCenterNdcY =
        (2.0F * (static_cast<float>(sceneCenterY) + 0.5F) /
            static_cast<float>(TargetHeight)) - 1.0F;

    const Katz::Math::Vector3 slopedSpotlightReceiverPosition{
        sceneCenterNdcX,
        sceneCenterNdcY,
        0.5F + slopedDepthGradient * sceneCenterNdcX
    };

    const Katz::Math::Vector4 slopedSpotlightReceiverClip =
        spotlightCamera->GetViewProjectionMatrix().Transform({
            slopedSpotlightReceiverPosition.x,
            slopedSpotlightReceiverPosition.y,
            slopedSpotlightReceiverPosition.z,
            1.0F
        });

    REQUIRE(
        std::isfinite(slopedSpotlightReceiverClip.w) &&
            slopedSpotlightReceiverClip.w > 0.0001F,
        "Sloped spotlight receiver should be in front of the camera."
    );

    const float slopedSpotlightReceiverDepth =
        slopedSpotlightReceiverClip.z / slopedSpotlightReceiverClip.w;

    REQUIRE(
        std::isfinite(slopedSpotlightReceiverDepth) &&
            slopedSpotlightReceiverDepth > 0.0F &&
            slopedSpotlightReceiverDepth < 1.0F,
        "Sloped spotlight receiver depth should be inside the clip range."
    );

    const Katz::Math::Vector3 slopedReceiverNormal{
        -0.8660254F, 0.0F, 0.5F
    };

    Katz::Math::Vector3 spotlightDirectionToLight{};
    REQUIRE(
        Katz::Math::TryNormalize(
            spotlightPosition - slopedSpotlightReceiverPosition,
            spotlightDirectionToLight
        ),
        "Sloped spotlight direction should be normalizable."
    );

    const float spotlightNormalLightDot =
        Katz::Math::Dot(
            slopedReceiverNormal,
            spotlightDirectionToLight
        );

    REQUIRE(
        spotlightNormalLightDot > 0.0F &&
            spotlightNormalLightDot < 1.0F,
        "Sloped spotlight receiver should have a positive, non-maximum light-facing dot product."
    );

    const float spotlightConeCosine = Katz::Math::Dot(
        spotlightDirection,
        spotlightDirectionToLight * -1.0F
    );
    const float spotlightInnerCosine = std::cos(spotlightInnerAngle);
    const float slopedSpotlightDistance = Katz::Math::Length(
        spotlightPosition - slopedSpotlightReceiverPosition
    );

    REQUIRE(
        spotlightConeCosine > spotlightInnerCosine,
        "Sloped spotlight receiver should be inside the fully-lit inner cone."
    );

    REQUIRE(
        slopedSpotlightDistance < spotlightRange * 0.80F,
        "Sloped spotlight receiver should be outside the range-fade region."
    );

    const float spotlightBiasCandidate =
        0.0012F * (1.0F - spotlightNormalLightDot);
    const float expectedSlopedSpotlightBias =
        spotlightBiasCandidate > minimumSpotlightBias
            ? spotlightBiasCandidate
            : minimumSpotlightBias;

    REQUIRE(
        minimumSpotlightBias < slopedSpotlightDepthOffset &&
            slopedSpotlightDepthOffset < expectedSlopedSpotlightBias &&
            expectedSlopedSpotlightBias < excessiveSpotlightDepthOffset,
        "Spotlight depth offsets should bracket the angle-dependent bias."
    );

    const unsigned int expectedSlopedSpotlightBrightness =
        static_cast<unsigned int>(
            spotlightNormalLightDot * 255.0F + 0.5F
        );
    const std::array<unsigned int, 4U> expectedSlopedSpotlightPixel{
        expectedSlopedSpotlightBrightness,
        expectedSlopedSpotlightBrightness,
        expectedSlopedSpotlightBrightness,
        255U
    };

    REQUIRE_OPERATION(
        clearSpotlightShadowAtDepth(1.0F),
        "Sloped spotlight baseline depth map should initialize."
    );

    REQUIRE_OPERATION(
        renderProductionScene(false, true),
        "Sloped spotlight baseline should render."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            expectedSlopedSpotlightPixel,
            18U,
            "Unshadowed sloped spotlight receiver"
        ),
        "Sloped spotlight receiver should produce its expected diffuse brightness."
    );

    // This offset exceeds the minimum bias but remains below the
    // slope-adjusted bias, so the receiver should remain illuminated.
    REQUIRE_OPERATION(
        clearSpotlightShadowAtDepth(
            slopedSpotlightReceiverDepth - slopedSpotlightDepthOffset
        ),
        "Sloped spotlight bias-threshold fixture should initialize."
    );

    REQUIRE_OPERATION(
        renderProductionScene(false, true),
        "Sloped spotlight receiver should render with the bias-threshold map."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            expectedSlopedSpotlightPixel,
            18U,
            "Angle-dependent spotlight bias on sloped receiver"
        ),
        "Angle-dependent spotlight bias should keep the sloped receiver illuminated."
    );

    // A discrepancy larger than the angle-dependent bias must still shadow.
    REQUIRE_OPERATION(
        clearSpotlightShadowAtDepth(
            slopedSpotlightReceiverDepth - excessiveSpotlightDepthOffset
        ),
        "Large sloped spotlight depth-offset fixture should initialize."
    );

    REQUIRE_OPERATION(
        renderProductionScene(false, true),
        "Sloped spotlight receiver should render with the larger depth offset."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {0U, 0U, 0U, 255U},
            5U,
            "Sloped spotlight receiver beyond angle-dependent bias"
        ),
        "A depth discrepancy larger than the spotlight angle-dependent bias should remain shadowed."
    );

    std::cout
        << "[PASS] Spotlight angle-dependent bias protects sloped receivers.\n";

    // Extend spotlight bias coverage across four receiver angles.
    constexpr float multiAngleMinimumSpotlightBias = 0.00025F;

    const float multiAngleSpotlightNdcY =
        (2.0F * (static_cast<float>(sceneCenterY) + 0.5F) /
            static_cast<float>(TargetHeight)) - 1.0F;

    for (const SlopedBiasAngleCase& angleCase : slopedBiasAngleCases)
    {
        REQUIRE_OPERATION(
            updateSlopedReceiverAngle(angleCase.radians),
            "Spotlight multi-angle geometry should update."
        );

        const float slope = std::tan(angleCase.radians);
        const Katz::Math::Vector3 receiverPosition{
            sceneCenterNdcX,
            multiAngleSpotlightNdcY,
            0.5F + slope * sceneCenterNdcX
        };

        const Katz::Math::Vector4 receiverClip =
            spotlightCamera->GetViewProjectionMatrix().Transform({
                receiverPosition.x,
                receiverPosition.y,
                receiverPosition.z,
                1.0F
            });

        REQUIRE(
            std::isfinite(receiverClip.w) &&
                receiverClip.w > 0.0001F,
            "Spotlight multi-angle receiver should be in front of its camera."
        );

        const float receiverDepth =
            receiverClip.z / receiverClip.w;

        REQUIRE(
            std::isfinite(receiverDepth) &&
                receiverDepth > 0.0F &&
                receiverDepth < 1.0F,
            "Spotlight multi-angle receiver depth should be inside the clip range."
        );

        const Katz::Math::Vector3 receiverNormal{
            -std::sin(angleCase.radians),
            0.0F,
            std::cos(angleCase.radians)
        };

        Katz::Math::Vector3 directionToLight{};
        REQUIRE(
            Katz::Math::TryNormalize(
                spotlightPosition - receiverPosition,
                directionToLight
            ),
            "Spotlight multi-angle light direction should be normalizable."
        );

        const float normalLightDot =
            Katz::Math::Dot(receiverNormal, directionToLight);

        REQUIRE(
            normalLightDot > 0.0F && normalLightDot < 1.0F,
            "Spotlight multi-angle receiver should face its light."
        );

        const float coneCosine = Katz::Math::Dot(
            spotlightDirection,
            directionToLight * -1.0F
        );
        const float innerConeCosine = std::cos(spotlightInnerAngle);
        const float receiverDistance =
            Katz::Math::Length(spotlightPosition - receiverPosition);

        REQUIRE(
            coneCosine > innerConeCosine,
            "Spotlight multi-angle receiver should remain inside the inner cone."
        );
        REQUIRE(
            receiverDistance < spotlightRange * 0.80F,
            "Spotlight multi-angle receiver should remain outside the range-fade region."
        );

        const float biasCandidate =
            0.0012F * (1.0F - normalLightDot);
        const float expectedBias =
            biasCandidate > multiAngleMinimumSpotlightBias
                ? biasCandidate
                : multiAngleMinimumSpotlightBias;

        const float belowBiasOffset = expectedBias * 0.75F;
        const float aboveBiasOffset = expectedBias * 1.25F;

        REQUIRE(
            std::isfinite(expectedBias) &&
                receiverDepth > aboveBiasOffset,
            "Spotlight multi-angle bias offsets should be valid."
        );

        const unsigned int expectedBrightness =
            static_cast<unsigned int>(
                normalLightDot * 255.0F + 0.5F
            );
        const std::array<unsigned int, 4U> expectedPixel{
            expectedBrightness,
            expectedBrightness,
            expectedBrightness,
            255U
        };

        REQUIRE_OPERATION(
            clearSpotlightShadowAtDepth(1.0F),
            "Spotlight multi-angle baseline depth should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Spotlight multi-angle baseline should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                expectedPixel,
                18U,
                "Spotlight multi-angle unshadowed receiver at " +
                    std::string(angleCase.label)
            ),
            "Spotlight multi-angle baseline brightness should match its normal."
        );

        REQUIRE_OPERATION(
            clearSpotlightShadowAtDepth(
                receiverDepth - belowBiasOffset
            ),
            "Spotlight multi-angle below-bias depth should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Spotlight multi-angle below-bias receiver should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                expectedPixel,
                18U,
                "Spotlight receiver below bias at " +
                    std::string(angleCase.label)
            ),
            "Spotlight bias should preserve receivers below its threshold."
        );

        REQUIRE_OPERATION(
            clearSpotlightShadowAtDepth(
                receiverDepth - aboveBiasOffset
            ),
            "Spotlight multi-angle above-bias depth should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Spotlight multi-angle above-bias receiver should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {0U, 0U, 0U, 255U},
                5U,
                "Spotlight receiver above bias at " +
                    std::string(angleCase.label)
            ),
            "Spotlight bias should preserve shadows above its threshold."
        );

        std::cout
            << "[PASS] Spotlight bias threshold at "
            << angleCase.label << ".\n";
    }

    REQUIRE_OPERATION(
        updateSlopedReceiverAngle(baselineSlopedAngleRadians),
        "Spotlight receiver should return to the 60-degree baseline."
    );

    // A small real caster sits halfway between the light and receiver.
    // Reducing its scale leaves a nearby receiver pixel outside its shadow.
    Katz::Math::Transform3D spotlightCasterTransform{};
    spotlightCasterTransform.position = {0.0F, 0.0F, 1.25F};
    spotlightCasterTransform.rotation =
        spotlightCameraDesc.transform.rotation;
    spotlightCasterTransform.scale = {0.10F, 0.10F, 0.10F};

    Katz::Render::ObjectUniformData spotlightCasterObjectData{};
    spotlightCasterObjectData.model =
        spotlightCasterTransform.GetMatrix().Data();

    Katz::Render::CameraUniformData spotlightCasterCameraData{};
    REQUIRE_OPERATION(
        Katz::Render::BuildCameraUniformData(
            *spotlightCamera,
            spotlightCasterCameraData,
            error
        ),
        "Spotlight depth camera uniforms should be generated."
    );

    const auto renderSpotlightShadowCaster = [&]() -> bool
    {
        if (!device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&spotlightCasterCameraData, 1U}),
                error
            ) ||
            !device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{&spotlightCasterObjectData, 1U}),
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
            device.BindRenderTarget(depthTargets[9U], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(shadowCasterBuffer.handle, 0U, error) &&
            device.Draw(6U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    // Render the same sloped triangle into the spotlight depth map
    // using the production spotlight camera and depth-only pipeline.
    const auto renderSlopedSpotlightShadowCaster = [&]() -> bool
    {
        Katz::Render::CameraUniformData casterCameraData{};
        if (!Katz::Render::BuildCameraUniformData(
                *spotlightCamera,
                casterCameraData,
                error
            ))
        {
            return false;
        }

        if (!device.WriteBuffer(
                sceneCameraBuffer.handle,
                0U,
                std::as_bytes(std::span{&casterCameraData, 1U}),
                error
            ) ||
            !device.WriteBuffer(
                sceneObjectBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneObjectData, 1U}),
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
            device.BindRenderTarget(depthTargets[9U], error) &&
            device.SetViewport(mapViewport, error) &&
            device.SetScissor(mapScissor, error) &&
            device.ClearColor({0.0F, 0.0F, 0.0F, 1.0F}, error) &&
            device.ClearDepth(1.0F, error) &&
            device.BindGraphicsPipeline(shadowCasterPipeline.handle, error) &&
            device.BindDescriptorSet(0U, sceneCameraSet.handle, error) &&
            device.BindDescriptorSet(1U, sceneObjectSet.handle, error) &&
            device.BindVertexBuffer(
                slopedShadowCasterBuffer.handle,
                0U,
                error
            ) &&
            device.Draw(3U, 1U, 0U, 0U, error);

        if (!drawOk)
        {
            std::string abortError;
            device.AbortFrame(abortError);
            return false;
        }

        return device.EndFrame(error);
    };

    // Measure real spotlight self-shadowing with identical sloped caster
    // and receiver geometry through the production pipelines.
    REQUIRE_OPERATION(
        renderSlopedSpotlightShadowCaster(),
        "Production spotlight depth pipeline should render the sloped caster."
    );

    REQUIRE_OPERATION(
        renderProductionScene(false, true),
        "Production scene should render the matching sloped spotlight receiver."
    );

    // At this projection scale, the two farther PCF columns remain lit
    // while the nearer column is shadowed: 75% weighted visibility.
    constexpr float expectedSlopedSpotlightPcfVisibility = 0.75F;
    const unsigned int expectedSlopedSpotlightSelfShadowBrightness =
        static_cast<unsigned int>(
            spotlightNormalLightDot *
            expectedSlopedSpotlightPcfVisibility *
            255.0F + 0.5F
        );

    REQUIRE(
        expectedSlopedSpotlightSelfShadowBrightness >= 95U &&
            expectedSlopedSpotlightSelfShadowBrightness <= 98U,
        "Sloped spotlight self-shadow brightness should match the weighted PCF calculation."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {
                expectedSlopedSpotlightSelfShadowBrightness,
                expectedSlopedSpotlightSelfShadowBrightness,
                expectedSlopedSpotlightSelfShadowBrightness,
                255U
            },
            16U,
            "Real sloped spotlight caster and receiver self-shadow profile"
        ),
        "Matching sloped spotlight geometry should produce the expected partial PCF self-shadow profile."
    );

    const SlopedSelfShadowProfile spotlightProfile =
        measureSlopedSelfShadowProfile("Spotlight");

    REQUIRE(
        spotlightProfile.fullyShadowed == 0U,
        "Interior spotlight slope samples should not be fully shadowed."
    );
    REQUIRE(
        spotlightProfile.minimum >= 80U &&
            spotlightProfile.minimum <= 105U,
        "Spotlight sloped self-shadow minimum should remain in the measured partial-shadow range."
    );
    REQUIRE(
        spotlightProfile.maximum >= 110U &&
            spotlightProfile.maximum <= 135U,
        "Spotlight sloped self-shadow maximum should retain substantially illuminated samples."
    );
    REQUIRE(
        spotlightProfile.maximum - spotlightProfile.minimum >= 20U,
        "Spotlight sloped self-shadow profile should expose measurable spatial variation."
    );
    REQUIRE(
        spotlightProfile.average >= 90.0F &&
            spotlightProfile.average <= 110.0F,
        "Spotlight sloped self-shadow average should remain within the measured PCF range."
    );

    std::cout
        << "[PASS] Real sloped spotlight caster produces "
        << expectedSlopedSpotlightSelfShadowBrightness
        << "/255 self-shadow PCF brightness.\n";

    REQUIRE_OPERATION(
        renderSpotlightShadowCaster(),
        "Production depth-only pipeline should render the spotlight caster."
    );

    REQUIRE_OPERATION(
        renderProductionScene(),
        "Scene should render using the generated spotlight caster depth."
    );

    REQUIRE(
        checkPixel(
            sceneCenterX,
            sceneCenterY,
            {0U, 0U, 0U, 255U},
            8U,
            "Receiver behind spotlight caster"
        ),
        "A real spotlight caster should shadow the center receiver."
    );

    REQUIRE(
        checkPixel(
            76U,
            sceneCenterY,
            {190U, 190U, 190U, 255U},
            55U,
            "Receiver inside spotlight cone but outside caster shadow"
        ),
        "Receiver outside the caster projection but inside the cone should remain lit."
    );

    REQUIRE(
        checkPixel(
            84U,
            sceneCenterY,
            {0U, 0U, 0U, 255U},
            8U,
            "Receiver outside spotlight cone"
        ),
        "Receiver outside the spotlight cone should receive no spotlight illumination."
    );

    std::cout
        << "[PASS] Spotlight caster, lit receiver, and cone cutoff pixels match expectations.\n";


    // Exercise the production shadow pipelines with real depth textures at
    // increasing resolutions. Preserve the original 64x64 debug-map fixtures.
    constexpr std::array<std::uint32_t, 3U> shadowMapResolutions{
        512U, 1024U, 2048U
    };

    const std::uint32_t maximumShadowMapResolution =
        device.GetMaximumShadowMapResolution();

    std::cout
        << "[INFO] Vulkan maximum shadow-map resolution: "
        << maximumShadowMapResolution
        << static_cast<char>(10);

    for (const std::uint32_t resolution : shadowMapResolutions)
    {
        if (resolution > maximumShadowMapResolution)
        {
            std::cout
                << "[SKIP] " << resolution << "x" << resolution
                << " exceeds the Vulkan device limit."
                << static_cast<char>(10);
            continue;
        }

        REQUIRE_OPERATION(
            replaceShadowMap(6U, 0U, resolution),
            "Directional shadow map should resize for the resolution test."
        );
        // All six point faces must share one resolution because the
        // production shader derives their shared PCF texel size from +X.
        for (std::size_t pointFace = 0U; pointFace < 6U; ++pointFace)
        {
            REQUIRE_OPERATION(
                replaceShadowMap(
                    pointFace,
                    static_cast<std::uint32_t>(pointFace + 1U),
                    resolution
                ),
                "Every point shadow face should resize consistently."
            );
        }
        REQUIRE_OPERATION(
            replaceShadowMap(9U, 8U, resolution),
            "Spotlight shadow map should resize for the resolution test."
        );
        REQUIRE_OPERATION(
            updateSlopedReceiverAngle(baselineSlopedAngleRadians),
            "Resolution test should use matching 60-degree geometry."
        );

        std::cout
            << "[INFO] Testing production shadow maps at "
            << resolution << "x" << resolution
            << static_cast<char>(10);

        // Render every replacement map before sampling any of them.
        // The scene shader references all shadow descriptors, so all three
        // replacement depth images must reach read-only layout first.

        // Directional-only lighting and caster.
        sceneLightingData.lighting.lightDirection = {
            0.0F, 0.0F, 1.0F, 0.0F
        };
        sceneLightingData.lighting.lightColorIntensity = {
            1.0F, 1.0F, 1.0F, 1.0F
        };
        sceneLightingData.lighting.surfaceResponse = {
            0.0F, 1.0F, 0.0F, 0.0F
        };

        REQUIRE_OPERATION(
            device.WriteBuffer(
                uniformBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneLightingData, 1U}),
                error
            ) &&
            device.WriteBuffer(
                sceneShadowBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneShadowData, 1U}),
                error
            ),
            "Directional resolution-test uniforms should upload."
        );

        REQUIRE_OPERATION(
            renderSlopedShadowCaster(),
            "Directional caster should render at the selected resolution."
        );

        // Clear the five unused point faces so their replacement depth
        // images also transition into read-only layout before scene sampling.
        for (std::size_t pointFace = 0U; pointFace < 5U; ++pointFace)
        {
            REQUIRE_OPERATION(
                clearPointShadowFaceAtDepth(pointFace, 1.0F),
                "Unused point shadow faces should be initialized at this resolution."
            );
        }

        // Render the actual caster into the production -Z face.
        REQUIRE_OPERATION(
            configurePointLightForFace(5U),
            "Point-light resolution-test uniforms should upload."
        );
        REQUIRE_OPERATION(
            renderSlopedPointShadowCasterFace(5U),
            "Point -Z caster should render at the selected resolution."
        );

        // Spotlight caster. The caster pass itself uses the spotlight camera.
        sceneLightingData.lighting.lightColorIntensity = {
            0.0F, 0.0F, 0.0F, 0.0F
        };
        sceneLightingData.lighting.surfaceResponse = {
            0.0F, 1.0F, 0.0F, 1.0F
        };

        REQUIRE_OPERATION(
            device.WriteBuffer(
                uniformBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneLightingData, 1U}),
                error
            ) &&
            device.WriteBuffer(
                sceneShadowBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneShadowData, 1U}),
                error
            ),
            "Spotlight resolution-test uniforms should upload."
        );

        REQUIRE_OPERATION(
            renderSlopedSpotlightShadowCaster(),
            "Spotlight caster should render at the selected resolution."
        );

        // All three replacement depth maps have now completed their render
        // passes and are in DEPTH_STENCIL_READ_ONLY_OPTIMAL. Measure receivers.

        // Directional-only receiver.
        sceneLightingData.lighting.lightDirection = {
            0.0F, 0.0F, 1.0F, 0.0F
        };
        sceneLightingData.lighting.lightColorIntensity = {
            1.0F, 1.0F, 1.0F, 1.0F
        };
        sceneLightingData.lighting.surfaceResponse = {
            0.0F, 1.0F, 0.0F, 0.0F
        };

        REQUIRE_OPERATION(
            device.WriteBuffer(
                uniformBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneLightingData, 1U}),
                error
            ) &&
            device.WriteBuffer(
                sceneShadowBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneShadowData, 1U}),
                error
            ),
            "Directional receiver uniforms should upload."
        );

        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Directional receiver should render at the selected resolution."
        );

        const SlopedSelfShadowProfile directionalResolutionProfile =
            measureSlopedSelfShadowProfile("Directional resolution");
        static_cast<void>(directionalResolutionProfile);

        // Point-light-only receiver. Reapply point-light uniforms after the
        // spotlight setup above.
        REQUIRE_OPERATION(
            configurePointLightForFace(5U),
            "Point-light receiver uniforms should upload."
        );

        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Point -Z receiver should render at the selected resolution."
        );

        const SlopedSelfShadowProfile pointResolutionProfile =
            measureSlopedSelfShadowProfile("Point-light resolution");
        static_cast<void>(pointResolutionProfile);

        // Spotlight-only receiver.
        sceneLightingData.lighting.lightColorIntensity = {
            0.0F, 0.0F, 0.0F, 0.0F
        };
        sceneLightingData.lighting.surfaceResponse = {
            0.0F, 1.0F, 0.0F, 1.0F
        };

        REQUIRE_OPERATION(
            device.WriteBuffer(
                uniformBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneLightingData, 1U}),
                error
            ) &&
            device.WriteBuffer(
                sceneShadowBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneShadowData, 1U}),
                error
            ),
            "Spotlight receiver uniforms should upload."
        );

        REQUIRE_OPERATION(
            renderProductionScene(false, true),
            "Spotlight receiver should render at the selected resolution."
        );

        const SlopedSelfShadowProfile spotlightResolutionProfile =
            measureSlopedSelfShadowProfile("Spotlight resolution");
        static_cast<void>(spotlightResolutionProfile);

        // Verify bias thresholds independently of the sloped PCF profiles.
        // The flat receiver is at world depth 0.5 with a +Z normal. A
        // 0.0001 discrepancy must remain lit; 0.0005 must remain shadowed.

        constexpr float resolutionBelowBiasOffset = 0.0001F;
        constexpr float resolutionAboveBiasOffset = 0.0005F;

        // Directional: identity light projection gives receiver depth 0.5
        // and the +Z receiver normal selects the 0.0002 minimum bias.
        sceneLightingData.lighting.lightDirection = {
            0.0F, 0.0F, 1.0F, 0.0F
        };
        sceneLightingData.lighting.lightColorIntensity = {
            1.0F, 1.0F, 1.0F, 1.0F
        };
        sceneLightingData.lighting.surfaceResponse = {
            0.0F, 1.0F, 0.0F, 0.0F
        };

        REQUIRE_OPERATION(
            device.WriteBuffer(
                uniformBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneLightingData, 1U}),
                error
            ) &&
            device.WriteBuffer(
                sceneShadowBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneShadowData, 1U}),
                error
            ),
            "Directional resolution-bias uniforms should upload."
        );

        REQUIRE_OPERATION(
            clearCascadeZero(0.5F - resolutionBelowBiasOffset),
            "Directional below-bias resolution fixture should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(),
            "Directional below-bias resolution receiver should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {255U, 255U, 255U, 255U},
                5U,
                "Directional below-bias resolution " +
                    std::to_string(resolution)
            ),
            "Directional bias should preserve the receiver at every tested resolution."
        );

        REQUIRE_OPERATION(
            clearCascadeZero(0.5F - resolutionAboveBiasOffset),
            "Directional above-bias resolution fixture should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(),
            "Directional above-bias resolution receiver should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {0U, 0U, 0U, 255U},
                5U,
                "Directional above-bias resolution " +
                    std::to_string(resolution)
            ),
            "Directional bias should retain real shadows at every tested resolution."
        );

        // Point: derive receiver depth from the production -Z face camera.
        REQUIRE_OPERATION(
            configurePointLightForFace(5U),
            "Point-light resolution-bias uniforms should upload."
        );
        REQUIRE(
            pointShadowCameras[5U].has_value(),
            "Point -Z resolution-bias camera should exist."
        );

        const Katz::Math::Vector4 pointResolutionReceiverClip =
            pointShadowCameras[5U]->GetViewProjectionMatrix().Transform({
                0.0F, 0.0F, 0.5F, 1.0F
            });

        REQUIRE(
            std::isfinite(pointResolutionReceiverClip.w) &&
                pointResolutionReceiverClip.w > 0.0001F,
            "Point resolution-bias receiver should be in front of its camera."
        );

        const float pointResolutionReceiverDepth =
            pointResolutionReceiverClip.z / pointResolutionReceiverClip.w;

        REQUIRE(
            std::isfinite(pointResolutionReceiverDepth) &&
                pointResolutionReceiverDepth > 0.0F &&
                pointResolutionReceiverDepth < 1.0F,
            "Point resolution-bias receiver depth should be inside the clip range."
        );

        REQUIRE_OPERATION(
            clearPointShadowFaceAtDepth(
                5U,
                pointResolutionReceiverDepth - resolutionBelowBiasOffset
            ),
            "Point below-bias resolution fixture should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(),
            "Point below-bias resolution receiver should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {255U, 255U, 255U, 255U},
                5U,
                "Point below-bias resolution " +
                    std::to_string(resolution)
            ),
            "Point bias should preserve the receiver at every tested resolution."
        );

        REQUIRE_OPERATION(
            clearPointShadowFaceAtDepth(
                5U,
                pointResolutionReceiverDepth - resolutionAboveBiasOffset
            ),
            "Point above-bias resolution fixture should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(),
            "Point above-bias resolution receiver should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {0U, 0U, 0U, 255U},
                5U,
                "Point above-bias resolution " +
                    std::to_string(resolution)
            ),
            "Point bias should retain real shadows at every tested resolution."
        );

        // Spotlight: derive receiver depth from its production camera.
        sceneLightingData.lighting.lightColorIntensity = {
            0.0F, 0.0F, 0.0F, 0.0F
        };
        sceneLightingData.lighting.surfaceResponse = {
            0.0F, 1.0F, 0.0F, 1.0F
        };

        REQUIRE_OPERATION(
            device.WriteBuffer(
                uniformBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneLightingData, 1U}),
                error
            ) &&
            device.WriteBuffer(
                sceneShadowBuffer.handle,
                0U,
                std::as_bytes(std::span{&sceneShadowData, 1U}),
                error
            ),
            "Spotlight resolution-bias uniforms should upload."
        );

        const Katz::Math::Vector4 spotlightResolutionReceiverClip =
            spotlightCamera->GetViewProjectionMatrix().Transform({
                0.0F, 0.0F, 0.5F, 1.0F
            });

        REQUIRE(
            std::isfinite(spotlightResolutionReceiverClip.w) &&
                spotlightResolutionReceiverClip.w > 0.0001F,
            "Spotlight resolution-bias receiver should be in front of its camera."
        );

        const float spotlightResolutionReceiverDepth =
            spotlightResolutionReceiverClip.z /
                spotlightResolutionReceiverClip.w;

        REQUIRE(
            std::isfinite(spotlightResolutionReceiverDepth) &&
                spotlightResolutionReceiverDepth > 0.0F &&
                spotlightResolutionReceiverDepth < 1.0F,
            "Spotlight resolution-bias receiver depth should be inside the clip range."
        );

        REQUIRE_OPERATION(
            clearSpotlightShadowAtDepth(
                spotlightResolutionReceiverDepth - resolutionBelowBiasOffset
            ),
            "Spotlight below-bias resolution fixture should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(),
            "Spotlight below-bias resolution receiver should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {255U, 255U, 255U, 255U},
                5U,
                "Spotlight below-bias resolution " +
                    std::to_string(resolution)
            ),
            "Spotlight bias should preserve the receiver at every tested resolution."
        );

        REQUIRE_OPERATION(
            clearSpotlightShadowAtDepth(
                spotlightResolutionReceiverDepth - resolutionAboveBiasOffset
            ),
            "Spotlight above-bias resolution fixture should initialize."
        );
        REQUIRE_OPERATION(
            renderProductionScene(),
            "Spotlight above-bias resolution receiver should render."
        );
        REQUIRE(
            checkPixel(
                sceneCenterX,
                sceneCenterY,
                {0U, 0U, 0U, 255U},
                5U,
                "Spotlight above-bias resolution " +
                    std::to_string(resolution)
            ),
            "Spotlight bias should retain real shadows at every tested resolution."
        );

        std::cout
            << "[PASS] Directional, point, and spotlight bias thresholds at "
            << resolution << "x" << resolution
            << static_cast<char>(10);
    }

    std::cout << "Katz.Render.VulkanShadowDebug: PASS\n";

    return EXIT_SUCCESS;
}
