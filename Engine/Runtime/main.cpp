#include <Katz/Core/Clock.hpp>
#include <Katz/Core/Engine.hpp>
#include <Katz/Core/Log.hpp>
#include <Katz/Core/Version.hpp>

#include <Katz/Math/Camera.hpp>
#include <Katz/Math/Quaternion.hpp>

#include <Katz/Platform/Directories.hpp>
#include <Katz/Platform/SystemInfo.hpp>
#include <Katz/Platform/Window.hpp>

#if defined(KATZ_RUNTIME_HAS_VULKAN)
#include <Katz/Render/FrameRenderer.hpp>
#include <Katz/Render/Material.hpp>
#include <Katz/Render/Mesh.hpp>
#include <Katz/Render/Renderable.hpp>
#include <Katz/Render/RenderUniforms.hpp>
#include <Katz/Render/Scene.hpp>
#include <Katz/Render/VulkanRenderDevice.hpp>
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#if defined(KATZ_RUNTIME_HAS_VULKAN)

namespace
{
    struct RuntimeVertex final
    {
        float x;
        float y;
        float z;
        float r;
        float g;
        float b;
    };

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
            byteCount % static_cast<std::streamsize>(
                sizeof(std::uint32_t)
            ) != 0)
        {
            error = "SPIR-V file has an invalid size: " + path.string();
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
            error = "Failed to read SPIR-V file: " + path.string();
            return false;
        }

        return true;
    }

    std::vector<RuntimeVertex> BuildCubeVertices()
    {
        using Katz::Math::Vector3;

        std::vector<RuntimeVertex> vertices;
        vertices.reserve(36U);

        const auto appendFace =
            [&vertices](
                const std::array<Vector3, 4U>& corners,
                const std::array<float, 3U>& color
            )
            {
                constexpr std::array<std::size_t, 6U> indices{
                    0U, 1U, 2U,
                    2U, 3U, 0U
                };

                for (std::size_t index : indices)
                {
                    const Vector3& position = corners[index];

                    vertices.push_back({
                        position.x,
                        position.y,
                        position.z,
                        color[0],
                        color[1],
                        color[2]
                    });
                }
            };

        // Front: red.
        appendFace(
            {{
                {-1.0F, -1.0F,  1.0F},
                { 1.0F, -1.0F,  1.0F},
                { 1.0F,  1.0F,  1.0F},
                {-1.0F,  1.0F,  1.0F}
            }},
            {1.0F, 0.20F, 0.20F}
        );

        // Back: green.
        appendFace(
            {{
                { 1.0F, -1.0F, -1.0F},
                {-1.0F, -1.0F, -1.0F},
                {-1.0F,  1.0F, -1.0F},
                { 1.0F,  1.0F, -1.0F}
            }},
            {0.20F, 1.0F, 0.25F}
        );

        // Left: blue.
        appendFace(
            {{
                {-1.0F, -1.0F, -1.0F},
                {-1.0F, -1.0F,  1.0F},
                {-1.0F,  1.0F,  1.0F},
                {-1.0F,  1.0F, -1.0F}
            }},
            {0.20F, 0.45F, 1.0F}
        );

        // Right: yellow.
        appendFace(
            {{
                { 1.0F, -1.0F,  1.0F},
                { 1.0F, -1.0F, -1.0F},
                { 1.0F,  1.0F, -1.0F},
                { 1.0F,  1.0F,  1.0F}
            }},
            {1.0F, 0.75F, 0.15F}
        );

        // Top: purple.
        appendFace(
            {{
                {-1.0F,  1.0F,  1.0F},
                { 1.0F,  1.0F,  1.0F},
                { 1.0F,  1.0F, -1.0F},
                {-1.0F,  1.0F, -1.0F}
            }},
            {0.85F, 0.25F, 1.0F}
        );

        // Bottom: cyan.
        appendFace(
            {{
                {-1.0F, -1.0F, -1.0F},
                { 1.0F, -1.0F, -1.0F},
                { 1.0F, -1.0F,  1.0F},
                {-1.0F, -1.0F,  1.0F}
            }},
            {0.15F, 0.90F, 0.90F}
        );

        return vertices;
    }
}

#endif

int main()
{
    using namespace Katz;

    const Core::Version version = Core::kEngineVersion;

    Core::LogInfo("Starting Katz Engine.");

    Core::LogInfo(
        "Version: "
        + std::to_string(version.major) + "."
        + std::to_string(version.minor) + "."
        + std::to_string(version.patch)
    );

    Core::EngineConfig config;
    config.applicationName = "Katz Engine";
    config.minimumLogLevel = Core::LogLevel::Debug;

    Core::Engine engine;

    if (!engine.Initialize(config))
    {
        Core::LogCritical("Engine initialization failed.");
        return EXIT_FAILURE;
    }

    const Platform::SystemInfo system = Platform::GetSystemInfo();

    Core::LogInfo(
        "Operating system: "
        + std::string(
            Platform::GetOperatingSystemName(system.operatingSystem)
        )
    );

    Core::LogInfo(
        "Architecture: "
        + std::string(
            Platform::GetArchitectureName(system.architecture)
        )
    );

    Core::LogInfo(
        "Logical processors: "
        + std::to_string(system.logicalCpuCount)
    );

    Core::LogInfo(
        "Pointer size: "
        + std::to_string(system.pointerSizeBytes * 8U)
        + " bits"
    );

    Core::LogInfo(
        "Endianness: "
        + std::string(
            Platform::GetEndiannessName(system.endianness)
        )
    );

    const auto directories =
        Platform::GetPlatformDirectories(config.applicationName);

    Core::LogInfo(
        "Configuration directory: " + directories.config.string()
    );

    Core::LogInfo(
        "Data directory: " + directories.data.string()
    );

    Core::LogInfo(
        "Cache directory: " + directories.cache.string()
    );

    Core::Clock startupClock;

    Core::LogDebug("Katz Engine platform foundation initialized.");

    Core::LogDebug(
        "Startup elapsed time: "
        + std::to_string(startupClock.ElapsedMilliseconds())
        + " ms"
    );

#if !defined(KATZ_RUNTIME_HAS_VULKAN)

    Core::LogCritical(
        "The interactive runtime requires KATZ_ENABLE_VULKAN=ON."
    );

    engine.Shutdown();
    return EXIT_FAILURE;

#else

    Platform::WindowDesc windowDesc{};
    windowDesc.title = "Katz Engine - Rotating 3D Cube";
    windowDesc.width = 1280U;
    windowDesc.height = 720U;
    windowDesc.resizable = true;
    windowDesc.visible = true;

    std::string error;
    auto window = Platform::Window::Create(windowDesc, error);

    if (!window.has_value())
    {
        Core::LogError("Window creation failed: " + error);
        engine.Shutdown();
        return EXIT_FAILURE;
    }

    Render::VulkanRenderDevice renderDevice;

    Render::RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = config.applicationName;

    if (!renderDevice.InitializeForWindow(
        deviceDesc,
        *window,
        error
    ))
    {
        Core::LogError(
            "Windowed Vulkan renderer initialization failed: " + error
        );

        renderDevice.Shutdown();
        window.reset();
        engine.Shutdown();
        return EXIT_FAILURE;
    }

    // One cleanup path ensures the renderer is destroyed before the
    // window it borrows, including when a setup operation fails.
    const auto setupFailure =
        [&](const std::string& message) -> int
        {
            Core::LogError(message);
            renderDevice.Shutdown();
            window.reset();
            engine.Shutdown();
            return EXIT_FAILURE;
        };

    Core::LogInfo("Windowed Vulkan renderer initialized.");

    // Load the runtime-owned compiled shaders.
    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    const std::filesystem::path shaderDirectory{
        KATZ_RUNTIME_SHADER_DIR
    };

    if (!LoadSpirv(
        shaderDirectory / "scene.vert.spv",
        vertexSpirv,
        error
    ))
    {
        return setupFailure(error);
    }

    if (!LoadSpirv(
        shaderDirectory / "scene.frag.spv",
        fragmentSpirv,
        error
    ))
    {
        return setupFailure(error);
    }

    Render::ShaderDesc vertexShaderDesc{};
    vertexShaderDesc.stage = Render::ShaderStage::Vertex;

    Render::ShaderDesc fragmentShaderDesc{};
    fragmentShaderDesc.stage = Render::ShaderStage::Fragment;

    const Render::ShaderCreateResult vertexShader =
        renderDevice.CreateShader(
            vertexShaderDesc,
            std::as_bytes(std::span{vertexSpirv})
        );

    if (!vertexShader.Succeeded())
    {
        return setupFailure(
            "Runtime vertex shader creation failed: " + vertexShader.error
        );
    }

    const Render::ShaderCreateResult fragmentShader =
        renderDevice.CreateShader(
            fragmentShaderDesc,
            std::as_bytes(std::span{fragmentSpirv})
        );

    if (!fragmentShader.Succeeded())
    {
        return setupFailure(
            "Runtime fragment shader creation failed: " + fragmentShader.error
        );
    }

    // Create the colored cube vertex buffer.
    const std::vector<RuntimeVertex> cubeVertices = BuildCubeVertices();

    if (cubeVertices.size() != 36U)
    {
        return setupFailure("Cube geometry generation produced an invalid vertex count.");
    }

    Render::BufferDesc vertexBufferDesc{};
    vertexBufferDesc.sizeBytes =
        static_cast<std::uint64_t>(
            cubeVertices.size() * sizeof(RuntimeVertex)
        );
    vertexBufferDesc.usage = Render::BufferUsage::Vertex;

    const Render::BufferCreateResult vertexBuffer =
        renderDevice.CreateBuffer(
            vertexBufferDesc,
            std::as_bytes(std::span{cubeVertices})
        );

    if (!vertexBuffer.Succeeded())
    {
        return setupFailure(
            "Cube vertex buffer creation failed: " + vertexBuffer.error
        );
    }

    // Camera uniform buffer.
    Render::BufferDesc cameraBufferDesc{};
    cameraBufferDesc.sizeBytes = sizeof(Render::CameraUniformData);
    cameraBufferDesc.usage = Render::BufferUsage::Uniform;
    cameraBufferDesc.dynamic = true;

    const Render::BufferCreateResult cameraBuffer =
        renderDevice.CreateBuffer(cameraBufferDesc);

    if (!cameraBuffer.Succeeded())
    {
        return setupFailure(
            "Camera uniform buffer creation failed: " + cameraBuffer.error
        );
    }

    // Per-object model uniform buffer.
    Render::BufferDesc objectBufferDesc{};
    objectBufferDesc.sizeBytes = sizeof(Render::ObjectUniformData);
    objectBufferDesc.usage = Render::BufferUsage::Uniform;
    objectBufferDesc.dynamic = true;

    const Render::BufferCreateResult objectBuffer =
        renderDevice.CreateBuffer(objectBufferDesc);

    if (!objectBuffer.Succeeded())
    {
        return setupFailure(
            "Object uniform buffer creation failed: " + objectBuffer.error
        );
    }

    // Shared layout: one uniform buffer visible to the vertex stage.
    Render::DescriptorSetLayoutDesc uniformLayoutDesc{};
    uniformLayoutDesc.bindings = {
        {
            0U,
            Render::DescriptorResourceType::UniformBuffer,
            Render::ShaderStageFlags::Vertex,
            1U
        }
    };

    const Render::DescriptorSetLayoutCreateResult uniformLayout =
        renderDevice.CreateDescriptorSetLayout(uniformLayoutDesc);

    if (!uniformLayout.Succeeded())
    {
        return setupFailure(
            "Uniform descriptor layout creation failed: " +
            uniformLayout.error
        );
    }

    const Render::DescriptorSetCreateResult cameraSet =
        renderDevice.CreateDescriptorSet(uniformLayout.handle);

    if (!cameraSet.Succeeded())
    {
        return setupFailure(
            "Camera descriptor set creation failed: " + cameraSet.error
        );
    }

    const Render::DescriptorSetCreateResult objectSet =
        renderDevice.CreateDescriptorSet(uniformLayout.handle);

    if (!objectSet.Succeeded())
    {
        return setupFailure(
            "Object descriptor set creation failed: " + objectSet.error
        );
    }

    if (!renderDevice.WriteDescriptorBuffer(
        cameraSet.handle,
        0U,
        0U,
        cameraBuffer.handle,
        0U,
        sizeof(Render::CameraUniformData),
        error
    ))
    {
        return setupFailure("Camera descriptor write failed: " + error);
    }

    if (!renderDevice.WriteDescriptorBuffer(
        objectSet.handle,
        0U,
        0U,
        objectBuffer.handle,
        0U,
        sizeof(Render::ObjectUniformData),
        error
    ))
    {
        return setupFailure("Object descriptor write failed: " + error);
    }

    if (!renderDevice.IsDescriptorSetComplete(cameraSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(objectSet.handle))
    {
        return setupFailure(
            "Cube camera or object descriptor set is incomplete."
        );
    }

    // Configure the pipeline to match the runtime MVP shaders.
    Render::GraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = vertexShader.handle;
    pipelineDesc.fragmentShader = fragmentShader.handle;
    pipelineDesc.topology = Render::PrimitiveTopology::TriangleList;

    pipelineDesc.vertexInput.strideBytes = sizeof(RuntimeVertex);
    pipelineDesc.vertexInput.attributes = {
        {
            0U,
            Render::VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(
                offsetof(RuntimeVertex, x)
            )
        },
        {
            1U,
            Render::VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(
                offsetof(RuntimeVertex, r)
            )
        }
    };

    pipelineDesc.rasterization.polygonMode = Render::PolygonMode::Fill;
    pipelineDesc.rasterization.cullMode = Render::CullMode::None;

    pipelineDesc.depthState.testEnable = true;
    pipelineDesc.depthState.writeEnable = true;
    pipelineDesc.depthState.compareOperation = Render::CompareOperation::Less;

    pipelineDesc.colorBlend.enabled = false;

    pipelineDesc.descriptorSetLayouts = {
        uniformLayout.handle,
        uniformLayout.handle
    };

    const Render::GraphicsPipelineCreateResult pipeline =
        renderDevice.CreateGraphicsPipeline(pipelineDesc);

    if (!pipeline.Succeeded())
    {
        return setupFailure(
            "Cube graphics pipeline creation failed: " + pipeline.error
        );
    }

    // A material binds the shared camera set and the cube's model set.
    Render::MaterialDesc materialDesc{};
    materialDesc.pipeline = pipeline.handle;
    materialDesc.descriptorSets = {
        cameraSet.handle,
        objectSet.handle
    };

    auto material = Render::Material::Create(
        renderDevice,
        materialDesc,
        error
    );

    if (!material.has_value())
    {
        return setupFailure("Cube material creation failed: " + error);
    }

    Render::MeshDesc meshDesc{};
    meshDesc.vertexBuffer = vertexBuffer.handle;
    meshDesc.vertexCount =
        static_cast<std::uint32_t>(cubeVertices.size());
    meshDesc.vertexStrideBytes = sizeof(RuntimeVertex);

    auto mesh = Render::Mesh::Create(
        renderDevice,
        meshDesc,
        error
    );

    if (!mesh.has_value())
    {
        return setupFailure("Cube mesh creation failed: " + error);
    }

    // Place the cube five units down the camera's -Z viewing direction.
    Math::Transform3D cubeTransform{};
    cubeTransform.position = {0.0F, 0.0F, -5.0F};

    Render::RenderableDesc renderableDesc{};
    renderableDesc.mesh = *mesh;
    renderableDesc.material = *material;
    renderableDesc.transform = cubeTransform;
    renderableDesc.objectUniformBuffer = objectBuffer.handle;

    auto cube = Render::Renderable::Create(
        renderDevice,
        renderableDesc,
        error
    );

    if (!cube.has_value())
    {
        return setupFailure("Cube renderable creation failed: " + error);
    }

    // Submit the cube to the normal scene/render-queue system.
    Render::Scene scene(renderDevice);

    if (!scene.Submit(*cube, error))
    {
        return setupFailure("Submitting cube to the scene failed: " + error);
    }

    // Create a perspective camera looking down -Z.
    Math::CameraDesc cameraDesc{};
    cameraDesc.projectionType =
        Math::CameraProjectionType::Perspective;
    cameraDesc.verticalFovRadians = 1.0471975512F;
    cameraDesc.aspectRatio = 16.0F / 9.0F;
    cameraDesc.nearPlane = 0.1F;
    cameraDesc.farPlane = 100.0F;

    auto camera = Math::Camera::Create(cameraDesc, error);

    if (!camera.has_value())
    {
        return setupFailure("Perspective camera creation failed: " + error);
    }

    auto frameRenderer = Render::FrameRenderer::Create(
        renderDevice,
        cameraBuffer.handle,
        0U,
        error
    );

    if (!frameRenderer.has_value() || !frameRenderer->IsValid())
    {
        return setupFailure("Frame renderer creation failed: " + error);
    }

    // Select the backbuffer after acquisition and derive its current
    // viewport, scissor, and camera aspect ratio automatically.
    Render::FrameRenderDesc frameDesc{};
    frameDesc.useCurrentBackbuffer = true;
    frameDesc.clearColorEnabled = true;
    frameDesc.clearDepthEnabled = true;
    frameDesc.depthClearValue = 1.0F;
    frameDesc.colorClearValue = {
        0.025F, 0.035F, 0.065F, 1.0F
    };

    Core::LogInfo("3D cube scene initialized.");
    Core::LogInfo("Press Escape or close the window to exit.");

    Core::Clock frameClock;
    double elapsedSeconds = 0.0;
    std::uint64_t presentedFrames = 0U;
    int exitCode = EXIT_SUCCESS;

    while (!window->ShouldClose())
    {
        Platform::Window::PollEvents();

        if (window->IsKeyDown(Platform::KeyCode::Escape))
        {
            window->RequestClose();
            continue;
        }

        if (window->ShouldClose())
        {
            break;
        }

        // Clamp large time steps after window suspension/restoration.
        const double deltaSeconds =
            std::clamp(frameClock.Tick(), 0.0, 0.1);

        elapsedSeconds += deltaSeconds;

        // Rotate around all three axes for a continuous 3D motion.
        cubeTransform.rotation = Math::Quaternion::FromEulerRadians({
            static_cast<float>(elapsedSeconds * 0.55),
            static_cast<float>(elapsedSeconds * 0.85),
            static_cast<float>(elapsedSeconds * 0.25)
        });

        if (!cube->SetTransform(cubeTransform, error))
        {
            Core::LogError("Updating cube transform failed: " + error);
            exitCode = EXIT_FAILURE;
            break;
        }

        if (!frameRenderer->Render(
            scene,
            *camera,
            frameDesc,
            error
        ))
        {
            if (renderDevice.IsFrameSuspended())
            {
                Platform::Window::WaitEventsTimeout(0.05);
                continue;
            }

            Core::LogError("Rendering the 3D scene failed: " + error);
            exitCode = EXIT_FAILURE;
            break;
        }

        ++presentedFrames;
    }

    // The device borrows the window, so destroy it first.
    renderDevice.Shutdown();
    window.reset();

    Core::LogInfo(
        "Runtime stopped after presenting "
        + std::to_string(presentedFrames)
        + " frames."
    );

    engine.Shutdown();

    return exitCode;

#endif
}
