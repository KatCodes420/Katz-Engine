#include <Katz/Core/Clock.hpp>
#include <Katz/Core/Engine.hpp>
#include <Katz/Core/Log.hpp>
#include <Katz/Core/Version.hpp>

#include <Katz/Render/ShadowQuality.hpp>
#include <Katz/Render/ShadowDebugController.hpp>

#include <Katz/Math/Camera.hpp>
#include <Katz/Math/CameraController.hpp>
#include <Katz/Math/Quaternion.hpp>

#include <Katz/Platform/Directories.hpp>
#include <Katz/Platform/SystemInfo.hpp>
#include <Katz/Platform/Window.hpp>

#if defined(KATZ_RUNTIME_HAS_VULKAN)
#include <Katz/Render/DirectionalShadowCascades.hpp>
#include <Katz/Render/FrameRenderer.hpp>
#include <Katz/Render/ShadowUpdateScheduler.hpp>
#include <Katz/Render/ShadowUpdateInputs.hpp>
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
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <vector>

#if defined(KATZ_RUNTIME_HAS_VULKAN)

namespace
{
    namespace Math = Katz::Math;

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

    struct ShadowDebugVertex final
    {
        float x;
        float y;
        float u;
        float v;
    };

    struct alignas(16) PointShadowUniformData final
    {
        std::array<std::array<float, 16U>, 3U>
            directionalLightViewProjection{};
        std::array<float, 4U> directionalCascadeSplits{};
        std::array<float, 4U> pointLightPositionRange{};
        std::array<std::array<float, 16U>, 6U> pointLightViewProjection{};
        std::array<float, 16U> spotLightViewProjection{};
        std::array<float, 4U> spotLightPositionRange{};
    };

    static_assert(sizeof(PointShadowUniformData) == 688U);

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

int main(int argc, char* argv[])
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

    Render::ShadowQualityOptions shadowQualityOptions{};
    std::string shadowQualityError;

    if (!Render::ParseShadowQualityArguments(
        argc,
        argv,
        shadowQualityOptions,
        shadowQualityError
    ))
    {
        Core::LogError(
            "Shadow quality arguments are invalid: " + shadowQualityError
        );
        engine.Shutdown();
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

    Render::ResolvedShadowQuality shadowQuality{};

    if (!Render::ResolveShadowQuality(
        shadowQualityOptions,
        renderDevice.GetMaximumShadowMapResolution(),
        shadowQuality,
        error
    ))
    {
        Core::LogError("Shadow quality configuration failed: " + error);
        renderDevice.Shutdown();
        window.reset();
        engine.Shutdown();
        return EXIT_FAILURE;
    }

    Core::LogInfo(
        "Shadow quality resolutions: directional "
        + std::to_string(shadowQuality.directionalCascadeResolution)
        + ", point "
        + std::to_string(shadowQuality.pointLightResolutions[0U])
        + ", spot "
        + std::to_string(shadowQuality.spotLightResolutions[0U])
        + "."
    );

    // Only point light zero and spotlight zero currently cast shadows.
    Core::LogInfo(
        "Currently shadow-casting lights: point light 0 and spotlight 0."
    );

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

    std::vector<std::uint32_t> shadowVertexSpirv;
    std::vector<std::uint32_t> shadowFragmentSpirv;
    std::vector<std::uint32_t> shadowDebugVertexSpirv;
    std::vector<std::uint32_t> shadowDebugFragmentSpirv;

    if (!LoadSpirv(
        shaderDirectory / "shadow.vert.spv",
        shadowVertexSpirv,
        error
    ))
    {
        return setupFailure(error);
    }

    if (!LoadSpirv(
        shaderDirectory / "shadow.frag.spv",
        shadowFragmentSpirv,
        error
    ))
    {
        return setupFailure(error);
    }

    if (!LoadSpirv(
        shaderDirectory / "shadow_debug.vert.spv",
        shadowDebugVertexSpirv,
        error
    ))
    {
        return setupFailure(error);
    }

    if (!LoadSpirv(
        shaderDirectory / "shadow_debug.frag.spv",
        shadowDebugFragmentSpirv,
        error
    ))
    {
        return setupFailure(error);
    }

    Render::ShaderDesc vertexShaderDesc{};
    vertexShaderDesc.stage = Render::ShaderStage::Vertex;

    Render::ShaderDesc fragmentShaderDesc{};
    fragmentShaderDesc.stage = Render::ShaderStage::Fragment;

    Render::ShaderDesc shadowVertexShaderDesc{};
    shadowVertexShaderDesc.stage = Render::ShaderStage::Vertex;

    Render::ShaderDesc shadowFragmentShaderDesc{};
    shadowFragmentShaderDesc.stage = Render::ShaderStage::Fragment;

    Render::ShaderDesc shadowDebugVertexShaderDesc{};
    shadowDebugVertexShaderDesc.stage = Render::ShaderStage::Vertex;

    Render::ShaderDesc shadowDebugFragmentShaderDesc{};
    shadowDebugFragmentShaderDesc.stage = Render::ShaderStage::Fragment;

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

    const Render::ShaderCreateResult shadowVertexShader =
        renderDevice.CreateShader(
            shadowVertexShaderDesc,
            std::as_bytes(std::span{shadowVertexSpirv})
        );

    if (!shadowVertexShader.Succeeded())
    {
        return setupFailure(
            "Shadow vertex shader creation failed: " +
            shadowVertexShader.error
        );
    }

    const Render::ShaderCreateResult shadowFragmentShader =
        renderDevice.CreateShader(
            shadowFragmentShaderDesc,
            std::as_bytes(std::span{shadowFragmentSpirv})
        );

    if (!shadowFragmentShader.Succeeded())
    {
        return setupFailure(
            "Shadow fragment shader creation failed: " +
            shadowFragmentShader.error
        );
    }

    const Render::ShaderCreateResult shadowDebugVertexShader =
        renderDevice.CreateShader(
            shadowDebugVertexShaderDesc,
            std::as_bytes(std::span{shadowDebugVertexSpirv})
        );

    if (!shadowDebugVertexShader.Succeeded())
    {
        return setupFailure(
            "Shadow debug vertex shader creation failed: " +
            shadowDebugVertexShader.error
        );
    }

    const Render::ShaderCreateResult shadowDebugFragmentShader =
        renderDevice.CreateShader(
            shadowDebugFragmentShaderDesc,
            std::as_bytes(std::span{shadowDebugFragmentSpirv})
        );

    if (!shadowDebugFragmentShader.Succeeded())
    {
        return setupFailure(
            "Shadow debug fragment shader creation failed: " +
            shadowDebugFragmentShader.error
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

    // The light camera has its own uniform buffer so its matrix remains
    // available to the visible fragment shader after the shadow pass.
    Render::BufferDesc shadowCameraBufferDesc{};
    shadowCameraBufferDesc.sizeBytes = sizeof(Render::CameraUniformData);
    shadowCameraBufferDesc.usage = Render::BufferUsage::Uniform;
    shadowCameraBufferDesc.dynamic = true;

    const Render::BufferCreateResult shadowCameraBuffer =
        renderDevice.CreateBuffer(shadowCameraBufferDesc);

    if (!shadowCameraBuffer.Succeeded())
    {
        return setupFailure(
            "Shadow camera buffer creation failed: " +
            shadowCameraBuffer.error
        );
    }

    // Each point-shadow face has its own camera buffer and descriptor set.
    constexpr std::size_t pointShadowFaceCount = 6U;

    std::array<Render::BufferHandle, pointShadowFaceCount>
        pointShadowCameraBuffers{};

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        const Render::BufferCreateResult faceCameraBuffer =
            renderDevice.CreateBuffer(shadowCameraBufferDesc);

        if (!faceCameraBuffer.Succeeded())
        {
            return setupFailure(
                "Point-shadow camera buffer creation failed for face " +
                std::to_string(face) + ": " + faceCameraBuffer.error
            );
        }

        pointShadowCameraBuffers[face] = faceCameraBuffer.handle;
    }

    Render::BufferDesc pointShadowDataBufferDesc{};
    pointShadowDataBufferDesc.sizeBytes = sizeof(PointShadowUniformData);
    pointShadowDataBufferDesc.usage = Render::BufferUsage::Uniform;
    pointShadowDataBufferDesc.dynamic = true;

    const Render::BufferCreateResult pointShadowDataBuffer =
        renderDevice.CreateBuffer(pointShadowDataBufferDesc);

    if (!pointShadowDataBuffer.Succeeded())
    {
        return setupFailure(
            "Point-shadow data buffer creation failed: " +
            pointShadowDataBuffer.error
        );
    }

    Render::BufferDesc spotShadowCameraBufferDesc = shadowCameraBufferDesc;
    const Render::BufferCreateResult spotShadowCameraBuffer =
        renderDevice.CreateBuffer(spotShadowCameraBufferDesc);

    if (!spotShadowCameraBuffer.Succeeded())
    {
        return setupFailure(
            "Spotlight shadow camera buffer creation failed: " +
            spotShadowCameraBuffer.error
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
    lightingBufferDesc.sizeBytes = sizeof(Render::LightingUniformData) + sizeof(std::array<float, 4U>);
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

    // Create a sampled depth map and a small dummy color attachment.
    const std::uint32_t shadowMapExtent = shadowQuality.directionalCascadeResolution;
    constexpr std::size_t directionalCascadeCount = 3U;
    constexpr std::size_t directionalCascadeExtraCount =
        directionalCascadeCount - 1U;
    constexpr std::size_t shadowMapCount =
        pointShadowFaceCount + directionalCascadeCount + 1U;

    std::array<Render::TextureHandle, directionalCascadeExtraCount>
        directionalCascadeDepthTextures{};
    std::array<Render::TextureHandle, directionalCascadeExtraCount>
        directionalCascadeColorTextures{};
    std::array<Render::RenderTargetHandle, directionalCascadeExtraCount>
        directionalCascadeRenderTargets{};

    Render::TextureDesc shadowDepthTextureDesc{};
    shadowDepthTextureDesc.width = shadowMapExtent;
    shadowDepthTextureDesc.height = shadowMapExtent;
    shadowDepthTextureDesc.format = Render::TextureFormat::Depth32_Float;

    const Render::TextureCreateResult shadowDepthTexture =
        renderDevice.CreateTexture(shadowDepthTextureDesc);

    if (!shadowDepthTexture.Succeeded())
    {
        return setupFailure(
            "Shadow depth texture creation failed: " +
            shadowDepthTexture.error
        );
    }

    Render::TextureDesc shadowColorTextureDesc{};
    shadowColorTextureDesc.width = shadowMapExtent;
    shadowColorTextureDesc.height = shadowMapExtent;
    shadowColorTextureDesc.format = Render::TextureFormat::RGBA8_UNorm;

    const Render::TextureCreateResult shadowColorTexture =
        renderDevice.CreateTexture(shadowColorTextureDesc);

    if (!shadowColorTexture.Succeeded())
    {
        return setupFailure(
            "Shadow target color texture creation failed: " +
            shadowColorTexture.error
        );
    }

    Render::RenderTargetDesc shadowTargetDesc{};
    shadowTargetDesc.colorAttachment = shadowColorTexture.handle;
    shadowTargetDesc.depthAttachment = shadowDepthTexture.handle;
    shadowTargetDesc.sampledDepthAttachment = true;

    const Render::RenderTargetCreateResult shadowRenderTarget =
        renderDevice.CreateRenderTarget(shadowTargetDesc);

    if (!shadowRenderTarget.Succeeded())
    {
        return setupFailure(
            "Shadow render target creation failed: " +
            shadowRenderTarget.error
        );
    }

    // The existing directional target is cascade zero. Create two more
    // targets at the same resolution for the middle and far ranges.
    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        const Render::TextureCreateResult cascadeDepth =
            renderDevice.CreateTexture(shadowDepthTextureDesc);

        if (!cascadeDepth.Succeeded())
        {
            return setupFailure(
                "Directional cascade depth texture creation failed: " +
                cascadeDepth.error
            );
        }

        const Render::TextureCreateResult cascadeColor =
            renderDevice.CreateTexture(shadowColorTextureDesc);

        if (!cascadeColor.Succeeded())
        {
            return setupFailure(
                "Directional cascade color texture creation failed: " +
                cascadeColor.error
            );
        }

        Render::RenderTargetDesc cascadeTargetDesc{};
        cascadeTargetDesc.colorAttachment = cascadeColor.handle;
        cascadeTargetDesc.depthAttachment = cascadeDepth.handle;
        cascadeTargetDesc.sampledDepthAttachment = true;

        const Render::RenderTargetCreateResult cascadeTarget =
            renderDevice.CreateRenderTarget(cascadeTargetDesc);

        if (!cascadeTarget.Succeeded())
        {
            return setupFailure(
                "Directional cascade render target creation failed: " +
                cascadeTarget.error
            );
        }

        directionalCascadeDepthTextures[cascade] = cascadeDepth.handle;
        directionalCascadeColorTextures[cascade] = cascadeColor.handle;
        directionalCascadeRenderTargets[cascade] = cascadeTarget.handle;
    }

    Render::SamplerDesc shadowSamplerDesc{};
    shadowSamplerDesc.minFilter = Render::SamplerFilter::Nearest;
    shadowSamplerDesc.magFilter = Render::SamplerFilter::Nearest;
    shadowSamplerDesc.addressU = Render::SamplerAddressMode::ClampToEdge;
    shadowSamplerDesc.addressV = Render::SamplerAddressMode::ClampToEdge;

    const Render::SamplerCreateResult shadowSampler =
        renderDevice.CreateSampler(shadowSamplerDesc);

    if (!shadowSampler.Succeeded())
    {
        return setupFailure(
            "Shadow sampler creation failed: " + shadowSampler.error
        );
    }

    // Six independent 2D depth maps provide omnidirectional point shadows.
    const std::uint32_t pointShadowMapExtent = shadowQuality.pointLightResolutions[0U];

    std::array<Render::TextureHandle, pointShadowFaceCount>
        pointShadowDepthTextures{};

    std::array<Render::TextureHandle, pointShadowFaceCount>
        pointShadowColorTextures{};

    std::array<Render::RenderTargetHandle, pointShadowFaceCount>
        pointShadowRenderTargets{};

    Render::TextureDesc pointShadowDepthDesc{};
    pointShadowDepthDesc.width = pointShadowMapExtent;
    pointShadowDepthDesc.height = pointShadowMapExtent;
    pointShadowDepthDesc.format = Render::TextureFormat::Depth32_Float;

    Render::TextureDesc pointShadowColorDesc{};
    pointShadowColorDesc.width = pointShadowMapExtent;
    pointShadowColorDesc.height = pointShadowMapExtent;
    pointShadowColorDesc.format = Render::TextureFormat::RGBA8_UNorm;

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        const Render::TextureCreateResult faceDepth =
            renderDevice.CreateTexture(pointShadowDepthDesc);

        if (!faceDepth.Succeeded())
        {
            return setupFailure(
                "Point-shadow depth texture creation failed for face " +
                std::to_string(face) + ": " + faceDepth.error
            );
        }

        const Render::TextureCreateResult faceColor =
            renderDevice.CreateTexture(pointShadowColorDesc);

        if (!faceColor.Succeeded())
        {
            return setupFailure(
                "Point-shadow color texture creation failed for face " +
                std::to_string(face) + ": " + faceColor.error
            );
        }

        Render::RenderTargetDesc faceTargetDesc{};
        faceTargetDesc.colorAttachment = faceColor.handle;
        faceTargetDesc.depthAttachment = faceDepth.handle;
        faceTargetDesc.sampledDepthAttachment = true;

        const Render::RenderTargetCreateResult faceTarget =
            renderDevice.CreateRenderTarget(faceTargetDesc);

        if (!faceTarget.Succeeded())
        {
            return setupFailure(
                "Point-shadow render target creation failed for face " +
                std::to_string(face) + ": " + faceTarget.error
            );
        }

        pointShadowDepthTextures[face] = faceDepth.handle;
        pointShadowColorTextures[face] = faceColor.handle;
        pointShadowRenderTargets[face] = faceTarget.handle;
    }

    const std::uint32_t spotShadowMapExtent = shadowQuality.spotLightResolutions[0U];

    Render::TextureDesc spotShadowDepthDesc{};
    spotShadowDepthDesc.width = spotShadowMapExtent;
    spotShadowDepthDesc.height = spotShadowMapExtent;
    spotShadowDepthDesc.format = Render::TextureFormat::Depth32_Float;

    const Render::TextureCreateResult spotShadowDepthTexture =
        renderDevice.CreateTexture(spotShadowDepthDesc);

    if (!spotShadowDepthTexture.Succeeded())
    {
        return setupFailure(
            "Spotlight shadow depth texture creation failed: " +
            spotShadowDepthTexture.error
        );
    }

    Render::TextureDesc spotShadowColorDesc{};
    spotShadowColorDesc.width = spotShadowMapExtent;
    spotShadowColorDesc.height = spotShadowMapExtent;
    spotShadowColorDesc.format = Render::TextureFormat::RGBA8_UNorm;

    const Render::TextureCreateResult spotShadowColorTexture =
        renderDevice.CreateTexture(spotShadowColorDesc);

    if (!spotShadowColorTexture.Succeeded())
    {
        return setupFailure(
            "Spotlight shadow color texture creation failed: " +
            spotShadowColorTexture.error
        );
    }

    Render::RenderTargetDesc spotShadowTargetDesc{};
    spotShadowTargetDesc.colorAttachment = spotShadowColorTexture.handle;
    spotShadowTargetDesc.depthAttachment = spotShadowDepthTexture.handle;
    spotShadowTargetDesc.sampledDepthAttachment = true;

    const Render::RenderTargetCreateResult spotShadowRenderTarget =
        renderDevice.CreateRenderTarget(spotShadowTargetDesc);

    if (!spotShadowRenderTarget.Succeeded())
    {
        return setupFailure(
            "Spotlight shadow render target creation failed: " +
            spotShadowRenderTarget.error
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

    Render::DescriptorSetLayoutDesc shadowFragmentLayoutDesc{};
    shadowFragmentLayoutDesc.bindings = {
        {
            0U,
            Render::DescriptorResourceType::UniformBuffer,
            Render::ShaderStageFlags::Fragment,
            1U
        }
    };

    const Render::DescriptorSetLayoutCreateResult shadowFragmentLayout =
        renderDevice.CreateDescriptorSetLayout(shadowFragmentLayoutDesc);

    if (!shadowFragmentLayout.Succeeded())
    {
        return setupFailure(
            "Shadow fragment descriptor layout creation failed: " +
            shadowFragmentLayout.error
        );
    }

    Render::DescriptorSetLayoutDesc shadowTextureLayoutDesc{};
    shadowTextureLayoutDesc.bindings.push_back({
        0U,
        Render::DescriptorResourceType::SampledTexture,
        Render::ShaderStageFlags::Fragment,
        1U
    });

    for (std::uint32_t binding = 1U; binding <= 6U; ++binding)
    {
        shadowTextureLayoutDesc.bindings.push_back({
            binding,
            Render::DescriptorResourceType::SampledTexture,
            Render::ShaderStageFlags::Fragment,
            1U
        });
    }

    shadowTextureLayoutDesc.bindings.push_back({
        7U,
        Render::DescriptorResourceType::Sampler,
        Render::ShaderStageFlags::Fragment,
        1U
    });

    shadowTextureLayoutDesc.bindings.push_back({
        8U,
        Render::DescriptorResourceType::SampledTexture,
        Render::ShaderStageFlags::Fragment,
        1U
    });

    shadowTextureLayoutDesc.bindings.push_back({
        9U,
        Render::DescriptorResourceType::SampledTexture,
        Render::ShaderStageFlags::Fragment,
        1U
    });

    shadowTextureLayoutDesc.bindings.push_back({
        10U,
        Render::DescriptorResourceType::SampledTexture,
        Render::ShaderStageFlags::Fragment,
        1U
    });

    const Render::DescriptorSetLayoutCreateResult shadowTextureLayout =
        renderDevice.CreateDescriptorSetLayout(shadowTextureLayoutDesc);

    if (!shadowTextureLayout.Succeeded())
    {
        return setupFailure(
            "Shadow texture descriptor layout creation failed: " +
            shadowTextureLayout.error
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

    // Set 0 for the depth-only shadow pipeline.
    const Render::DescriptorSetCreateResult shadowCameraSet =
        renderDevice.CreateDescriptorSet(uniformLayout.handle);

    if (!shadowCameraSet.Succeeded())
    {
        return setupFailure(
            "Shadow camera descriptor set creation failed: " +
            shadowCameraSet.error
        );
    }

    std::array<Render::BufferHandle, directionalCascadeExtraCount>
        directionalCascadeCameraBuffers{};
    std::array<Render::DescriptorSetHandle, directionalCascadeExtraCount>
        directionalCascadeCameraSets{};

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        const Render::BufferCreateResult cascadeCameraBuffer =
            renderDevice.CreateBuffer(shadowCameraBufferDesc);

        if (!cascadeCameraBuffer.Succeeded())
        {
            return setupFailure(
                "Directional cascade camera buffer creation failed: " +
                cascadeCameraBuffer.error
            );
        }

        directionalCascadeCameraBuffers[cascade] =
            cascadeCameraBuffer.handle;

        const Render::DescriptorSetCreateResult cascadeCameraSet =
            renderDevice.CreateDescriptorSet(uniformLayout.handle);

        if (!cascadeCameraSet.Succeeded())
        {
            return setupFailure(
                "Directional cascade camera descriptor creation failed: " +
                cascadeCameraSet.error
            );
        }

        directionalCascadeCameraSets[cascade] =
            cascadeCameraSet.handle;
    }

    std::array<Render::DescriptorSetHandle, pointShadowFaceCount>
        pointShadowCameraSets{};

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        const Render::DescriptorSetCreateResult faceCameraSet =
            renderDevice.CreateDescriptorSet(uniformLayout.handle);

        if (!faceCameraSet.Succeeded())
        {
            return setupFailure(
                "Point-shadow camera descriptor creation failed for face " +
                std::to_string(face) + ": " + faceCameraSet.error
            );
        }

        pointShadowCameraSets[face] = faceCameraSet.handle;
    }

    const Render::DescriptorSetCreateResult spotShadowCameraSet =
        renderDevice.CreateDescriptorSet(uniformLayout.handle);

    if (!spotShadowCameraSet.Succeeded())
    {
        return setupFailure(
            "Spotlight shadow camera descriptor set creation failed: " +
            spotShadowCameraSet.error
        );
    }

    // Set 3 contains directional, point-light, and spotlight shadow data.
    const Render::DescriptorSetCreateResult shadowCameraFragmentSet =
        renderDevice.CreateDescriptorSet(shadowFragmentLayout.handle);

    if (!shadowCameraFragmentSet.Succeeded())
    {
        return setupFailure(
            "Shadow fragment camera descriptor set creation failed: " +
            shadowCameraFragmentSet.error
        );
    }

    // Set 4 for the depth texture and its sampler.
    const Render::DescriptorSetCreateResult shadowTextureSet =
        renderDevice.CreateDescriptorSet(shadowTextureLayout.handle);

    if (!shadowTextureSet.Succeeded())
    {
        return setupFailure(
            "Shadow texture descriptor set creation failed: " +
            shadowTextureSet.error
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
        sizeof(Render::LightingUniformData) + sizeof(std::array<float, 4U>),
        error
    ))
    {
        return setupFailure("Lighting descriptor write failed: " + error);
    }

    if (!renderDevice.WriteDescriptorBuffer(
        shadowCameraSet.handle,
        0U,
        0U,
        shadowCameraBuffer.handle,
        0U,
        sizeof(Render::CameraUniformData),
        error
    ))
    {
        return setupFailure(
            "Shadow camera descriptor write failed: " + error
        );
    }

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        if (!renderDevice.WriteDescriptorBuffer(
            directionalCascadeCameraSets[cascade],
            0U,
            0U,
            directionalCascadeCameraBuffers[cascade],
            0U,
            sizeof(Render::CameraUniformData),
            error
        ))
        {
            return setupFailure(
                "Directional cascade camera descriptor write failed: " +
                error
            );
        }
    }

    if (!renderDevice.WriteDescriptorBuffer(
        shadowCameraFragmentSet.handle,
        0U,
        0U,
        pointShadowDataBuffer.handle,
        0U,
        sizeof(PointShadowUniformData),
        error
    ))
    {
        return setupFailure(
            "Shadow fragment data descriptor write failed: " + error
        );
    }

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        if (!renderDevice.WriteDescriptorBuffer(
            pointShadowCameraSets[face],
            0U,
            0U,
            pointShadowCameraBuffers[face],
            0U,
            sizeof(Render::CameraUniformData),
            error
        ))
        {
            return setupFailure(
                "Point-shadow camera descriptor write failed for face " +
                std::to_string(face) + ": " + error
            );
        }
    }

    if (!renderDevice.WriteDescriptorBuffer(
        spotShadowCameraSet.handle,
        0U,
        0U,
        spotShadowCameraBuffer.handle,
        0U,
        sizeof(Render::CameraUniformData),
        error
    ))
    {
        return setupFailure(
            "Spotlight camera descriptor write failed: " + error
        );
    }

    if (!renderDevice.WriteDescriptorTexture(
        shadowTextureSet.handle,
        0U,
        0U,
        shadowDepthTexture.handle,
        error
    ))
    {
        return setupFailure(
            "Directional shadow texture descriptor write failed: " + error
        );
    }

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        if (!renderDevice.WriteDescriptorTexture(
            shadowTextureSet.handle,
            static_cast<std::uint32_t>(face + 1U),
            0U,
            pointShadowDepthTextures[face],
            error
        ))
        {
            return setupFailure(
                "Point-shadow texture descriptor write failed for face " +
                std::to_string(face) + ": " + error
            );
        }
    }

    if (!renderDevice.WriteDescriptorTexture(
        shadowTextureSet.handle,
        8U,
        0U,
        spotShadowDepthTexture.handle,
        error
    ))
    {
        return setupFailure(
            "Spotlight depth texture descriptor write failed: " + error
        );
    }

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        if (!renderDevice.WriteDescriptorTexture(
            shadowTextureSet.handle,
            static_cast<std::uint32_t>(cascade + 9U),
            0U,
            directionalCascadeDepthTextures[cascade],
            error
        ))
        {
            return setupFailure(
                "Directional cascade texture descriptor write failed: " +
                error
            );
        }
    }

    if (!renderDevice.WriteDescriptorSampler(
        shadowTextureSet.handle,
        7U,
        0U,
        shadowSampler.handle,
        error
    ))
    {
        return setupFailure("Shadow sampler descriptor write failed: " + error);
    }

    if (!renderDevice.IsDescriptorSetComplete(cameraSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(objectSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(environmentObjectSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(lightingSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(shadowCameraSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(spotShadowCameraSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(shadowCameraFragmentSet.handle) ||
        !renderDevice.IsDescriptorSetComplete(shadowTextureSet.handle))
    {
        return setupFailure(
            "Cube camera or object descriptor set is incomplete."
        );
    }

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        if (!renderDevice.IsDescriptorSetComplete(pointShadowCameraSets[face]))
        {
            return setupFailure(
                "Point-shadow camera descriptor set is incomplete for face " +
                std::to_string(face) + "."
            );
        }
    }

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        if (!renderDevice.IsDescriptorSetComplete(
            directionalCascadeCameraSets[cascade]
        ))
        {
            return setupFailure(
                "Directional cascade camera descriptor set is incomplete."
            );
        }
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
        lightingLayout.handle,
        shadowFragmentLayout.handle,
        shadowTextureLayout.handle
    };

    const Render::GraphicsPipelineCreateResult pipeline =
        renderDevice.CreateGraphicsPipeline(pipelineDesc);

    if (!pipeline.Succeeded())
    {
        return setupFailure(
            "Cube graphics pipeline creation failed: " + pipeline.error
        );
    }

    // Pipeline for the inset shadow depth-map preview.
    Render::GraphicsPipelineDesc shadowDebugPipelineDesc{};
    shadowDebugPipelineDesc.vertexShader = shadowDebugVertexShader.handle;
    shadowDebugPipelineDesc.fragmentShader = shadowDebugFragmentShader.handle;
    shadowDebugPipelineDesc.topology =
        Render::PrimitiveTopology::TriangleList;

    shadowDebugPipelineDesc.vertexInput.strideBytes =
        sizeof(ShadowDebugVertex);
    shadowDebugPipelineDesc.vertexInput.attributes = {
        {
            0U,
            Render::VertexAttributeFormat::Float32x2,
            static_cast<std::uint32_t>(
                offsetof(ShadowDebugVertex, x)
            )
        },
        {
            1U,
            Render::VertexAttributeFormat::Float32x2,
            static_cast<std::uint32_t>(
                offsetof(ShadowDebugVertex, u)
            )
        }
    };

    shadowDebugPipelineDesc.rasterization.cullMode =
        Render::CullMode::None;
    shadowDebugPipelineDesc.depthState.testEnable = false;
    shadowDebugPipelineDesc.depthState.writeEnable = false;
    shadowDebugPipelineDesc.colorBlend.enabled = false;
    shadowDebugPipelineDesc.descriptorSetLayouts = {
        lightingLayout.handle,
        shadowTextureLayout.handle
    };

    const Render::GraphicsPipelineCreateResult shadowDebugPipeline =
        renderDevice.CreateGraphicsPipeline(shadowDebugPipelineDesc);

    if (!shadowDebugPipeline.Succeeded())
    {
        return setupFailure(
            "Shadow debug graphics pipeline creation failed: " +
            shadowDebugPipeline.error
        );
    }

    Render::MaterialDesc shadowDebugMaterialDesc{};
    shadowDebugMaterialDesc.pipeline = shadowDebugPipeline.handle;
    shadowDebugMaterialDesc.descriptorSets = {
        lightingSet.handle,
        shadowTextureSet.handle
    };

    auto shadowDebugMaterial = Render::Material::Create(
        renderDevice,
        shadowDebugMaterialDesc,
        error
    );

    if (!shadowDebugMaterial.has_value())
    {
        return setupFailure(
            "Shadow debug material creation failed: " + error
        );
    }

    // The depth-only pipeline writes depth but suppresses all color writes.
    Render::GraphicsPipelineDesc shadowPipelineDesc{};
    shadowPipelineDesc.vertexShader = shadowVertexShader.handle;
    shadowPipelineDesc.fragmentShader = shadowFragmentShader.handle;
    shadowPipelineDesc.topology = Render::PrimitiveTopology::TriangleList;

    shadowPipelineDesc.vertexInput.strideBytes = sizeof(RuntimeVertex);
    shadowPipelineDesc.vertexInput.attributes = {
        {
            0U,
            Render::VertexAttributeFormat::Float32x3,
            static_cast<std::uint32_t>(
                offsetof(RuntimeVertex, x)
            )
        }
    };

    shadowPipelineDesc.rasterization.polygonMode = Render::PolygonMode::Fill;
    shadowPipelineDesc.rasterization.cullMode = Render::CullMode::None;
    shadowPipelineDesc.depthState.testEnable = true;
    shadowPipelineDesc.depthState.writeEnable = true;
    shadowPipelineDesc.depthState.compareOperation =
        Render::CompareOperation::Less;
    shadowPipelineDesc.colorBlend.enabled = false;
    shadowPipelineDesc.colorBlend.writeMask = Render::ColorWriteMask::None;
    shadowPipelineDesc.descriptorSetLayouts = {
        uniformLayout.handle,
        uniformLayout.handle
    };

    const Render::GraphicsPipelineCreateResult shadowPipeline =
        renderDevice.CreateGraphicsPipeline(shadowPipelineDesc);

    if (!shadowPipeline.Succeeded())
    {
        return setupFailure(
            "Shadow graphics pipeline creation failed: " +
            shadowPipeline.error
        );
    }

    // A material binds the shared camera set and the cube's model set.
    Render::MaterialDesc materialDesc{};
    materialDesc.pipeline = pipeline.handle;
    materialDesc.descriptorSets = {
        cameraSet.handle,
        objectSet.handle,
        lightingSet.handle,
        shadowCameraFragmentSet.handle,
        shadowTextureSet.handle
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
        lightingSet.handle,
        shadowCameraFragmentSet.handle,
        shadowTextureSet.handle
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

    Render::MaterialDesc shadowCubeMaterialDesc{};
    shadowCubeMaterialDesc.pipeline = shadowPipeline.handle;
    shadowCubeMaterialDesc.descriptorSets = {
        shadowCameraSet.handle,
        objectSet.handle
    };

    auto shadowCubeMaterial = Render::Material::Create(
        renderDevice,
        shadowCubeMaterialDesc,
        error
    );

    if (!shadowCubeMaterial.has_value())
    {
        return setupFailure(
            "Shadow cube material creation failed: " + error
        );
    }

    Render::MaterialDesc shadowEnvironmentMaterialDesc{};
    shadowEnvironmentMaterialDesc.pipeline = shadowPipeline.handle;
    shadowEnvironmentMaterialDesc.descriptorSets = {
        shadowCameraSet.handle,
        environmentObjectSet.handle
    };

    auto shadowEnvironmentMaterial = Render::Material::Create(
        renderDevice,
        shadowEnvironmentMaterialDesc,
        error
    );

    if (!shadowEnvironmentMaterial.has_value())
    {
        return setupFailure(
            "Shadow environment material creation failed: " + error
        );
    }

    std::array<std::optional<Render::Material>, directionalCascadeExtraCount>
        directionalCascadeCubeMaterials{};

    std::array<std::optional<Render::Material>, directionalCascadeExtraCount>
        directionalCascadeEnvironmentMaterials{};

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        Render::MaterialDesc cascadeCubeMaterialDesc{};
        cascadeCubeMaterialDesc.pipeline = shadowPipeline.handle;
        cascadeCubeMaterialDesc.descriptorSets = {
            directionalCascadeCameraSets[cascade],
            objectSet.handle
        };

        auto cascadeCubeMaterial = Render::Material::Create(
            renderDevice,
            cascadeCubeMaterialDesc,
            error
        );

        if (!cascadeCubeMaterial.has_value())
        {
            return setupFailure(
                "Directional cascade cube material creation failed: " +
                error
            );
        }

        directionalCascadeCubeMaterials[cascade].emplace(
            *cascadeCubeMaterial
        );

        Render::MaterialDesc cascadeEnvironmentMaterialDesc{};
        cascadeEnvironmentMaterialDesc.pipeline = shadowPipeline.handle;
        cascadeEnvironmentMaterialDesc.descriptorSets = {
            directionalCascadeCameraSets[cascade],
            environmentObjectSet.handle
        };

        auto cascadeEnvironmentMaterial = Render::Material::Create(
            renderDevice,
            cascadeEnvironmentMaterialDesc,
            error
        );

        if (!cascadeEnvironmentMaterial.has_value())
        {
            return setupFailure(
                "Directional cascade environment material creation failed: " +
                error
            );
        }

        directionalCascadeEnvironmentMaterials[cascade].emplace(
            *cascadeEnvironmentMaterial
        );
    }

    Render::MaterialDesc spotShadowCubeMaterialDesc{};
    spotShadowCubeMaterialDesc.pipeline = shadowPipeline.handle;
    spotShadowCubeMaterialDesc.descriptorSets = {
        spotShadowCameraSet.handle,
        objectSet.handle
    };

    auto spotShadowCubeMaterial = Render::Material::Create(
        renderDevice,
        spotShadowCubeMaterialDesc,
        error
    );

    if (!spotShadowCubeMaterial.has_value())
    {
        return setupFailure(
            "Spotlight cube material creation failed: " + error
        );
    }

    Render::MaterialDesc spotShadowEnvironmentMaterialDesc{};
    spotShadowEnvironmentMaterialDesc.pipeline = shadowPipeline.handle;
    spotShadowEnvironmentMaterialDesc.descriptorSets = {
        spotShadowCameraSet.handle,
        environmentObjectSet.handle
    };

    auto spotShadowEnvironmentMaterial = Render::Material::Create(
        renderDevice,
        spotShadowEnvironmentMaterialDesc,
        error
    );

    if (!spotShadowEnvironmentMaterial.has_value())
    {
        return setupFailure(
            "Spotlight environment material creation failed: " + error
        );
    }

    // Every point-shadow face has its own camera descriptor set and
    // matching depth-only materials.
    std::array<std::optional<Render::Material>, pointShadowFaceCount>
        pointShadowCubeMaterials{};

    std::array<std::optional<Render::Material>, pointShadowFaceCount>
        pointShadowEnvironmentMaterials{};

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        Render::MaterialDesc faceCubeMaterialDesc{};
        faceCubeMaterialDesc.pipeline = shadowPipeline.handle;
        faceCubeMaterialDesc.descriptorSets = {
            pointShadowCameraSets[face],
            objectSet.handle
        };

        auto faceCubeMaterial = Render::Material::Create(
            renderDevice,
            faceCubeMaterialDesc,
            error
        );

        if (!faceCubeMaterial.has_value())
        {
            return setupFailure(
                "Point-shadow cube material creation failed for face " +
                std::to_string(face) + ": " + error
            );
        }

        pointShadowCubeMaterials[face].emplace(*faceCubeMaterial);

        Render::MaterialDesc faceEnvironmentMaterialDesc{};
        faceEnvironmentMaterialDesc.pipeline = shadowPipeline.handle;
        faceEnvironmentMaterialDesc.descriptorSets = {
            pointShadowCameraSets[face],
            environmentObjectSet.handle
        };

        auto faceEnvironmentMaterial = Render::Material::Create(
            renderDevice,
            faceEnvironmentMaterialDesc,
            error
        );

        if (!faceEnvironmentMaterial.has_value())
        {
            return setupFailure(
                "Point-shadow environment material creation failed for face " +
                std::to_string(face) + ": " + error
            );
        }

        pointShadowEnvironmentMaterials[face].emplace(
            *faceEnvironmentMaterial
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

    constexpr std::array<ShadowDebugVertex, 6U> shadowDebugVertices{{
        {0.52F, 0.10F, 0.0F, 0.0F},
        {0.96F, 0.10F, 1.0F, 0.0F},
        {0.96F, 0.90F, 1.0F, 1.0F},
        {0.52F, 0.10F, 0.0F, 0.0F},
        {0.96F, 0.90F, 1.0F, 1.0F},
        {0.52F, 0.90F, 0.0F, 1.0F}
    }};

    Render::BufferDesc shadowDebugVertexBufferDesc{};
    shadowDebugVertexBufferDesc.sizeBytes =
        sizeof(shadowDebugVertices);
    shadowDebugVertexBufferDesc.usage = Render::BufferUsage::Vertex;

    const Render::BufferCreateResult shadowDebugVertexBuffer =
        renderDevice.CreateBuffer(
            shadowDebugVertexBufferDesc,
            std::as_bytes(std::span{shadowDebugVertices})
        );

    if (!shadowDebugVertexBuffer.Succeeded())
    {
        return setupFailure(
            "Shadow debug vertex buffer creation failed: " +
            shadowDebugVertexBuffer.error
        );
    }

    Render::MeshDesc shadowDebugMeshDesc{};
    shadowDebugMeshDesc.vertexBuffer = shadowDebugVertexBuffer.handle;
    shadowDebugMeshDesc.vertexCount =
        static_cast<std::uint32_t>(shadowDebugVertices.size());
    shadowDebugMeshDesc.vertexStrideBytes = sizeof(ShadowDebugVertex);

    auto shadowDebugMesh = Render::Mesh::Create(
        renderDevice,
        shadowDebugMeshDesc,
        error
    );

    if (!shadowDebugMesh.has_value())
    {
        return setupFailure(
            "Shadow debug mesh creation failed: " + error
        );
    }

    Render::RenderableDesc shadowDebugRenderableDesc{};
    shadowDebugRenderableDesc.mesh = *shadowDebugMesh;
    shadowDebugRenderableDesc.material = *shadowDebugMaterial;

    auto shadowDebugOverlay = Render::Renderable::Create(
        renderDevice,
        shadowDebugRenderableDesc,
        error
    );

    if (!shadowDebugOverlay.has_value())
    {
        return setupFailure(
            "Shadow debug overlay creation failed: " + error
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

    Render::RenderableDesc shadowCubeRenderableDesc = renderableDesc;
    shadowCubeRenderableDesc.material = *shadowCubeMaterial;

    auto shadowCube = Render::Renderable::Create(
        renderDevice,
        shadowCubeRenderableDesc,
        error
    );

    if (!shadowCube.has_value())
    {
        return setupFailure(
            "Shadow cube renderable creation failed: " + error
        );
    }

    Render::RenderableDesc shadowEnvironmentRenderableDesc =
        environmentRenderableDesc;
    shadowEnvironmentRenderableDesc.material = *shadowEnvironmentMaterial;

    auto shadowEnvironment = Render::Renderable::Create(
        renderDevice,
        shadowEnvironmentRenderableDesc,
        error
    );

    if (!shadowEnvironment.has_value())
    {
        return setupFailure(
            "Shadow environment renderable creation failed: " + error
        );
    }

    std::array<std::optional<Render::Renderable>, directionalCascadeExtraCount>
        directionalCascadeCubeRenderables{};

    std::array<std::optional<Render::Renderable>, directionalCascadeExtraCount>
        directionalCascadeEnvironmentRenderables{};

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        Render::RenderableDesc cascadeCubeDesc = shadowCubeRenderableDesc;
        cascadeCubeDesc.material =
            *directionalCascadeCubeMaterials[cascade];

        auto cascadeCube = Render::Renderable::Create(
            renderDevice,
            cascadeCubeDesc,
            error
        );

        if (!cascadeCube.has_value())
        {
            return setupFailure(
                "Directional cascade cube renderable creation failed: " +
                error
            );
        }

        directionalCascadeCubeRenderables[cascade].emplace(*cascadeCube);

        Render::RenderableDesc cascadeEnvironmentDesc =
            shadowEnvironmentRenderableDesc;
        cascadeEnvironmentDesc.material =
            *directionalCascadeEnvironmentMaterials[cascade];

        auto cascadeEnvironment = Render::Renderable::Create(
            renderDevice,
            cascadeEnvironmentDesc,
            error
        );

        if (!cascadeEnvironment.has_value())
        {
            return setupFailure(
                "Directional cascade environment renderable creation failed: " +
                error
            );
        }

        directionalCascadeEnvironmentRenderables[cascade].emplace(
            *cascadeEnvironment
        );
    }

    Render::RenderableDesc spotShadowCubeRenderableDesc =
        shadowCubeRenderableDesc;
    spotShadowCubeRenderableDesc.material = *spotShadowCubeMaterial;

    auto spotShadowCube = Render::Renderable::Create(
        renderDevice,
        spotShadowCubeRenderableDesc,
        error
    );

    if (!spotShadowCube.has_value())
    {
        return setupFailure(
            "Spotlight shadow cube renderable creation failed: " + error
        );
    }

    Render::RenderableDesc spotShadowEnvironmentRenderableDesc =
        shadowEnvironmentRenderableDesc;
    spotShadowEnvironmentRenderableDesc.material =
        *spotShadowEnvironmentMaterial;

    auto spotShadowEnvironment = Render::Renderable::Create(
        renderDevice,
        spotShadowEnvironmentRenderableDesc,
        error
    );

    if (!spotShadowEnvironment.has_value())
    {
        return setupFailure(
            "Spotlight shadow environment renderable creation failed: " +
            error
        );
    }

    Render::Scene spotShadowScene(renderDevice);

    if (!spotShadowScene.Submit(*spotShadowCube, error))
    {
        return setupFailure(
            "Submitting spotlight shadow cube failed: " + error
        );
    }

    if (!spotShadowScene.Submit(*spotShadowEnvironment, error))
    {
        return setupFailure(
            "Submitting spotlight shadow environment failed: " + error
        );
    }

    // Each additional directional cascade owns a persistent scene with
    // non-owning references to its matching renderables.
    std::array<std::optional<Render::Scene>, directionalCascadeExtraCount>
        directionalCascadeScenes{};

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        directionalCascadeScenes[cascade].emplace(renderDevice);

        if (!directionalCascadeScenes[cascade]->Submit(
            *directionalCascadeCubeRenderables[cascade],
            error
        ))
        {
            return setupFailure(
                "Submitting directional cascade cube failed: " + error
            );
        }

        if (!directionalCascadeScenes[cascade]->Submit(
            *directionalCascadeEnvironmentRenderables[cascade],
            error
        ))
        {
            return setupFailure(
                "Submitting directional cascade environment failed: " +
                error
            );
        }
    }

    // Scenes retain non-owning references, so keep each face's renderables
    // and scene alive for the lifetime of the runtime.
    std::array<std::optional<Render::Renderable>, pointShadowFaceCount>
        pointShadowCubeRenderables{};

    std::array<std::optional<Render::Renderable>, pointShadowFaceCount>
        pointShadowEnvironmentRenderables{};

    std::array<std::optional<Render::Scene>, pointShadowFaceCount>
        pointShadowScenes{};

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        Render::RenderableDesc faceCubeDesc = shadowCubeRenderableDesc;
        faceCubeDesc.material = *pointShadowCubeMaterials[face];

        auto faceCube = Render::Renderable::Create(
            renderDevice,
            faceCubeDesc,
            error
        );

        if (!faceCube.has_value())
        {
            return setupFailure(
                "Point-shadow cube renderable creation failed for face " +
                std::to_string(face) + ": " + error
            );
        }

        pointShadowCubeRenderables[face].emplace(*faceCube);

        Render::RenderableDesc faceEnvironmentDesc =
            shadowEnvironmentRenderableDesc;
        faceEnvironmentDesc.material =
            *pointShadowEnvironmentMaterials[face];

        auto faceEnvironment = Render::Renderable::Create(
            renderDevice,
            faceEnvironmentDesc,
            error
        );

        if (!faceEnvironment.has_value())
        {
            return setupFailure(
                "Point-shadow environment renderable creation failed for face " +
                std::to_string(face) + ": " + error
            );
        }

        pointShadowEnvironmentRenderables[face].emplace(*faceEnvironment);

        pointShadowScenes[face].emplace(renderDevice);

        if (!pointShadowScenes[face]->Submit(
            *pointShadowCubeRenderables[face],
            error
        ))
        {
            return setupFailure(
                "Submitting point-shadow cube failed for face " +
                std::to_string(face) + ": " + error
            );
        }

        if (!pointShadowScenes[face]->Submit(
            *pointShadowEnvironmentRenderables[face],
            error
        ))
        {
            return setupFailure(
                "Submitting point-shadow environment failed for face " +
                std::to_string(face) + ": " + error
            );
        }
    }

    // Submit matching geometry to the directional shadow and visible scenes.
    Render::Scene scene(renderDevice);
    Render::Scene shadowDebugOverlayScene(renderDevice);
    Render::Scene shadowScene(renderDevice);

    if (!shadowScene.Submit(*shadowCube, error))
    {
        return setupFailure(
            "Submitting the shadow cube to the shadow scene failed: " + error
        );
    }

    if (!shadowScene.Submit(*shadowEnvironment, error))
    {
        return setupFailure(
            "Submitting the shadow environment to the shadow scene failed: " +
            error
        );
    }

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

    // Submit the debug overlay last so it appears above the 3D scene.
    if (!shadowDebugOverlayScene.Submit(*shadowDebugOverlay, error))
    {
        return setupFailure(
            "Submitting shadow debug overlay failed: " + error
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

    // Three camera-relative directional cascades. The split distances
    // and overlap fraction are shared with the shader and regression tests.
    constexpr float directionalCascadeBlendFraction =
        Katz::Render::DirectionalShadowCascadeBlendFraction;

    const std::array<float, directionalCascadeCount>
        directionalCascadeSplits{{12.0F, 36.0F, 90.0F}};

    std::array<
        Katz::Render::DirectionalShadowCascadeRange,
        directionalCascadeCount
    > directionalCascadeRanges{};

    if (!Katz::Render::BuildDirectionalShadowCascadeRanges(
        camera->GetDesc().nearPlane,
        directionalCascadeSplits,
        directionalCascadeBlendFraction,
        directionalCascadeRanges,
        error
    ))
    {
        return setupFailure(
            "Directional cascade range setup failed: " + error
        );
    }

    const Math::Vector3 shadowLightDirection =
        Math::Normalize(lightingSettings.lightDirection);

    if (Math::LengthSquared(shadowLightDirection) <= 1.0e-8F)
    {
        return setupFailure("Directional shadow light direction is invalid.");
    }

    Math::CameraDesc shadowCameraDesc{};

    if (!Katz::Render::BuildDirectionalShadowCascadeCameraDesc(
        *camera,
        shadowLightDirection,
        directionalCascadeRanges[0].nearDistance,
        directionalCascadeRanges[0].farDistance,
        shadowMapExtent,
        shadowCameraDesc,
        error
    ))
    {
        return setupFailure(
            "Near directional cascade setup failed: " + error
        );
    }

    auto shadowCamera = Math::Camera::Create(shadowCameraDesc, error);

    if (!shadowCamera.has_value())
    {
        return setupFailure(
            "Near directional cascade camera creation failed: " + error
        );
    }

    std::array<std::optional<Math::Camera>, directionalCascadeExtraCount>
        directionalCascadeCameras{};

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        const auto& cascadeRange =
            directionalCascadeRanges[cascade + 1U];

        Math::CameraDesc cascadeCameraDesc{};

        if (!Katz::Render::BuildDirectionalShadowCascadeCameraDesc(
            *camera,
            shadowLightDirection,
            cascadeRange.nearDistance,
            cascadeRange.farDistance,
            shadowMapExtent,
            cascadeCameraDesc,
            error
        ))
        {
            return setupFailure(
                "Directional cascade camera setup failed: " + error
            );
        }

        auto cascadeCamera = Math::Camera::Create(
            cascadeCameraDesc,
            error
        );

        if (!cascadeCamera.has_value())
        {
            return setupFailure(
                "Directional cascade camera creation failed: " + error
            );
        }

        directionalCascadeCameras[cascade].emplace(*cascadeCamera);
    }

    // Six 90-degree cameras look outward from the first point light.
    // Face ordering matches SamplePointShadowDepth in scene.frag:
    // +X, -X, +Y, -Y, +Z, -Z.
    const std::array<Math::Vector3, pointShadowFaceCount>
        pointShadowDirections{{
            { 1.0F,  0.0F,  0.0F},
            {-1.0F,  0.0F,  0.0F},
            { 0.0F,  1.0F,  0.0F},
            { 0.0F, -1.0F,  0.0F},
            { 0.0F,  0.0F,  1.0F},
            { 0.0F,  0.0F, -1.0F}
        }};

    const Math::Vector3 pointLightPosition =
        lightingSettings.pointLights[0].position;

    const float pointLightRange =
        lightingSettings.pointLights[0].range;

    std::array<std::optional<Math::Camera>, pointShadowFaceCount>
        pointShadowCameras{};

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        const Math::Vector3 direction = pointShadowDirections[face];

        const float pitch = std::asin(
            std::clamp(direction.y, -1.0F, 1.0F)
        );

        const float yaw = std::atan2(
            -direction.x,
            -direction.z
        );

        Math::CameraDesc faceCameraDesc{};
        faceCameraDesc.transform.position = pointLightPosition;
        faceCameraDesc.transform.rotation =
            Math::Quaternion::FromEulerRadians({
                pitch,
                yaw,
                0.0F
            });
        faceCameraDesc.projectionType =
            Math::CameraProjectionType::Perspective;
        faceCameraDesc.verticalFovRadians = 1.57079632679F;
        faceCameraDesc.aspectRatio = 1.0F;
        faceCameraDesc.nearPlane = 0.1F;
        faceCameraDesc.farPlane = pointLightRange;

        auto faceCamera = Math::Camera::Create(
            faceCameraDesc,
            error
        );

        if (!faceCamera.has_value())
        {
            return setupFailure(
                "Point-shadow camera creation failed for face " +
                std::to_string(face) + ": " + error
            );
        }

        pointShadowCameras[face].emplace(*faceCamera);
    }

    const auto& spotLight = lightingSettings.spotLights[0];
    const Math::Vector3 spotDirectionInput = spotLight.direction;

    if (Math::LengthSquared(spotDirectionInput) <= 1.0e-8F)
    {
        return setupFailure("Spotlight shadow direction is invalid.");
    }

    const Math::Vector3 spotDirection = Math::Normalize(spotDirectionInput);
    const float spotPitch = std::asin(
        std::clamp(spotDirection.y, -1.0F, 1.0F)
    );
    const float spotYaw = std::atan2(
        -spotDirection.x,
        -spotDirection.z
    );

    Math::CameraDesc spotShadowCameraDesc{};
    spotShadowCameraDesc.transform.position = spotLight.position;
    spotShadowCameraDesc.transform.rotation =
        Math::Quaternion::FromEulerRadians({
            spotPitch,
            spotYaw,
            0.0F
        });
    spotShadowCameraDesc.projectionType =
        Math::CameraProjectionType::Perspective;
    spotShadowCameraDesc.verticalFovRadians = std::clamp(
        spotLight.outerConeAngleRadians * 2.0F,
        0.1F,
        3.0F
    );
    spotShadowCameraDesc.aspectRatio = 1.0F;
    spotShadowCameraDesc.nearPlane = 0.1F;
    spotShadowCameraDesc.farPlane = spotLight.range;

    auto spotShadowCamera = Math::Camera::Create(
        spotShadowCameraDesc,
        error
    );

    if (!spotShadowCamera.has_value())
    {
        return setupFailure(
            "Spotlight shadow camera creation failed: " + error
        );
    }

    // Upload all directional, point-light, and spotlight shadow matrices:
    // one directional matrix and six point-light face matrices.
    PointShadowUniformData pointShadowUniform{};
    pointShadowUniform.directionalLightViewProjection[0] =
        shadowCamera->GetViewProjectionMatrix().Data();

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        pointShadowUniform.directionalLightViewProjection[cascade + 1U] =
            directionalCascadeCameras[cascade]
                ->GetViewProjectionMatrix().Data();
    }

    pointShadowUniform.directionalCascadeSplits = {
        directionalCascadeSplits[0],
        directionalCascadeSplits[1],
        directionalCascadeSplits[2],
        directionalCascadeBlendFraction
    };

    pointShadowUniform.pointLightPositionRange = {
        pointLightPosition.x,
        pointLightPosition.y,
        pointLightPosition.z,
        pointLightRange
    };

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        pointShadowUniform.pointLightViewProjection[face] =
            pointShadowCameras[face]->GetViewProjectionMatrix().Data();
    }

    pointShadowUniform.spotLightViewProjection =
        spotShadowCamera->GetViewProjectionMatrix().Data();
    pointShadowUniform.spotLightPositionRange = {
        spotLight.position.x,
        spotLight.position.y,
        spotLight.position.z,
        spotLight.range
    };

    if (!renderDevice.WriteBuffer(
        pointShadowDataBuffer.handle,
        0U,
        std::as_bytes(std::span{&pointShadowUniform, 1U}),
        error
    ))
    {
        return setupFailure(
            "Point-shadow matrix buffer upload failed: " + error
        );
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

    Render::FrameRenderDesc shadowDebugFrameDesc = frameDesc;
    shadowDebugFrameDesc.clearColorEnabled = false;
    shadowDebugFrameDesc.clearDepthEnabled = false;

    Render::FrameRenderDesc shadowFrameDesc{};
    shadowFrameDesc.renderTarget = shadowRenderTarget.handle;
    shadowFrameDesc.viewport = {
        0.0F,
        0.0F,
        static_cast<float>(shadowMapExtent),
        static_cast<float>(shadowMapExtent),
        0.0F,
        1.0F
    };
    shadowFrameDesc.scissor = {
        0,
        0,
        shadowMapExtent,
        shadowMapExtent
    };
    shadowFrameDesc.clearColorEnabled = false;
    shadowFrameDesc.clearDepthEnabled = true;
    shadowFrameDesc.depthClearValue = 1.0F;

    std::array<
        Render::FrameRenderDesc,
        directionalCascadeExtraCount
    > directionalCascadeFrameDescs{};

    for (std::size_t cascade = 0U;
         cascade < directionalCascadeExtraCount;
         ++cascade)
    {
        auto& cascadeFrameDesc = directionalCascadeFrameDescs[cascade];

        cascadeFrameDesc.renderTarget =
            directionalCascadeRenderTargets[cascade];
        cascadeFrameDesc.viewport = {
            0.0F,
            0.0F,
            static_cast<float>(shadowMapExtent),
            static_cast<float>(shadowMapExtent),
            0.0F,
            1.0F
        };
        cascadeFrameDesc.scissor = {
            0,
            0,
            shadowMapExtent,
            shadowMapExtent
        };
        cascadeFrameDesc.clearColorEnabled = false;
        cascadeFrameDesc.clearDepthEnabled = true;
        cascadeFrameDesc.depthClearValue = 1.0F;
    }

    Render::FrameRenderDesc spotShadowFrameDesc{};
    spotShadowFrameDesc.renderTarget = spotShadowRenderTarget.handle;
    spotShadowFrameDesc.viewport = {
        0.0F,
        0.0F,
        static_cast<float>(spotShadowMapExtent),
        static_cast<float>(spotShadowMapExtent),
        0.0F,
        1.0F
    };
    spotShadowFrameDesc.scissor = {
        0,
        0,
        spotShadowMapExtent,
        spotShadowMapExtent
    };
    spotShadowFrameDesc.clearColorEnabled = false;
    spotShadowFrameDesc.clearDepthEnabled = true;
    spotShadowFrameDesc.depthClearValue = 1.0F;

    std::array<Render::FrameRenderDesc, pointShadowFaceCount>
        pointShadowFrameDescs{};

    for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
    {
        auto& faceFrameDesc = pointShadowFrameDescs[face];

        faceFrameDesc.renderTarget = pointShadowRenderTargets[face];
        faceFrameDesc.viewport = {
            0.0F,
            0.0F,
            static_cast<float>(pointShadowMapExtent),
            static_cast<float>(pointShadowMapExtent),
            0.0F,
            1.0F
        };
        faceFrameDesc.scissor = {
            0,
            0,
            pointShadowMapExtent,
            pointShadowMapExtent
        };
        faceFrameDesc.clearColorEnabled = false;
        faceFrameDesc.clearDepthEnabled = true;
        faceFrameDesc.depthClearValue = 1.0F;
    }

    Core::LogInfo("3D fly-around test level initialized.");
    Core::LogInfo(
        "Three cascaded directional shadow maps enabled at "
        + std::to_string(shadowMapExtent) + " x "
        + std::to_string(shadowMapExtent) + "."
    );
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
    Core::LogInfo(
        "Tab: shadow debug modes | Home/PageUp: next map | PageDown: previous map."
    );

    // Start with a visible cursor. The first click inside the window
    // captures it for first-person mouse-look.
    window->SetCursorMode(Platform::CursorMode::Normal);

    bool cursorCaptured = false;
    bool escapeWasDown = false;
    bool leftMouseWasDown = false;

    Render::ShadowDebugController shadowDebugController{};

    constexpr std::array<const char*, shadowMapCount> shadowDebugMapNames{
        "Point +X",
        "Point -X",
        "Point +Y",
        "Point -Y",
        "Point +Z",
        "Point -Z",
        "Directional Cascade 0",
        "Directional Cascade 1",
        "Directional Cascade 2",
        "Spotlight 0"
    };

    double nextShadowDebugTitleUpdateSeconds = 0.0;

    Core::Clock frameClock;
    double elapsedSeconds = 0.0;
    std::uint64_t presentedFrames = 0U;

    using ShadowMatrixData = Render::ShadowMatrixData;
    using ShadowCasterMatrixSet = std::array<ShadowMatrixData, 2U>;

    std::array<Render::ShadowUpdateScheduler, shadowMapCount>
        shadowSchedulers{};
    std::array<bool, shadowMapCount> hasRenderedShadow{};
    std::array<double, shadowMapCount> lastShadowUpdateSeconds{};
    lastShadowUpdateSeconds.fill(-1.0);
    std::array<ShadowMatrixData, shadowMapCount>
        lastRenderedShadowMatrices{};
    std::array<ShadowCasterMatrixSet, shadowMapCount>
        lastRenderedCasterMatrices{};

    std::uint64_t shadowPassesRendered = 0U;
    std::uint64_t shadowPassesSkipped = 0U;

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

        const bool tabDown =
            window->IsKeyDown(Platform::KeyCode::Tab);
        // Home is an alternative because some keyboards and WSL
        // input configurations do not deliver a PageUp key event.
        const bool pageUpDown =
            window->IsKeyDown(Platform::KeyCode::PageUp) ||
            window->IsKeyDown(Platform::KeyCode::Home);
        const bool pageDownDown =
            window->IsKeyDown(Platform::KeyCode::PageDown);

        const Render::ShadowDebugUpdate debugInput =
            shadowDebugController.Update(
                tabDown,
                pageUpDown,
                pageDownDown
            );

        if (debugInput.modeChanged)
        {
            const Render::ShadowDebugMode mode =
                shadowDebugController.GetMode();

            const char* modeName =
                mode == Render::ShadowDebugMode::ShadowMap
                    ? "shadow map preview"
                    : mode == Render::ShadowDebugMode::Cascades
                        ? "cascade visualization"
                        : "normal rendering";

            Core::LogInfo(
                "Shadow debug mode: " + std::string(modeName) + "."
            );
        }

        if (debugInput.mapChanged)
        {
            Core::LogInfo(
                "Shadow debug map: " +
                std::string(
                    shadowDebugMapNames[
                        shadowDebugController.GetSelectedMapIndex()
                    ]
                ) + "."
            );
        }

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

        // Refit the directional cascades to the current player camera.
        // Overlap their fitted ranges by the same 8% used by the shader blend.
        Math::CameraDesc nearCascadeDesc{};

        if (!Katz::Render::BuildDirectionalShadowCascadeCameraDesc(
            *camera,
            shadowLightDirection,
            directionalCascadeRanges[0].nearDistance,
            directionalCascadeRanges[0].farDistance,
            shadowMapExtent,
            nearCascadeDesc,
            error
        ) ||
            !shadowCamera->SetTransform(nearCascadeDesc.transform, error) ||
            !shadowCamera->SetOrthographic(
                nearCascadeDesc.orthographicWidth,
                nearCascadeDesc.orthographicHeight,
                nearCascadeDesc.nearPlane,
                nearCascadeDesc.farPlane,
                error
            ))
        {
            Core::LogError(
                "Updating near directional cascade failed: " + error
            );
            exitCode = EXIT_FAILURE;
            break;
        }

        pointShadowUniform.directionalLightViewProjection[0] =
            shadowCamera->GetViewProjectionMatrix().Data();

        for (std::size_t cascade = 0U;
             cascade < directionalCascadeExtraCount;
             ++cascade)
        {
            const auto& cascadeRange =
                directionalCascadeRanges[cascade + 1U];

            Math::CameraDesc cascadeCameraDesc{};

            if (!Katz::Render::BuildDirectionalShadowCascadeCameraDesc(
                *camera,
                shadowLightDirection,
                cascadeRange.nearDistance,
                cascadeRange.farDistance,
                shadowMapExtent,
                cascadeCameraDesc,
                error
            ) ||
                !directionalCascadeCameras[cascade]->SetTransform(
                    cascadeCameraDesc.transform,
                    error
                ) ||
                !directionalCascadeCameras[cascade]->SetOrthographic(
                    cascadeCameraDesc.orthographicWidth,
                    cascadeCameraDesc.orthographicHeight,
                    cascadeCameraDesc.nearPlane,
                    cascadeCameraDesc.farPlane,
                    error
                ))
            {
                Core::LogError(
                    "Updating directional cascade " +
                    std::to_string(cascade + 1U) + " failed: " + error
                );
                exitCode = EXIT_FAILURE;
                break;
            }

            pointShadowUniform.directionalLightViewProjection[cascade + 1U] =
                directionalCascadeCameras[cascade]
                    ->GetViewProjectionMatrix().Data();
        }

        if (exitCode != EXIT_SUCCESS)
        {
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

        if (!cube->SetTransform(rotatingCubeTransform, error) ||
            !shadowCube->SetTransform(rotatingCubeTransform, error) ||
            !spotShadowCube->SetTransform(rotatingCubeTransform, error))
        {
            Core::LogError(
                "Cube or directional shadow transform update failed: " + error
            );
            exitCode = EXIT_FAILURE;
            break;
        }

        for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
        {
            if (!pointShadowCubeRenderables[face]->SetTransform(
                rotatingCubeTransform,
                error
            ))
            {
                Core::LogError(
                    "Point-shadow cube transform update failed for face " +
                    std::to_string(face) + ": " + error
                );
                exitCode = EXIT_FAILURE;
                break;
            }
        }

        if (exitCode != EXIT_SUCCESS)
        {
            break;
        }

        for (std::size_t cascade = 0U;
             cascade < directionalCascadeExtraCount;
             ++cascade)
        {
            if (!directionalCascadeCubeRenderables[cascade]->SetTransform(
                rotatingCubeTransform,
                error
            ))
            {
                Core::LogError(
                    "Directional cascade cube transform update failed for cascade " +
                    std::to_string(cascade + 1U) + ": " + error
                );
                exitCode = EXIT_FAILURE;
                break;
            }
        }

        if (exitCode != EXIT_SUCCESS)
        {
            break;
        }

        // Compare current shadow inputs with the last successfully rendered
        // state. A small tolerance avoids dirtying maps for floating-point
        // noise when a camera is stationary.
        const auto markShadowDirty = [&](
            std::size_t index,
            const Math::Camera& shadowPassCamera,
            const Render::Renderable& shadowCubeCaster,
            const Render::Renderable& shadowEnvironmentCaster
        )
        {
            const ShadowMatrixData currentShadowMatrix =
                shadowPassCamera.GetViewProjectionMatrix().Data();

            const ShadowCasterMatrixSet currentCasterMatrices{
                shadowCubeCaster.GetDesc().transform.GetMatrix().Data(),
                shadowEnvironmentCaster.GetDesc().transform.GetMatrix().Data()
            };

            if (Render::ShadowUpdateInputsChanged(
                hasRenderedShadow[index],
                currentShadowMatrix,
                lastRenderedShadowMatrices[index],
                currentCasterMatrices,
                lastRenderedCasterMatrices[index]
            ))
            {
                shadowSchedulers[index].MarkDirty();
            }
        };

        for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
        {
            markShadowDirty(
                face,
                *pointShadowCameras[face],
                *pointShadowCubeRenderables[face],
                *pointShadowEnvironmentRenderables[face]
            );
        }

        markShadowDirty(
            pointShadowFaceCount,
            *shadowCamera,
            *shadowCube,
            *shadowEnvironment
        );

        for (std::size_t cascade = 0U;
             cascade < directionalCascadeExtraCount;
             ++cascade)
        {
            markShadowDirty(
                pointShadowFaceCount + cascade + 1U,
                *directionalCascadeCameras[cascade],
                *directionalCascadeCubeRenderables[cascade],
                *directionalCascadeEnvironmentRenderables[cascade]
            );
        }

        markShadowDirty(
            pointShadowFaceCount + directionalCascadeCount,
            *spotShadowCamera,
            *spotShadowCube,
            *spotShadowEnvironment
        );

        std::array<
            Render::FrameRenderPass,
            shadowMapCount + 2U
        > renderPasses{};

        std::array<std::size_t, shadowMapCount>
            pendingShadowIndices{};
        std::array<ShadowMatrixData, shadowMapCount>
            pendingShadowMatrices{};
        std::array<ShadowCasterMatrixSet, shadowMapCount>
            pendingCasterMatrices{};

        std::size_t renderPassCount = 0U;
        std::size_t pendingShadowCount = 0U;
        std::size_t skippedThisFrame = 0U;

        const auto appendShadowPass = [&](
            std::size_t schedulerIndex,
            const Render::Scene& shadowPassScene,
            const Math::Camera& shadowPassCamera,
            const Render::FrameRenderDesc& shadowPassDesc,
            Render::BufferHandle shadowPassCameraBuffer,
            const Render::Renderable& shadowCubeCaster,
            const Render::Renderable& shadowEnvironmentCaster
        )
        {
            if (!shadowSchedulers[schedulerIndex].ShouldUpdate(
                elapsedSeconds
            ))
            {
                ++skippedThisFrame;
                return;
            }

            renderPasses[renderPassCount++] = {
                &shadowPassScene,
                &shadowPassCamera,
                shadowPassDesc,
                shadowPassCameraBuffer,
                0U
            };

            pendingShadowIndices[pendingShadowCount] = schedulerIndex;
            pendingShadowMatrices[pendingShadowCount] =
                shadowPassCamera.GetViewProjectionMatrix().Data();
            pendingCasterMatrices[pendingShadowCount] = {
                shadowCubeCaster.GetDesc().transform.GetMatrix().Data(),
                shadowEnvironmentCaster.GetDesc().transform.GetMatrix().Data()
            };
            ++pendingShadowCount;
        };

        for (std::size_t face = 0U; face < pointShadowFaceCount; ++face)
        {
            appendShadowPass(
                face,
                *pointShadowScenes[face],
                *pointShadowCameras[face],
                pointShadowFrameDescs[face],
                pointShadowCameraBuffers[face],
                *pointShadowCubeRenderables[face],
                *pointShadowEnvironmentRenderables[face]
            );
        }

        // Cascade zero reuses the original directional shadow resources.
        appendShadowPass(
            pointShadowFaceCount,
            shadowScene,
            *shadowCamera,
            shadowFrameDesc,
            shadowCameraBuffer.handle,
            *shadowCube,
            *shadowEnvironment
        );

        for (std::size_t cascade = 0U;
             cascade < directionalCascadeExtraCount;
             ++cascade)
        {
            appendShadowPass(
                pointShadowFaceCount + cascade + 1U,
                *directionalCascadeScenes[cascade],
                *directionalCascadeCameras[cascade],
                directionalCascadeFrameDescs[cascade],
                directionalCascadeCameraBuffers[cascade],
                *directionalCascadeCubeRenderables[cascade],
                *directionalCascadeEnvironmentRenderables[cascade]
            );
        }

        appendShadowPass(
            pointShadowFaceCount + directionalCascadeCount,
            spotShadowScene,
            *spotShadowCamera,
            spotShadowFrameDesc,
            spotShadowCameraBuffer.handle,
            *spotShadowCube,
            *spotShadowEnvironment
        );

        // Always render and present the visible scene.
        renderPasses[renderPassCount++] = {
            &scene,
            &*camera,
            frameDesc,
            cameraBuffer.handle,
            0U
        };

        if (shadowDebugController.GetMode() == Render::ShadowDebugMode::ShadowMap)
        {
            renderPasses[renderPassCount++] = {
                &shadowDebugOverlayScene,
                &*camera,
                shadowDebugFrameDesc,
                cameraBuffer.handle,
                0U
            };
        }

        // Reused directional depth maps must retain the matrices that
        // produced them. Only use the newly fitted matrix when that cascade
        // is scheduled for rendering in this frame.
        for (std::size_t cascade = 0U;
             cascade < directionalCascadeCount;
             ++cascade)
        {
            const std::size_t schedulerIndex =
                pointShadowFaceCount + cascade;

            bool cascadeWillUpdate = false;

            for (std::size_t pending = 0U;
                 pending < pendingShadowCount;
                 ++pending)
            {
                if (pendingShadowIndices[pending] == schedulerIndex)
                {
                    cascadeWillUpdate = true;
                    break;
                }
            }

            if (!cascadeWillUpdate)
            {
                if (!hasRenderedShadow[schedulerIndex])
                {
                    Core::LogError(
                        "A directional cascade has no valid shadow map yet."
                    );
                    exitCode = EXIT_FAILURE;
                    break;
                }

                pointShadowUniform.directionalLightViewProjection[cascade] =
                    lastRenderedShadowMatrices[schedulerIndex];
            }
        }

        if (exitCode != EXIT_SUCCESS)
        {
            break;
        }

        if (!renderDevice.WriteBuffer(
            pointShadowDataBuffer.handle,
            0U,
            std::as_bytes(std::span{&pointShadowUniform, 1U}),
            error
        ))
        {
            Core::LogError(
                "Updating shadow matrix uniform failed: " + error
            );
            exitCode = EXIT_FAILURE;
            break;
        }

        bool selectedShadowUpdatedThisFrame = false;

        for (std::size_t pending = 0U;
             pending < pendingShadowCount;
             ++pending)
        {
            if (pendingShadowIndices[pending] == shadowDebugController.GetSelectedMapIndex())
            {
                selectedShadowUpdatedThisFrame = true;
                break;
            }
        }

        const std::array<float, 4U> shadowDebugSettings{
            shadowDebugController.GetMode() == Render::ShadowDebugMode::Cascades ? 1.0F : 0.0F,
            static_cast<float>(shadowDebugController.GetSelectedMapIndex()),
            selectedShadowUpdatedThisFrame ? 1.0F : 0.0F,
            hasRenderedShadow[shadowDebugController.GetSelectedMapIndex()] ? 1.0F : 0.0F
        };

        if (!renderDevice.WriteBuffer(
            lightingBuffer.handle,
            sizeof(Render::LightingUniformData),
            std::as_bytes(std::span{&shadowDebugSettings, 1U}),
            error
        ))
        {
            Core::LogError(
                "Updating shadow debug settings failed: " + error
            );
            exitCode = EXIT_FAILURE;
            break;
        }

        if (!frameRenderer->Render(
            std::span<const Render::FrameRenderPass>(
                renderPasses.data(),
                renderPassCount
            ),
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

        for (std::size_t pending = 0U;
             pending < pendingShadowCount;
             ++pending)
        {
            const std::size_t schedulerIndex =
                pendingShadowIndices[pending];

            if (!shadowSchedulers[schedulerIndex].MarkUpdated(
                elapsedSeconds
            ))
            {
                Core::LogError(
                    "A rendered shadow pass could not be committed to its scheduler."
                );
                exitCode = EXIT_FAILURE;
                break;
            }

            lastRenderedShadowMatrices[schedulerIndex] =
                pendingShadowMatrices[pending];
            lastRenderedCasterMatrices[schedulerIndex] =
                pendingCasterMatrices[pending];
            hasRenderedShadow[schedulerIndex] = true;
            lastShadowUpdateSeconds[schedulerIndex] = elapsedSeconds;
        }

        if (exitCode != EXIT_SUCCESS)
        {
            break;
        }

        shadowPassesRendered +=
            static_cast<std::uint64_t>(pendingShadowCount);
        shadowPassesSkipped +=
            static_cast<std::uint64_t>(skippedThisFrame);

        if (elapsedSeconds >= nextShadowDebugTitleUpdateSeconds)
        {
            if (shadowDebugController.GetMode() == Render::ShadowDebugMode::ShadowMap)
            {
                std::string refreshDescription;
                const double lastUpdate =
                    lastShadowUpdateSeconds[shadowDebugController.GetSelectedMapIndex()];

                if (selectedShadowUpdatedThisFrame)
                {
                    refreshDescription = "refreshed this frame";
                }
                else if (lastUpdate >= 0.0)
                {
                    const auto ageMilliseconds =
                        static_cast<std::uint64_t>(
                            std::max(
                                0.0,
                                elapsedSeconds - lastUpdate
                            ) * 1000.0
                        );

                    refreshDescription =
                        "last refresh " +
                        std::to_string(ageMilliseconds) + " ms ago";
                }
                else
                {
                    refreshDescription = "not rendered yet";
                }

                window->SetTitle(
                    "Katz Engine | " +
                    std::string(shadowDebugMapNames[shadowDebugController.GetSelectedMapIndex()]) +
                    " | " + refreshDescription
                );
            }
            else if (shadowDebugController.GetMode() == Render::ShadowDebugMode::Cascades)
            {
                window->SetTitle(
                    "Katz Engine | Cascade debug "
                    "(red=near, green=middle, blue=far)"
                );
            }
            else
            {
                window->SetTitle("Katz Engine - Rotating 3D Cube");
            }

            nextShadowDebugTitleUpdateSeconds =
                elapsedSeconds + 0.20;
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

    Core::LogInfo(
        "Shadow passes rendered: "
        + std::to_string(shadowPassesRendered)
        + "; skipped: "
        + std::to_string(shadowPassesSkipped)
        + " (30 Hz maximum refresh per map)."
    );

    engine.Shutdown();

    return exitCode;

#endif
}
