#include <Katz/Core/Clock.hpp>
#include <Katz/Core/Engine.hpp>
#include <Katz/Core/Log.hpp>
#include <Katz/Core/Version.hpp>

#include <Katz/Math/Camera.hpp>
#include <Katz/Math/CameraController.hpp>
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
        float nx;
        float ny;
        float nz;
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
                const std::array<float, 3U>& color,
                const Vector3& normal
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
                        color[2],
                        normal.x,
                        normal.y,
                        normal.z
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
            {1.0F, 0.20F, 0.20F},
            {0.0F, 0.0F, 1.0F}
        );

        // Back: green.
        appendFace(
            {{
                { 1.0F, -1.0F, -1.0F},
                {-1.0F, -1.0F, -1.0F},
                {-1.0F,  1.0F, -1.0F},
                { 1.0F,  1.0F, -1.0F}
            }},
            {0.20F, 1.0F, 0.25F},
            {0.0F, 0.0F, -1.0F}
        );

        // Left: blue.
        appendFace(
            {{
                {-1.0F, -1.0F, -1.0F},
                {-1.0F, -1.0F,  1.0F},
                {-1.0F,  1.0F,  1.0F},
                {-1.0F,  1.0F, -1.0F}
            }},
            {0.20F, 0.45F, 1.0F},
            {-1.0F, 0.0F, 0.0F}
        );

        // Right: yellow.
        appendFace(
            {{
                { 1.0F, -1.0F,  1.0F},
                { 1.0F, -1.0F, -1.0F},
                { 1.0F,  1.0F, -1.0F},
                { 1.0F,  1.0F,  1.0F}
            }},
            {1.0F, 0.75F, 0.15F},
            {1.0F, 0.0F, 0.0F}
        );

        // Top: purple.
        appendFace(
            {{
                {-1.0F,  1.0F,  1.0F},
                { 1.0F,  1.0F,  1.0F},
                { 1.0F,  1.0F, -1.0F},
                {-1.0F,  1.0F, -1.0F}
            }},
            {0.85F, 0.25F, 1.0F},
            {0.0F, 1.0F, 0.0F}
        );

        // Bottom: cyan.
        appendFace(
            {{
                {-1.0F, -1.0F, -1.0F},
                { 1.0F, -1.0F, -1.0F},
                { 1.0F, -1.0F,  1.0F},
                {-1.0F, -1.0F,  1.0F}
            }},
            {0.15F, 0.90F, 0.90F},
            {0.0F, -1.0F, 0.0F}
        );

        return vertices;
    }


    std::vector<RuntimeVertex> BuildEnvironmentVertices()
    {
        using Katz::Math::Vector3;

        std::vector<RuntimeVertex> vertices;
        vertices.reserve(1200U);

        const auto appendFace =
            [&vertices](
                const std::array<Vector3, 4U>& corners,
                const std::array<float, 3U>& color,
                const Vector3& normal
            )
            {
                constexpr std::array<std::size_t, 6U> indices{
                    0U, 1U, 2U,
                    2U, 3U, 0U
                };

                for (std::size_t index : indices)
                {
                    const Vector3& p = corners[index];

                    vertices.push_back({
                        p.x, p.y, p.z,
                        color[0], color[1], color[2],
                        normal.x, normal.y, normal.z
                    });
                }
            };

        // Axis-aligned solid box with flat-shaded faces.
        const auto appendBox =
            [&appendFace](
                const Vector3& center,
                const Vector3& half,
                const std::array<float, 3U>& color
            )
            {
                const Vector3 lo{
                    center.x - half.x,
                    center.y - half.y,
                    center.z - half.z
                };

                const Vector3 hi{
                    center.x + half.x,
                    center.y + half.y,
                    center.z + half.z
                };

                appendFace({{
                    {lo.x, lo.y, hi.z},
                    {hi.x, lo.y, hi.z},
                    {hi.x, hi.y, hi.z},
                    {lo.x, hi.y, hi.z}
                }}, color, {0.0F, 0.0F, 1.0F});

                appendFace({{
                    {hi.x, lo.y, lo.z},
                    {lo.x, lo.y, lo.z},
                    {lo.x, hi.y, lo.z},
                    {hi.x, hi.y, lo.z}
                }}, color, {0.0F, 0.0F, -1.0F});

                appendFace({{
                    {lo.x, lo.y, lo.z},
                    {lo.x, lo.y, hi.z},
                    {lo.x, hi.y, hi.z},
                    {lo.x, hi.y, lo.z}
                }}, color, {-1.0F, 0.0F, 0.0F});

                appendFace({{
                    {hi.x, lo.y, hi.z},
                    {hi.x, lo.y, lo.z},
                    {hi.x, hi.y, lo.z},
                    {hi.x, hi.y, hi.z}
                }}, color, {1.0F, 0.0F, 0.0F});

                appendFace({{
                    {lo.x, hi.y, hi.z},
                    {hi.x, hi.y, hi.z},
                    {hi.x, hi.y, lo.z},
                    {lo.x, hi.y, lo.z}
                }}, color, {0.0F, 1.0F, 0.0F});

                appendFace({{
                    {lo.x, lo.y, lo.z},
                    {hi.x, lo.y, lo.z},
                    {hi.x, lo.y, hi.z},
                    {lo.x, lo.y, hi.z}
                }}, color, {0.0F, -1.0F, 0.0F});
            };

        // Large green ground at the bottom of the level.
        appendFace({{
            {-60.0F, -1.05F, -60.0F},
            {-60.0F, -1.05F,  60.0F},
            { 60.0F, -1.05F,  60.0F},
            { 60.0F, -1.05F, -60.0F}
        }}, {0.12F, 0.38F, 0.16F}, {0.0F, 1.0F, 0.0F});

        // World-space grid: five-unit spacing.
        constexpr float gridY = -1.035F;
        constexpr float gridHalfWidth = 0.025F;
        constexpr std::array<float, 3U> gridColor{
            0.09F, 0.32F, 0.12F
        };

        for (int coordinate = -50;
             coordinate <= 50;
             coordinate += 5)
        {
            const float c = static_cast<float>(coordinate);

            appendFace({{
                {c - gridHalfWidth, gridY, -50.0F},
                {c - gridHalfWidth, gridY,  50.0F},
                {c + gridHalfWidth, gridY,  50.0F},
                {c + gridHalfWidth, gridY, -50.0F}
            }}, gridColor, {0.0F, 1.0F, 0.0F});

            appendFace({{
                {-50.0F, gridY, c - gridHalfWidth},
                {-50.0F, gridY, c + gridHalfWidth},
                { 50.0F, gridY, c + gridHalfWidth},
                { 50.0F, gridY, c - gridHalfWidth}
            }}, gridColor, {0.0F, 1.0F, 0.0F});
        }

        // Colored world axes.
        constexpr float axisY = -1.02F;
        constexpr float axisHalfWidth = 0.065F;

        appendFace({{
            {-50.0F, axisY, -axisHalfWidth},
            {-50.0F, axisY,  axisHalfWidth},
            { 50.0F, axisY,  axisHalfWidth},
            { 50.0F, axisY, -axisHalfWidth}
        }}, {0.90F, 0.20F, 0.12F}, {0.0F, 1.0F, 0.0F});

        appendFace({{
            {-axisHalfWidth, axisY, -50.0F},
            {-axisHalfWidth, axisY,  50.0F},
            { axisHalfWidth, axisY,  50.0F},
            { axisHalfWidth, axisY, -50.0F}
        }}, {0.12F, 0.35F, 0.95F}, {0.0F, 1.0F, 0.0F});

        // Cardinal orientation towers.
        appendBox(
            {0.0F, 1.55F, -18.0F},
            {0.55F, 2.60F, 0.55F},
            {0.95F, 0.16F, 0.12F}
        );

        appendBox(
            {0.0F, 1.15F, 18.0F},
            {0.70F, 2.20F, 0.70F},
            {0.10F, 0.65F, 0.95F}
        );

        appendBox(
            {18.0F, 1.35F, 0.0F},
            {0.60F, 2.40F, 0.60F},
            {1.00F, 0.75F, 0.10F}
        );

        appendBox(
            {-18.0F, 0.95F, 0.0F},
            {0.75F, 2.00F, 0.75F},
            {0.70F, 0.22F, 0.95F}
        );

        // Additional landmarks around the central cube.
        appendBox(
            {-10.0F, -0.55F, -10.0F},
            {0.80F, 0.50F, 0.80F},
            {0.95F, 0.40F, 0.10F}
        );

        appendBox(
            {10.0F, 0.0F, -10.0F},
            {0.65F, 1.05F, 0.65F},
            {0.10F, 0.85F, 0.75F}
        );

        appendBox(
            {-10.0F, 0.40F, 10.0F},
            {0.90F, 1.45F, 0.90F},
            {0.90F, 0.25F, 0.62F}
        );

        appendBox(
            {10.0F, -0.30F, 10.0F},
            {0.65F, 0.75F, 0.65F},
            {0.95F, 0.85F, 0.15F}
        );

        // Raised platforms provide additional height references.
        appendBox(
            {-5.0F, 1.00F, -8.0F},
            {1.70F, 0.15F, 1.70F},
            {0.25F, 0.42F, 0.85F}
        );

        appendBox(
            {6.0F, 1.80F, 7.0F},
            {1.50F, 0.15F, 1.50F},
            {0.85F, 0.35F, 0.12F}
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

    // Keep the rotating cube and stationary environment in separate
    // ranges of one GPU vertex buffer.
    const std::vector<RuntimeVertex> cubeVertices = BuildCubeVertices();
    const std::vector<RuntimeVertex> environmentVertices =
        BuildEnvironmentVertices();

    if (cubeVertices.size() != 36U || environmentVertices.empty())
    {
        return setupFailure("Scene geometry generation produced invalid vertex data.");
    }

    std::vector<RuntimeVertex> sceneVertices;
    sceneVertices.reserve(cubeVertices.size() + environmentVertices.size());
    sceneVertices.insert(
        sceneVertices.end(),
        cubeVertices.begin(),
        cubeVertices.end()
    );
    sceneVertices.insert(
        sceneVertices.end(),
        environmentVertices.begin(),
        environmentVertices.end()
    );

    const std::uint64_t environmentVertexByteOffset =
        static_cast<std::uint64_t>(cubeVertices.size()) *
        static_cast<std::uint64_t>(sizeof(RuntimeVertex));

    Render::BufferDesc vertexBufferDesc{};
    vertexBufferDesc.sizeBytes =
        static_cast<std::uint64_t>(
            sceneVertices.size() * sizeof(RuntimeVertex)
        );
    vertexBufferDesc.usage = Render::BufferUsage::Vertex;

    const Render::BufferCreateResult vertexBuffer =
        renderDevice.CreateBuffer(
            vertexBufferDesc,
            std::as_bytes(std::span{sceneVertices})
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

    // Static environment uses its own identity transform and uniform buffer.
    const Render::BufferCreateResult environmentObjectBuffer =
        renderDevice.CreateBuffer(objectBufferDesc);

    if (!environmentObjectBuffer.Succeeded())
    {
        return setupFailure(
            "Environment uniform buffer creation failed: " +
            environmentObjectBuffer.error
        );
    }

    // Shared layout: one uniform buffer visible to the vertex stage.
    Render::BufferDesc lightingBufferDesc{};
    lightingBufferDesc.sizeBytes = sizeof(Render::LightingUniformData);
    lightingBufferDesc.usage = Render::BufferUsage::Uniform;
    lightingBufferDesc.dynamic = true;

    const Render::BufferCreateResult lightingBuffer =
        renderDevice.CreateBuffer(lightingBufferDesc);

    if (!lightingBuffer.Succeeded())
    {
        return setupFailure(
            "Lighting uniform buffer creation failed: " + lightingBuffer.error
        );
    }

    Render::LightingSettings lightingSettings{};

    // Three colored point lights around the central test cube.
    lightingSettings.pointLightCount = 3U;

    lightingSettings.pointLights[0].position =
        {-3.0F, 2.5F, 2.0F};
    lightingSettings.pointLights[0].color =
        {1.0F, 0.28F, 0.18F};
    lightingSettings.pointLights[0].intensity = 1.2F;
    lightingSettings.pointLights[0].range = 11.0F;

    lightingSettings.pointLights[1].position =
        {3.0F, 1.8F, 1.0F};
    lightingSettings.pointLights[1].color =
        {0.18F, 0.42F, 1.0F};
    lightingSettings.pointLights[1].intensity = 1.2F;
    lightingSettings.pointLights[1].range = 11.0F;

    lightingSettings.pointLights[2].position =
        {0.0F, 3.0F, -4.0F};
    lightingSettings.pointLights[2].color =
        {1.0F, 0.72F, 0.24F};
    lightingSettings.pointLights[2].intensity = 0.9F;
    lightingSettings.pointLights[2].range = 13.0F;

    // Two spotlights: a cool overhead beam and a warm side beam.
    lightingSettings.spotLightCount = 2U;

    lightingSettings.spotLights[0].position =
        {0.0F, 6.0F, 0.0F};
    lightingSettings.spotLights[0].direction =
        {0.0F, -1.0F, 0.0F};
    lightingSettings.spotLights[0].color =
        {0.75F, 0.86F, 1.0F};
    lightingSettings.spotLights[0].intensity = 1.2F;
    lightingSettings.spotLights[0].range = 16.0F;
    lightingSettings.spotLights[0].innerConeAngleRadians = 0.18F;
    lightingSettings.spotLights[0].outerConeAngleRadians = 0.45F;
    lightingSettings.spotLights[0].attenuationConstant = 1.0F;
    lightingSettings.spotLights[0].attenuationLinear = 0.08F;
    lightingSettings.spotLights[0].attenuationQuadratic = 0.025F;

    lightingSettings.spotLights[1].position =
        {-5.0F, 4.0F, 3.0F};
    lightingSettings.spotLights[1].direction =
        {5.0F, -4.0F, -3.0F};
    lightingSettings.spotLights[1].color =
        {1.0F, 0.42F, 0.18F};
    lightingSettings.spotLights[1].intensity = 0.95F;
    lightingSettings.spotLights[1].range = 14.0F;
    lightingSettings.spotLights[1].innerConeAngleRadians = 0.16F;
    lightingSettings.spotLights[1].outerConeAngleRadians = 0.42F;
    lightingSettings.spotLights[1].attenuationConstant = 1.0F;
    lightingSettings.spotLights[1].attenuationLinear = 0.09F;
    lightingSettings.spotLights[1].attenuationQuadratic = 0.03F;

    if (!Render::WriteLightingUniformBuffer(
        renderDevice,
        lightingBuffer.handle,
        0U,
        lightingSettings,
        error
    ))
    {
        return setupFailure("Lighting uniform upload failed: " + error);
    }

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

    Render::DescriptorSetLayoutDesc lightingLayoutDesc{};
    lightingLayoutDesc.bindings = {
        {
            0U,
            Render::DescriptorResourceType::UniformBuffer,
            Render::ShaderStageFlags::Fragment,
            1U
        }
    };

    const Render::DescriptorSetLayoutCreateResult lightingLayout =
        renderDevice.CreateDescriptorSetLayout(lightingLayoutDesc);

    if (!lightingLayout.Succeeded())
    {
        return setupFailure(
            "Lighting descriptor layout creation failed: " +
            lightingLayout.error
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

    const Render::DescriptorSetCreateResult environmentObjectSet =
        renderDevice.CreateDescriptorSet(uniformLayout.handle);

    if (!environmentObjectSet.Succeeded())
    {
        return setupFailure(
            "Environment descriptor set creation failed: " +
            environmentObjectSet.error
        );
    }

    const Render::DescriptorSetCreateResult lightingSet =
        renderDevice.CreateDescriptorSet(lightingLayout.handle);

    if (!lightingSet.Succeeded())
    {
        return setupFailure(
            "Lighting descriptor set creation failed: " + lightingSet.error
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

    if (!renderDevice.WriteDescriptorBuffer(
        environmentObjectSet.handle,
        0U,
        0U,
        environmentObjectBuffer.handle,
        0U,
        sizeof(Render::ObjectUniformData),
        error
    ))
    {
        return setupFailure(
            "Environment descriptor write failed: " + error
        );
    }

    if (!renderDevice.WriteDescriptorBuffer(
        lightingSet.handle,
        0U,
        0U,
        lightingBuffer.handle,
        0U,
        sizeof(Render::LightingUniformData),
        error
    ))
    {
        return setupFailure("Lighting descriptor write failed: " + error);
    }

    if (!renderDevice.IsDescriptorSetComplete(cameraSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(objectSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(environmentObjectSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(lightingSet.handle))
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
        },
        {
            2U,
            Render::VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(
                offsetof(RuntimeVertex, nx)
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
        uniformLayout.handle,
        lightingLayout.handle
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
        objectSet.handle,
        lightingSet.handle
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

    Render::MaterialDesc environmentMaterialDesc{};
    environmentMaterialDesc.pipeline = pipeline.handle;
    environmentMaterialDesc.descriptorSets = {
        cameraSet.handle,
        environmentObjectSet.handle,
        lightingSet.handle
    };

    auto environmentMaterial = Render::Material::Create(
        renderDevice,
        environmentMaterialDesc,
        error
    );

    if (!environmentMaterial.has_value())
    {
        return setupFailure(
            "Environment material creation failed: " + error
        );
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

    Render::MeshDesc environmentMeshDesc{};
    environmentMeshDesc.vertexBuffer = vertexBuffer.handle;
    environmentMeshDesc.vertexBufferOffset = environmentVertexByteOffset;
    environmentMeshDesc.vertexCount =
        static_cast<std::uint32_t>(environmentVertices.size());
    environmentMeshDesc.vertexStrideBytes = sizeof(RuntimeVertex);

    auto environmentMesh = Render::Mesh::Create(
        renderDevice,
        environmentMeshDesc,
        error
    );

    if (!environmentMesh.has_value())
    {
        return setupFailure(
            "Environment mesh creation failed: " + error
        );
    }

    // Place the cube at the center of the level.
    Math::Transform3D cubeTransform{};
    // Keep the cube stationary at the world origin.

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

    Render::RenderableDesc environmentRenderableDesc{};
    environmentRenderableDesc.mesh = *environmentMesh;
    environmentRenderableDesc.material = *environmentMaterial;
    environmentRenderableDesc.transform = Math::Transform3D{};
    environmentRenderableDesc.objectUniformBuffer =
        environmentObjectBuffer.handle;

    auto environment = Render::Renderable::Create(
        renderDevice,
        environmentRenderableDesc,
        error
    );

    if (!environment.has_value())
    {
        return setupFailure(
            "Environment renderable creation failed: " + error
        );
    }

    // Submit both independent renderables to the scene.
    Render::Scene scene(renderDevice);

    if (!scene.Submit(*cube, error))
    {
        return setupFailure("Submitting cube to the scene failed: " + error);
    }

    if (!scene.Submit(*environment, error))
    {
        return setupFailure(
            "Submitting environment to the scene failed: " + error
        );
    }

    // Elevated free-fly camera, pitched slightly down toward the level.
    Math::CameraDesc cameraDesc{};
    cameraDesc.transform.position = {0.0F, 3.0F, 12.0F};
    // Start looking down into the level so the ground is immediately visible.
    cameraDesc.transform.rotation =
        Math::Quaternion::FromAxisAngle(
            {1.0F, 0.0F, 0.0F},
            0.0F
        );
    cameraDesc.projectionType =
        Math::CameraProjectionType::Perspective;
    cameraDesc.verticalFovRadians = 1.0471975512F;
    cameraDesc.aspectRatio = 16.0F / 9.0F;
    cameraDesc.nearPlane = 0.1F;
    cameraDesc.farPlane = 200.0F;

    auto camera = Math::Camera::Create(cameraDesc, error);

    if (!camera.has_value())
    {
        return setupFailure("Perspective camera creation failed: " + error);
    }

    Math::CameraControllerSettings cameraControllerSettings{};
    cameraControllerSettings.movementSpeed = 4.5F;
    cameraControllerSettings.lookSensitivity = 0.0012F;
    cameraControllerSettings.maximumDeltaSeconds = 0.1F;
    cameraControllerSettings.allowFullPitchRotation = true;

    Math::CameraController cameraController{
        cameraControllerSettings
    };

    if (!cameraController.IsValid())
    {
        return setupFailure("Camera controller settings are invalid.");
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
    // Blue clear color acts as the sky above the level horizon.
    frameDesc.colorClearValue = {
        0.34F, 0.62F, 0.92F, 1.0F
    };

    Core::LogInfo("3D fly-around test level initialized.");
    Core::LogInfo(
        "Level: green grid ground, blue sky, rotating cube and colored landmarks."
    );
    Core::LogInfo(
        "WASD: move | Space/Shift: vertical movement | Mouse: look"
    );
    Core::LogInfo(
        "Escape: release cursor | Left-click: capture cursor | "
        "Close window: exit"
    );
    Core::LogInfo(
        "Arrow keys: look left, right, up and down."
    );

    // Start with a visible cursor. The first click inside the window
    // captures it for first-person mouse-look.
    window->SetCursorMode(Platform::CursorMode::Normal);

    bool cursorCaptured = false;
    bool escapeWasDown = false;
    bool leftMouseWasDown = false;

    Core::Clock frameClock;
    double elapsedSeconds = 0.0;
    std::uint64_t presentedFrames = 0U;
    int exitCode = EXIT_SUCCESS;

    while (!window->ShouldClose())
    {
        Platform::Window::PollEvents();

        if (window->ShouldClose())
        {
            break;
        }

        // Escape releases the captured cursor. A fresh left click
        // inside the window captures it again.
        const bool escapeDown =
            window->IsKeyDown(Platform::KeyCode::Escape);

        if (escapeDown && !escapeWasDown && cursorCaptured)
        {
            cursorCaptured = false;
            window->SetCursorMode(Platform::CursorMode::Normal);
            Core::LogInfo("Mouse cursor released.");
        }

        escapeWasDown = escapeDown;

        const bool leftMouseDown =
            window->IsMouseButtonDown(Platform::MouseButton::Left);

        if (!cursorCaptured &&
            leftMouseDown &&
            !leftMouseWasDown)
        {
            window->SetCursorMode(Platform::CursorMode::Disabled);
            cursorCaptured =
                window->GetCursorMode() == Platform::CursorMode::Disabled;

            if (cursorCaptured)
            {
                Core::LogInfo(
                    "CURSOR TEST: GLFW confirms DISABLED mode."
                );
            }
            else
            {
                Core::LogInfo(
                    "CURSOR TEST FAILED: GLFW did not enter DISABLED mode."
                );
            }
        }

        leftMouseWasDown = leftMouseDown;

        // Clamp large time steps after window suspension/restoration.
        const double deltaSeconds =
            std::clamp(frameClock.Tick(), 0.0, 0.1);
        elapsedSeconds += deltaSeconds;

        // Translate platform input into platform-independent camera input.
        Math::CameraControllerInput cameraInput{};

        cameraInput.movement = {
            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::D)
            ) -
            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::A)
            ),

            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::Space)
            ) -
            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::LeftShift)
            ),

            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::W)
            ) -
            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::S)
            )
        };

        // Always consume mouse deltas so they do not accumulate while
        // the cursor is released.
        const Platform::CursorDelta mouseDelta =
            window->ConsumeCursorDelta();

        if (cursorCaptured)
        {
            // Protect against large cursor jumps from cursor capture,
            // recentering, or window-system input events.
            constexpr double maximumMouseDeltaPerFrame = 50.0;

            cameraInput.lookDeltaX = static_cast<float>(
                std::clamp(
                    mouseDelta.x,
                    -maximumMouseDeltaPerFrame,
                    maximumMouseDeltaPerFrame
                )
            );

            cameraInput.lookDeltaY = static_cast<float>(
                std::clamp(
                    mouseDelta.y,
                    -maximumMouseDeltaPerFrame,
                    maximumMouseDeltaPerFrame
                )
            );
        }

        // Arrow-key looking works even when mouse capture is unavailable.
        // Convert a rotation speed in radians/second into the camera
        // controller's mouse-delta units using its configured sensitivity.
        const float keyboardLookX =
            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::Right)
            ) -
            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::Left)
            );

        // CameraController uses negative Y look input to look upward.
        const float keyboardLookY =
            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::Down)
            ) -
            static_cast<float>(
                window->IsKeyDown(Platform::KeyCode::Up)
            );

        constexpr float keyboardLookSpeed = 1.5F;
        const float lookSensitivity =
            cameraController.GetSettings().lookSensitivity;

        const float keyboardLookDelta =
            lookSensitivity > 0.0F
                ? keyboardLookSpeed *
                    static_cast<float>(deltaSeconds) /
                    lookSensitivity
                : 0.0F;

        cameraInput.lookDeltaX += keyboardLookX * keyboardLookDelta;
        cameraInput.lookDeltaY += keyboardLookY * keyboardLookDelta;

        if (!cameraController.Update(
            *camera,
            cameraInput,
            static_cast<float>(deltaSeconds),
            error
        ))
        {
            Core::LogError("Camera update failed: " + error);
            exitCode = EXIT_FAILURE;
            break;
        }

        // Rotate the central cube independently of the static environment.
        Math::Transform3D rotatingCubeTransform =
            cube->GetDesc().transform;

        rotatingCubeTransform.rotation =
            Math::Quaternion::FromAxisAngle(
                {0.0F, 1.0F, 0.0F},
                static_cast<float>(elapsedSeconds * 0.55)
            );

        if (!cube->SetTransform(rotatingCubeTransform, error))
        {
            Core::LogError("Cube animation update failed: " + error);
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
