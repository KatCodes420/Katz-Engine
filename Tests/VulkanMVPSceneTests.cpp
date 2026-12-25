#include <Katz/Math/Camera.hpp>
#include <Katz/Math/CameraController.hpp>
#include <Katz/Render/FrameRenderer.hpp>
#include <Katz/Render/Material.hpp>
#include <Katz/Render/Mesh.hpp>
#include <Katz/Render/Renderable.hpp>
#include <Katz/Render/Scene.hpp>
#include <Katz/Render/VulkanRenderDevice.hpp>

#include <algorithm>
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

    struct SceneVertex final
    {
        float x;
        float y;
        float z;
        float r;
        float g;
        float b;
    };

    // Both meshes use the same local triangle geometry.
    // The per-vertex colors identify each object in the pixel test.
    constexpr std::array<SceneVertex, 6U> vertices{{
        {-0.80F, -0.70F, 0.0F, 1.0F, 0.0F, 0.0F},
        { 0.80F, -0.70F, 0.0F, 1.0F, 0.0F, 0.0F},
        { 0.00F,  0.80F, 0.0F, 1.0F, 0.0F, 0.0F},

        {-0.80F, -0.70F, 0.0F, 0.0F, 1.0F, 0.0F},
        { 0.80F, -0.70F, 0.0F, 0.0F, 1.0F, 0.0F},
        { 0.00F,  0.80F, 0.0F, 0.0F, 1.0F, 0.0F}
    }};

    std::string error;

    VulkanRenderDevice device;

    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = "Katz Vulkan MVP Scene Tests";
    deviceDesc.maximumBufferBytes = 8192U;
    deviceDesc.maximumGraphicsPipelineCount = 4U;
    deviceDesc.maximumRenderTargetCount = 4U;

    KATZ_REQUIRE_OPERATION(
        device.Initialize(deviceDesc, error),
        "Vulkan render device initialization should succeed."
    );

    // Load the MVP shaders.
    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADER_DIR
    };

    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    KATZ_REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "mvp_scene.vert.spv",
            vertexSpirv,
            error
        ),
        "MVP vertex SPIR-V should load."
    );

    KATZ_REQUIRE_OPERATION(
        LoadSpirv(
            shaderDirectory / "mvp_scene.frag.spv",
            fragmentSpirv,
            error
        ),
        "MVP fragment SPIR-V should load."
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
        "MVP vertex shader creation should succeed."
    );

    KATZ_REQUIRE_CREATED(
        fragmentShader,
        "MVP fragment shader creation should succeed."
    );

    // Create one shared vertex buffer containing two mesh ranges.
    BufferDesc vertexBufferDesc{};
    vertexBufferDesc.sizeBytes = sizeof(vertices);
    vertexBufferDesc.usage = BufferUsage::Vertex;

    const BufferCreateResult vertexBuffer = device.CreateBuffer(
        vertexBufferDesc,
        std::as_bytes(std::span{vertices})
    );

    KATZ_REQUIRE_CREATED(
        vertexBuffer,
        "MVP vertex buffer creation should succeed."
    );

    // Camera uniform buffer.
    BufferDesc cameraBufferDesc{};
    cameraBufferDesc.sizeBytes = sizeof(CameraUniformData);
    cameraBufferDesc.usage = BufferUsage::Uniform;
    cameraBufferDesc.dynamic = true;

    const BufferCreateResult cameraBuffer =
        device.CreateBuffer(cameraBufferDesc);

    KATZ_REQUIRE_CREATED(
        cameraBuffer,
        "Camera uniform buffer creation should succeed."
    );

    // Independent object/model uniform buffers.
    BufferDesc objectBufferDesc{};
    objectBufferDesc.sizeBytes = sizeof(ObjectUniformData);
    objectBufferDesc.usage = BufferUsage::Uniform;
    objectBufferDesc.dynamic = true;

    const BufferCreateResult objectBufferA =
        device.CreateBuffer(objectBufferDesc);

    const BufferCreateResult objectBufferB =
        device.CreateBuffer(objectBufferDesc);

    KATZ_REQUIRE_CREATED(
        objectBufferA,
        "First object uniform buffer creation should succeed."
    );

    KATZ_REQUIRE_CREATED(
        objectBufferB,
        "Second object uniform buffer creation should succeed."
    );

    // Create offscreen color and depth attachments.
    TextureDesc colorTextureDesc{};
    colorTextureDesc.width = targetWidth;
    colorTextureDesc.height = targetHeight;
    colorTextureDesc.format = TextureFormat::RGBA8_UNorm;

    const TextureCreateResult colorTexture =
        device.CreateTexture(colorTextureDesc);

    KATZ_REQUIRE_CREATED(
        colorTexture,
        "MVP color texture creation should succeed."
    );

    TextureDesc depthTextureDesc{};
    depthTextureDesc.width = targetWidth;
    depthTextureDesc.height = targetHeight;
    depthTextureDesc.format = TextureFormat::Depth32_Float;

    const TextureCreateResult depthTexture =
        device.CreateTexture(depthTextureDesc);

    KATZ_REQUIRE_CREATED(
        depthTexture,
        "MVP depth texture creation should succeed."
    );

    RenderTargetDesc renderTargetDesc{};
    renderTargetDesc.colorAttachment = colorTexture.handle;
    renderTargetDesc.depthAttachment = depthTexture.handle;

    const RenderTargetCreateResult renderTarget =
        device.CreateRenderTarget(renderTargetDesc);

    KATZ_REQUIRE_CREATED(
        renderTarget,
        "MVP color/depth render target creation should succeed."
    );

    // Camera and object descriptor bindings.
    DescriptorSetLayoutDesc uniformLayoutDesc{};
    uniformLayoutDesc.bindings = {
        {
            0U,
            DescriptorResourceType::UniformBuffer,
            ShaderStageFlags::Vertex,
            1U
        }
    };

    const DescriptorSetLayoutCreateResult uniformLayout =
        device.CreateDescriptorSetLayout(uniformLayoutDesc);

    KATZ_REQUIRE_CREATED(
        uniformLayout,
        "MVP uniform descriptor layout creation should succeed."
    );

    const DescriptorSetCreateResult cameraSet =
        device.CreateDescriptorSet(uniformLayout.handle);

    const DescriptorSetCreateResult objectSetA =
        device.CreateDescriptorSet(uniformLayout.handle);

    const DescriptorSetCreateResult objectSetB =
        device.CreateDescriptorSet(uniformLayout.handle);

    KATZ_REQUIRE_CREATED(
        cameraSet,
        "Camera descriptor set creation should succeed."
    );

    KATZ_REQUIRE_CREATED(
        objectSetA,
        "First object descriptor set creation should succeed."
    );

    KATZ_REQUIRE_CREATED(
        objectSetB,
        "Second object descriptor set creation should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            cameraSet.handle,
            0U,
            0U,
            cameraBuffer.handle,
            0U,
            sizeof(CameraUniformData),
            error
        ),
        "Camera uniform descriptor write should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            objectSetA.handle,
            0U,
            0U,
            objectBufferA.handle,
            0U,
            sizeof(ObjectUniformData),
            error
        ),
        "First object uniform descriptor write should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.WriteDescriptorBuffer(
            objectSetB.handle,
            0U,
            0U,
            objectBufferB.handle,
            0U,
            sizeof(ObjectUniformData),
            error
        ),
        "Second object uniform descriptor write should succeed."
    );

    if (!Check(
        device.IsDescriptorSetComplete(cameraSet.handle) &&
        device.IsDescriptorSetComplete(objectSetA.handle) &&
        device.IsDescriptorSetComplete(objectSetB.handle),
        "Camera and object descriptor sets should be complete."
    ))
    {
        return EXIT_FAILURE;
    }

    // Set 0 contains camera data; set 1 contains per-object model data.
    GraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = vertexShader.handle;
    pipelineDesc.fragmentShader = fragmentShader.handle;
    pipelineDesc.topology = PrimitiveTopology::TriangleList;

    pipelineDesc.vertexInput.strideBytes = sizeof(SceneVertex);
    pipelineDesc.vertexInput.attributes = {
        {
            0U,
            VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(
                offsetof(SceneVertex, x)
            )
        },
        {
            1U,
            VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(
                offsetof(SceneVertex, r)
            )
        }
    };

    pipelineDesc.rasterization.polygonMode = PolygonMode::Fill;
    pipelineDesc.rasterization.cullMode = CullMode::None;

    pipelineDesc.depthState.testEnable = true;
    pipelineDesc.depthState.writeEnable = true;
    pipelineDesc.depthState.compareOperation = CompareOperation::Less;

    pipelineDesc.colorBlend.enabled = false;

    pipelineDesc.descriptorSetLayouts = {
        uniformLayout.handle,
        uniformLayout.handle
    };

    const GraphicsPipelineCreateResult pipeline =
        device.CreateGraphicsPipeline(pipelineDesc);

    KATZ_REQUIRE_CREATED(
        pipeline,
        "MVP graphics pipeline creation should succeed."
    );

    // Materials share the camera set and pipeline, but use different
    // object descriptor sets.
    MaterialDesc materialDescA{};
    materialDescA.pipeline = pipeline.handle;
    materialDescA.descriptorSets = {
        cameraSet.handle,
        objectSetA.handle
    };

    const auto materialA = Material::Create(
        device,
        materialDescA,
        error
    );

    if (!Check(
        materialA.has_value(),
        "First MVP material creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    MaterialDesc materialDescB{};
    materialDescB.pipeline = pipeline.handle;
    materialDescB.descriptorSets = {
        cameraSet.handle,
        objectSetB.handle
    };

    const auto materialB = Material::Create(
        device,
        materialDescB,
        error
    );

    if (!Check(
        materialB.has_value(),
        "Second MVP material creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Both meshes refer to different ranges of the same vertex buffer.
    MeshDesc meshDescA{};
    meshDescA.vertexBuffer = vertexBuffer.handle;
    meshDescA.vertexCount = 3U;
    meshDescA.vertexStrideBytes = sizeof(SceneVertex);

    const auto meshA = Mesh::Create(device, meshDescA, error);

    if (!Check(
        meshA.has_value(),
        "First MVP mesh creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    MeshDesc meshDescB = meshDescA;
    meshDescB.vertexBufferOffset = 3U * sizeof(SceneVertex);

    const auto meshB = Mesh::Create(device, meshDescB, error);

    if (!Check(
        meshB.has_value(),
        "Second MVP mesh creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Object A: closer to the camera and positioned to the left.
    Katz::Math::Transform3D transformA{};
    transformA.position = {-1.25F, 0.0F, -5.0F};

    RenderableDesc renderableDescA{};
    renderableDescA.mesh = *meshA;
    renderableDescA.material = *materialA;
    renderableDescA.transform = transformA;
    renderableDescA.objectUniformBuffer = objectBufferA.handle;

    auto renderableA = Renderable::Create(
        device,
        renderableDescA,
        error
    );

    if (!Check(
        renderableA.has_value() && renderableA->IsValid(),
        "First MVP renderable creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Object B: farther away, positioned to the right, and slightly larger
    // in local space. Perspective should still project it smaller.
    Katz::Math::Transform3D transformB{};
    transformB.position = {1.25F, 0.0F, -7.0F};
    transformB.scale = {1.1F, 1.1F, 1.0F};

    RenderableDesc renderableDescB{};
    renderableDescB.mesh = *meshB;
    renderableDescB.material = *materialB;
    renderableDescB.transform = transformB;
    renderableDescB.objectUniformBuffer = objectBufferB.handle;

    auto renderableB = Renderable::Create(
        device,
        renderableDescB,
        error
    );

    if (!Check(
        renderableB.has_value() && renderableB->IsValid(),
        "Second MVP renderable creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Submit both objects to a scene. The renderables remain alive while
    // the non-owning scene queue executes them.
    Scene scene(device);

    KATZ_REQUIRE_OPERATION(
        scene.Submit(*renderableA, error),
        "Scene should accept the first MVP renderable."
    );

    KATZ_REQUIRE_OPERATION(
        scene.Submit(*renderableB, error),
        "Scene should accept the second MVP renderable."
    );

    if (!Check(
        scene.Size() == 2U,
        "Scene should contain both independently transformed objects."
    ))
    {
        return EXIT_FAILURE;
    }

    // Create a perspective camera at the origin looking down -Z.
    Katz::Math::CameraDesc cameraDesc{};
    cameraDesc.projectionType =
        Katz::Math::CameraProjectionType::Perspective;
    cameraDesc.verticalFovRadians = 1.0471975512F;
    cameraDesc.aspectRatio =
        static_cast<float>(targetWidth) /
        static_cast<float>(targetHeight);
    cameraDesc.nearPlane = 0.1F;
    cameraDesc.farPlane = 100.0F;

    auto camera = Katz::Math::Camera::Create(
        cameraDesc,
        error
    );

    if (!Check(
        camera.has_value() && camera->IsValid(),
        "Perspective camera creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // FrameRenderer uploads the camera UBO and executes the scene.
    const auto frameRenderer = FrameRenderer::Create(
        device,
        cameraBuffer.handle,
        0U,
        error
    );

    if (!Check(
        frameRenderer.has_value() && frameRenderer->IsValid(),
        "MVP frame renderer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    FrameRenderDesc frameDesc{};
    frameDesc.renderTarget = renderTarget.handle;

    frameDesc.viewport = {
        0.0F,
        0.0F,
        static_cast<float>(targetWidth),
        static_cast<float>(targetHeight),
        0.0F,
        1.0F
    };

    frameDesc.scissor = {
        0, 0, targetWidth, targetHeight
    };

    frameDesc.colorClearValue = {
        0.02F, 0.03F, 0.04F, 1.0F
    };

    frameDesc.clearColorEnabled = true;
    frameDesc.clearDepthEnabled = true;
    frameDesc.depthClearValue = 1.0F;

    KATZ_REQUIRE_OPERATION(
        frameRenderer->Render(
            scene,
            *camera,
            frameDesc,
            error
        ),
        "Perspective camera scene rendering should succeed."
    );

    // Read back actual pixels from the Vulkan color attachment.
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
        "MVP color texture readback should succeed."
    );

    std::size_t redPixelCount = 0U;
    std::size_t greenPixelCount = 0U;

    std::uint32_t redMinX = targetWidth;
    std::uint32_t redMaxX = 0U;
    std::uint32_t greenMinX = targetWidth;
    std::uint32_t greenMaxX = 0U;

    std::uint64_t redSumX = 0U;
    std::uint64_t greenSumX = 0U;

    const auto channel = [&](std::size_t offset, std::size_t component)
    {
        return std::to_integer<unsigned int>(
            renderedPixels[offset + component]
        );
    };

    for (std::uint32_t y = 0U; y < targetHeight; ++y)
    {
        for (std::uint32_t x = 0U; x < targetWidth; ++x)
        {
            const std::size_t offset =
                (
                    static_cast<std::size_t>(y) *
                    static_cast<std::size_t>(targetWidth) +
                    static_cast<std::size_t>(x)
                ) * 4U;

            const unsigned int r = channel(offset, 0U);
            const unsigned int g = channel(offset, 1U);
            const unsigned int b = channel(offset, 2U);
            const unsigned int a = channel(offset, 3U);

            if (r >= 245U && g <= 10U && b <= 10U && a >= 245U)
            {
                ++redPixelCount;
                redMinX = std::min(redMinX, x);
                redMaxX = std::max(redMaxX, x);
                redSumX += x;
            }

            if (g >= 245U && r <= 10U && b <= 10U && a >= 245U)
            {
                ++greenPixelCount;
                greenMinX = std::min(greenMinX, x);
                greenMaxX = std::max(greenMaxX, x);
                greenSumX += x;
            }
        }
    }

    if (!Check(
        redPixelCount >= 20U,
        "The nearer red object should produce visible pixels."
    ))
    {
        std::cerr << "Red pixel count: " << redPixelCount << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        greenPixelCount >= 10U,
        "The farther green object should produce visible pixels."
    ))
    {
        std::cerr << "Green pixel count: " << greenPixelCount << '\n';
        return EXIT_FAILURE;
    }

    const float redCenterX =
        static_cast<float>(redSumX) /
        static_cast<float>(redPixelCount);

    const float greenCenterX =
        static_cast<float>(greenSumX) /
        static_cast<float>(greenPixelCount);

    if (!Check(
        redMaxX < targetWidth / 2U &&
        greenMinX >= targetWidth / 2U &&
        redCenterX < greenCenterX,
        "Model transforms should project the objects to distinct left/right screen positions."
    ))
    {
        std::cerr
            << "Red bounds: [" << redMinX << ", " << redMaxX
            << "], center=" << redCenterX << '\n'
            << "Green bounds: [" << greenMinX << ", " << greenMaxX
            << "], center=" << greenCenterX << '\n';

        return EXIT_FAILURE;
    }

    if (!Check(
        greenPixelCount < redPixelCount,
        "Farther geometry should project smaller through the perspective camera."
    ))
    {
        std::cerr
            << "Red pixels: " << redPixelCount
            << ", green pixels: " << greenPixelCount << '\n';

        return EXIT_FAILURE;
    }

    // The upper-left corner is outside both projected triangles.
    const std::size_t cornerOffset = 0U;

    const bool clearPixel =
        channel(cornerOffset, 0U) >= 4U &&
        channel(cornerOffset, 0U) <= 6U &&
        channel(cornerOffset, 1U) >= 7U &&
        channel(cornerOffset, 1U) <= 9U &&
        channel(cornerOffset, 2U) >= 9U &&
        channel(cornerOffset, 2U) <= 11U &&
        channel(cornerOffset, 3U) >= 253U;

    if (!Check(
        clearPixel,
        "Pixel outside the projected objects should retain the clear color."
    ))
    {
        return EXIT_FAILURE;
    }

    const RenderFrameStats stats = device.GetLastFrameStats();

    if (!Check(
        stats.drawCallCount == 2U &&
        stats.clearCallCount == 2U,
        "MVP scene frame should contain two draws and color/depth clears."
    ))
    {
        std::cerr
            << "draws=" << stats.drawCallCount
            << ", clears=" << stats.clearCallCount << '\n';

        return EXIT_FAILURE;
    }


    // Re-scan the current readback to measure object positions in later frames.
    struct PixelSummary final
    {
        std::size_t count{0U};
        std::uint32_t minX{0U};
        std::uint32_t maxX{0U};
        std::uint64_t sumX{0U};

        [[nodiscard]] float CenterX() const noexcept
        {
            return count == 0U
                ? 0.0F
                : static_cast<float>(sumX) /
                    static_cast<float>(count);
        }
    };

    const auto summarizeColor = [&](bool findRed)
    {
        PixelSummary summary{};
        summary.minX = targetWidth;

        for (std::uint32_t y = 0U; y < targetHeight; ++y)
        {
            for (std::uint32_t x = 0U; x < targetWidth; ++x)
            {
                const std::size_t offset =
                    (
                        static_cast<std::size_t>(y) *
                        static_cast<std::size_t>(targetWidth) +
                        static_cast<std::size_t>(x)
                    ) * 4U;

                const unsigned int r = channel(offset, 0U);
                const unsigned int g = channel(offset, 1U);
                const unsigned int b = channel(offset, 2U);
                const unsigned int a = channel(offset, 3U);

                const bool matches = findRed
                    ? (r >= 245U && g <= 10U && b <= 10U && a >= 245U)
                    : (g >= 245U && r <= 10U && b <= 10U && a >= 245U);

                if (matches)
                {
                    ++summary.count;
                    summary.minX = std::min(summary.minX, x);
                    summary.maxX = std::max(summary.maxX, x);
                    summary.sumX += static_cast<std::uint64_t>(x);
                }
            }
        }

        return summary;
    };

    // Frame two: move the camera right by half a world unit.
    // Both objects should consequently shift left in screen space.
    const Katz::Math::CameraController cameraController{};
    Katz::Math::CameraControllerInput cameraInput{};
    cameraInput.movement.x = 1.0F;

    KATZ_REQUIRE_OPERATION(
        cameraController.Update(
            *camera,
            cameraInput,
            0.1F,
            error
        ),
        "Camera controller should update the MVP camera."
    );

    KATZ_REQUIRE_OPERATION(
        frameRenderer->Render(
            scene,
            *camera,
            frameDesc,
            error
        ),
        "MVP scene should render after camera movement."
    );

    KATZ_REQUIRE_OPERATION(
        device.ReadTexture(
            colorTexture.handle,
            std::span<std::byte>(renderedPixels),
            error
        ),
        "Camera-moved MVP frame readback should succeed."
    );

    const PixelSummary cameraRed = summarizeColor(true);
    const PixelSummary cameraGreen = summarizeColor(false);

    if (!Check(
        cameraRed.count >= 20U &&
        cameraGreen.count >= 10U &&
        cameraRed.CenterX() < redCenterX - 2.0F &&
        cameraGreen.CenterX() < greenCenterX - 2.0F,
        "Moving the camera right should shift both objects left on screen."
    ))
    {
        std::cerr
            << "Initial centers: red=" << redCenterX
            << ", green=" << greenCenterX << '\n'
            << "Camera-moved centers: red=" << cameraRed.CenterX()
            << ", green=" << cameraGreen.CenterX() << '\n';

        return EXIT_FAILURE;
    }

    // Frame three: move only the red renderable to the right.
    // The scene queue must observe the updated original Renderable.
    Katz::Math::Transform3D movedTransformA = transformA;
    movedTransformA.position.x += 0.5F;

    KATZ_REQUIRE_OPERATION(
        renderableA->SetTransform(movedTransformA, error),
        "The first MVP renderable transform should be updateable."
    );

    KATZ_REQUIRE_OPERATION(
        frameRenderer->Render(
            scene,
            *camera,
            frameDesc,
            error
        ),
        "MVP scene should render after an object transform update."
    );

    KATZ_REQUIRE_OPERATION(
        device.ReadTexture(
            colorTexture.handle,
            std::span<std::byte>(renderedPixels),
            error
        ),
        "Object-moved MVP frame readback should succeed."
    );

    const PixelSummary objectRed = summarizeColor(true);
    const PixelSummary objectGreen = summarizeColor(false);

    if (!Check(
        objectRed.count >= 20U &&
        objectGreen.count >= 10U &&
        objectRed.CenterX() > cameraRed.CenterX() + 3.0F &&
        objectGreen.CenterX() > cameraGreen.CenterX() - 1.0F &&
        objectGreen.CenterX() < cameraGreen.CenterX() + 1.0F,
        "Updating one renderable should move only that object's screen position."
    ))
    {
        std::cerr
            << "Camera-moved centers: red=" << cameraRed.CenterX()
            << ", green=" << cameraGreen.CenterX() << '\n'
            << "Object-moved centers: red=" << objectRed.CenterX()
            << ", green=" << objectGreen.CenterX() << '\n';

        return EXIT_FAILURE;
    }

    const RenderFrameStats updatedFrameStats = device.GetLastFrameStats();

    if (!Check(
        updatedFrameStats.drawCallCount == 2U &&
        updatedFrameStats.clearCallCount == 2U,
        "Updated MVP scene frame should still contain two draws and two clears."
    ))
    {
        std::cerr
            << "draws=" << updatedFrameStats.drawCallCount
            << ", clears=" << updatedFrameStats.clearCallCount << '\n';

        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Vulkan MVP scene rendered three frames with live camera/object updates.\n"
        << "       Red pixels: " << redPixelCount
        << ", center X: " << redCenterX << '\n'
        << "       Green pixels: " << greenPixelCount
        << ", initial center X: " << greenCenterX << '\n'
        << "       After camera move: red X=" << cameraRed.CenterX()
        << ", green X=" << cameraGreen.CenterX() << '\n'
        << "       After object move: red X=" << objectRed.CenterX()
        << ", green X=" << objectGreen.CenterX() << '\n';

    // Release non-owning scene references before their resources.
    scene.Clear();

    KATZ_REQUIRE_OPERATION(
        device.DestroyRenderTarget(renderTarget.handle, error),
        "MVP render target destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyGraphicsPipeline(pipeline.handle, error),
        "MVP graphics pipeline destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyDescriptorSet(objectSetB.handle, error),
        "Second object descriptor set destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyDescriptorSet(objectSetA.handle, error),
        "First object descriptor set destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyDescriptorSet(cameraSet.handle, error),
        "Camera descriptor set destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyDescriptorSetLayout(uniformLayout.handle, error),
        "MVP descriptor layout destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyTexture(depthTexture.handle, error),
        "MVP depth texture destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyTexture(colorTexture.handle, error),
        "MVP color texture destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(objectBufferB.handle, error),
        "Second object uniform buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(objectBufferA.handle, error),
        "First object uniform buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(cameraBuffer.handle, error),
        "Camera uniform buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyBuffer(vertexBuffer.handle, error),
        "MVP vertex buffer destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyShader(fragmentShader.handle, error),
        "MVP fragment shader destruction should succeed."
    );

    KATZ_REQUIRE_OPERATION(
        device.DestroyShader(vertexShader.handle, error),
        "MVP vertex shader destruction should succeed."
    );

    return EXIT_SUCCESS;
}
