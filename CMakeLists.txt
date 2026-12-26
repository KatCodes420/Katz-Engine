cmake_minimum_required(VERSION 3.20)

project(KatzEngine
    VERSION 0.1.0
    DESCRIPTION "Katz Engine - a modular 2D and 3D game engine"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(KATZ_BUILD_TESTS "Build Katz Engine tests" ON)

option(KATZ_ENABLE_VULKAN "Build the Vulkan backend foundation" ON)

find_package(Threads REQUIRED)
find_package(glfw3 3.3 REQUIRED CONFIG)

if(KATZ_ENABLE_VULKAN)
    find_package(Vulkan REQUIRED)
endif()

function(katz_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
            -Wshadow
        )
    endif()
endfunction()

# Math
add_library(katz_math
    Engine/Math/src/Camera.cpp
    Engine/Math/src/CameraController.cpp
)

add_library(Katz::Math ALIAS katz_math)

target_include_directories(katz_math
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Math/include"
)

target_compile_features(katz_math PUBLIC cxx_std_20)

katz_enable_warnings(katz_math)

# Core
add_library(katz_core
    Engine/Core/src/Engine.cpp
    Engine/Core/src/Log.cpp
    Engine/Core/src/Clock.cpp
)

add_library(Katz::Core ALIAS katz_core)

target_include_directories(katz_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Core/include"
)

target_compile_features(katz_core PUBLIC cxx_std_20)
target_link_libraries(katz_core PUBLIC Threads::Threads)
katz_enable_warnings(katz_core)

# Platform
add_library(katz_platform
    Engine/Platform/src/SystemInfo.cpp
    Engine/Platform/src/Directories.cpp
    Engine/Platform/src/FileSystem.cpp
    Engine/Platform/src/Window.cpp
)

add_library(Katz::Platform ALIAS katz_platform)

target_include_directories(katz_platform PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Platform/include"
)

target_compile_features(katz_platform PUBLIC cxx_std_20)
target_link_libraries(katz_platform PUBLIC Threads::Threads glfw)
katz_enable_warnings(katz_platform)

# Resources
add_library(katz_resources
    Engine/Resources/src/ResourceManager.cpp
)

add_library(Katz::Resources ALIAS katz_resources)

target_include_directories(katz_resources PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Resources/include"
)

target_compile_features(katz_resources PUBLIC cxx_std_20)
target_link_libraries(katz_resources PUBLIC Katz::Platform)
katz_enable_warnings(katz_resources)

# Jobs
add_library(katz_jobs
    Engine/Jobs/src/JobSystem.cpp
)

add_library(Katz::Jobs ALIAS katz_jobs)

# Asset streaming
add_library(katz_assets
    Engine/Assets/src/AssetStreamer.cpp
)

add_library(Katz::Assets ALIAS katz_assets)

target_include_directories(katz_assets
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Assets/include"
)

target_compile_features(katz_assets PUBLIC cxx_std_20)

target_link_libraries(katz_assets
    PUBLIC
        Katz::Resources
        Katz::Jobs
)

katz_enable_warnings(katz_assets)

# Rendering Hardware Interface
add_library(katz_render
    Engine/Render/src/NullRenderDevice.cpp
    Engine/Render/src/Material.cpp
    Engine/Render/src/Mesh.cpp
    Engine/Render/src/Renderable.cpp
    Engine/Render/src/RenderUniforms.cpp
    Engine/Render/src/RenderQueue.cpp
    Engine/Render/src/Scene.cpp
    Engine/Render/src/FrameRenderer.cpp
    Engine/Render/src/DirectionalShadowCascades.cpp
    Engine/Render/src/ShadowUpdateScheduler.cpp
    Engine/Render/src/ShadowQuality.cpp
)

add_library(Katz::Render ALIAS katz_render)

target_include_directories(katz_render
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Render/include"
)

target_compile_features(katz_render PUBLIC cxx_std_20)
target_link_libraries(katz_render PUBLIC Katz::Math)

katz_enable_warnings(katz_render)


# Vulkan backend foundation
if(KATZ_ENABLE_VULKAN)
    add_library(katz_vulkan
        Engine/Render/src/VulkanContext.cpp
        Engine/Render/src/VulkanSwapchain.cpp
        Engine/Render/src/VulkanCommand.cpp
        Engine/Render/src/VulkanBuffer.cpp
        Engine/Render/src/VulkanBufferRegistry.cpp
        Engine/Render/src/VulkanRenderDevice.cpp
        Engine/Render/src/VulkanImage.cpp
        Engine/Render/src/VulkanSampler.cpp
        Engine/Render/src/VulkanSamplerRegistry.cpp
        Engine/Render/src/VulkanDescriptor.cpp
        Engine/Render/src/VulkanDescriptorRegistry.cpp
        Engine/Render/src/VulkanPipelineLayout.cpp
        Engine/Render/src/VulkanGraphicsPipeline.cpp
        Engine/Render/src/VulkanGraphicsPipelineRegistry.cpp
        Engine/Render/src/VulkanShaderModule.cpp
        Engine/Render/src/VulkanShaderRegistry.cpp
        Engine/Render/src/VulkanTextureRegistry.cpp
        Engine/Render/src/VulkanRenderTargetRegistry.cpp
        Engine/Render/src/VulkanRenderPass.cpp
    )

    add_library(Katz::Vulkan ALIAS katz_vulkan)

    target_include_directories(katz_vulkan
        PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Render/include"
    )

    target_compile_features(katz_vulkan PUBLIC cxx_std_20)

    target_link_libraries(katz_vulkan
        PUBLIC
            Katz::Render
            Vulkan::Vulkan
        PRIVATE
            Katz::Platform
    )

    katz_enable_warnings(katz_vulkan)
endif()



target_link_libraries(katz_resources PUBLIC Katz::Jobs)

target_include_directories(katz_jobs PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Jobs/include"
)

target_compile_features(katz_jobs PUBLIC cxx_std_20)
target_link_libraries(katz_jobs PUBLIC Threads::Threads)
katz_enable_warnings(katz_jobs)

# Runtime
add_executable(katz_engine
    Engine/Runtime/main.cpp
)

target_link_libraries(katz_engine PRIVATE
    Katz::Core
    Katz::Platform
    Katz::Jobs
    Katz::Render
)

if(KATZ_ENABLE_VULKAN)
    target_link_libraries(katz_engine PRIVATE Katz::Vulkan)
    target_compile_definitions(katz_engine PRIVATE KATZ_RUNTIME_HAS_VULKAN=1)
endif()

katz_enable_warnings(katz_engine)

# Runtime shaders are built independently of the optional test suite.
if(KATZ_ENABLE_VULKAN)
    find_program(KATZ_GLSLANG_VALIDATOR NAMES glslangValidator)

    if(NOT KATZ_GLSLANG_VALIDATOR)
        message(FATAL_ERROR
            "glslangValidator is required for the Vulkan runtime."
        )
    endif()

    set(KATZ_RUNTIME_SHADER_DIR
        "${CMAKE_CURRENT_BINARY_DIR}/KatzRuntimeShaders"
    )

    set(KATZ_RUNTIME_VERTEX_SPIRV
        "${KATZ_RUNTIME_SHADER_DIR}/scene.vert.spv"
    )

    set(KATZ_RUNTIME_FRAGMENT_SPIRV
        "${KATZ_RUNTIME_SHADER_DIR}/scene.frag.spv"
    )

    set(KATZ_RUNTIME_SHADOW_VERTEX_SPIRV
        "${KATZ_RUNTIME_SHADER_DIR}/shadow.vert.spv"
    )

    set(KATZ_RUNTIME_SHADOW_FRAGMENT_SPIRV
        "${KATZ_RUNTIME_SHADER_DIR}/shadow.frag.spv"
    )
    set(KATZ_RUNTIME_SHADOW_DEBUG_VERTEX_SPIRV
        "${KATZ_RUNTIME_SHADER_DIR}/shadow_debug.vert.spv"
    )
    set(KATZ_RUNTIME_SHADOW_DEBUG_FRAGMENT_SPIRV
        "${KATZ_RUNTIME_SHADER_DIR}/shadow_debug.frag.spv"
    )
    set(KATZ_RUNTIME_SHADOW_CASCADE_TEST_FRAGMENT_SPIRV
        "${KATZ_RUNTIME_SHADER_DIR}/shadow_cascade_debug_test.frag.spv"
    )

    add_custom_command(
        OUTPUT "${KATZ_RUNTIME_VERTEX_SPIRV}"
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "${KATZ_RUNTIME_SHADER_DIR}"
        COMMAND "${KATZ_GLSLANG_VALIDATOR}"
            --target-env vulkan1.2
            -V
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/scene.vert"
            -o "${KATZ_RUNTIME_VERTEX_SPIRV}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/scene.vert"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${KATZ_RUNTIME_FRAGMENT_SPIRV}"
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "${KATZ_RUNTIME_SHADER_DIR}"
        COMMAND "${KATZ_GLSLANG_VALIDATOR}"
            --target-env vulkan1.2
            "-I${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders"
            -V
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/scene.frag"
            -o "${KATZ_RUNTIME_FRAGMENT_SPIRV}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/scene.frag"
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow_cascade_debug.glsl"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${KATZ_RUNTIME_SHADOW_VERTEX_SPIRV}"
        COMMAND "${KATZ_GLSLANG_VALIDATOR}"
            --target-env vulkan1.2
            -V
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow.vert"
            -o "${KATZ_RUNTIME_SHADOW_VERTEX_SPIRV}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow.vert"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${KATZ_RUNTIME_SHADOW_FRAGMENT_SPIRV}"
        COMMAND "${KATZ_GLSLANG_VALIDATOR}"
            --target-env vulkan1.2
            -V
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow.frag"
            -o "${KATZ_RUNTIME_SHADOW_FRAGMENT_SPIRV}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow.frag"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${KATZ_RUNTIME_SHADOW_DEBUG_VERTEX_SPIRV}"
        COMMAND "${KATZ_GLSLANG_VALIDATOR}"
            --target-env vulkan1.2 -V
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow_debug.vert"
            -o "${KATZ_RUNTIME_SHADOW_DEBUG_VERTEX_SPIRV}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow_debug.vert"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${KATZ_RUNTIME_SHADOW_DEBUG_FRAGMENT_SPIRV}"
        COMMAND "${KATZ_GLSLANG_VALIDATOR}"
            --target-env vulkan1.2 -V
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow_debug.frag"
            -o "${KATZ_RUNTIME_SHADOW_DEBUG_FRAGMENT_SPIRV}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow_debug.frag"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${KATZ_RUNTIME_SHADOW_CASCADE_TEST_FRAGMENT_SPIRV}"
        COMMAND "${KATZ_GLSLANG_VALIDATOR}"
            --target-env vulkan1.2
            "-I${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders"
            -V
            "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/shadow_cascade_debug_test.frag"
            -o "${KATZ_RUNTIME_SHADOW_CASCADE_TEST_FRAGMENT_SPIRV}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/shadow_cascade_debug_test.frag"
            "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Runtime/Shaders/shadow_cascade_debug.glsl"
        VERBATIM
    )

    add_custom_target(katz_runtime_shaders
        DEPENDS
            "${KATZ_RUNTIME_VERTEX_SPIRV}"
            "${KATZ_RUNTIME_FRAGMENT_SPIRV}"
            "${KATZ_RUNTIME_SHADOW_VERTEX_SPIRV}"
            "${KATZ_RUNTIME_SHADOW_FRAGMENT_SPIRV}"
            "${KATZ_RUNTIME_SHADOW_DEBUG_VERTEX_SPIRV}"
            "${KATZ_RUNTIME_SHADOW_DEBUG_FRAGMENT_SPIRV}"
            "${KATZ_RUNTIME_SHADOW_CASCADE_TEST_FRAGMENT_SPIRV}"
    )

    add_dependencies(katz_engine katz_runtime_shaders)

    target_compile_definitions(katz_engine PRIVATE
        KATZ_RUNTIME_SHADER_DIR="${KATZ_RUNTIME_SHADER_DIR}"
    )
endif()

# Tests
if(KATZ_BUILD_TESTS)
    include(CTest)

    add_executable(katz_core_tests
        Tests/CoreTests.cpp
    )

    target_link_libraries(katz_core_tests PRIVATE
        Katz::Core
        Katz::Platform
    )

    katz_enable_warnings(katz_core_tests)

    add_test(
        NAME Katz.Core.Lifecycle
        COMMAND katz_core_tests
    )

    add_executable(katz_platform_window_tests
        Tests/PlatformWindowTests.cpp
    )

    target_link_libraries(katz_platform_window_tests PRIVATE
        Katz::Platform
    )

    katz_enable_warnings(katz_platform_window_tests)

    add_test(
        NAME Katz.Platform.WindowAndInput
        COMMAND katz_platform_window_tests
    )

    set_tests_properties(
        Katz.Platform.WindowAndInput
        PROPERTIES SKIP_RETURN_CODE 77
    )

    add_executable(katz_resource_tests
        Tests/ResourceTests.cpp
    )

    target_link_libraries(katz_resource_tests PRIVATE
        Katz::Resources
    )

    katz_enable_warnings(katz_resource_tests)

    add_test(
        NAME Katz.Resources.FilesystemAndCache
        COMMAND katz_resource_tests
    )

    add_executable(katz_job_tests
        Tests/JobSystemTests.cpp
    )

    target_link_libraries(katz_job_tests PRIVATE
        Katz::Jobs
    )

    katz_enable_warnings(katz_job_tests)

    add_test(
        NAME Katz.Jobs.WorkersAndDependencies
        COMMAND katz_job_tests
    )

    add_executable(katz_asset_tests
        Tests/AssetStreamerTests.cpp
    )

    target_link_libraries(katz_asset_tests
        PRIVATE
            Katz::Assets
    )

    katz_enable_warnings(katz_asset_tests)

    add_test(
        NAME Katz.Assets.BatchStreaming
        COMMAND katz_asset_tests
    )

    add_executable(katz_math_tests
        Tests/MathTests.cpp
    )

    target_link_libraries(katz_math_tests PRIVATE
        Katz::Math
    )

    katz_enable_warnings(katz_math_tests)

    add_test(
        NAME Katz.Math.VectorQuaternionMatrix
        COMMAND katz_math_tests
    )

    add_executable(katz_directional_shadow_cascade_tests
        Tests/DirectionalShadowCascadesTests.cpp
    )

    target_link_libraries(katz_directional_shadow_cascade_tests
        PRIVATE
            Katz::Render
    )

    katz_enable_warnings(katz_directional_shadow_cascade_tests)

    add_test(
        NAME Katz.Render.DirectionalShadowCascades
        COMMAND katz_directional_shadow_cascade_tests
    )

    add_executable(katz_shadow_update_scheduler_tests
        Tests/ShadowUpdateSchedulerTests.cpp
    )

    target_link_libraries(katz_shadow_update_scheduler_tests
        PRIVATE
            Katz::Render
    )

    katz_enable_warnings(katz_shadow_update_scheduler_tests)

    add_test(
        NAME Katz.Render.ShadowUpdateScheduler
        COMMAND katz_shadow_update_scheduler_tests
    )

    add_executable(katz_shadow_quality_tests
        Tests/ShadowQualityTests.cpp
    )

    target_link_libraries(katz_shadow_quality_tests
        PRIVATE
            Katz::Render
    )

    katz_enable_warnings(katz_shadow_quality_tests)

    add_test(
        NAME Katz.Render.ShadowQuality
        COMMAND katz_shadow_quality_tests
    )

    add_executable(katz_shadow_debug_controller_tests
        Tests/ShadowDebugControllerTests.cpp
    )

    target_link_libraries(katz_shadow_debug_controller_tests
        PRIVATE
            Katz::Render
    )

    katz_enable_warnings(katz_shadow_debug_controller_tests)

    add_test(
        NAME Katz.Render.ShadowDebugController
        COMMAND katz_shadow_debug_controller_tests
    )

    add_executable(katz_render_tests
        Tests/RenderTests.cpp
    )

    target_link_libraries(katz_render_tests
        PRIVATE
            Katz::Render
    )

    katz_enable_warnings(katz_render_tests)

    add_test(
        NAME Katz.Render.NullDevice
        COMMAND katz_render_tests
    )

    add_executable(katz_frame_renderer_tests
        Tests/FrameRendererTests.cpp
    )

    target_link_libraries(katz_frame_renderer_tests
        PRIVATE
            Katz::Render
    )

    katz_enable_warnings(katz_frame_renderer_tests)

    add_test(
        NAME Katz.Render.SceneAndFrameRendering
        COMMAND katz_frame_renderer_tests
    )


    if(KATZ_ENABLE_VULKAN)
        add_executable(katz_vulkan_surface_tests
            Tests/VulkanSurfaceTests.cpp
        )

        target_link_libraries(katz_vulkan_surface_tests
            PRIVATE
                Katz::Vulkan
                glfw
        )

        katz_enable_warnings(katz_vulkan_surface_tests)

        add_test(
            NAME Katz.Render.VulkanSurface
            COMMAND katz_vulkan_surface_tests
        )

        set_tests_properties(
            Katz.Render.VulkanSurface
            PROPERTIES SKIP_RETURN_CODE 77
        )


        add_executable(katz_vulkan_swapchain_tests
            Tests/VulkanSwapchainTests.cpp
        )

        target_link_libraries(katz_vulkan_swapchain_tests
            PRIVATE
                Katz::Vulkan
                Katz::Platform
        )

        katz_enable_warnings(katz_vulkan_swapchain_tests)

        add_test(
            NAME Katz.Render.VulkanSwapchain
            COMMAND katz_vulkan_swapchain_tests
        )

        set_tests_properties(
            Katz.Render.VulkanSwapchain
            PROPERTIES SKIP_RETURN_CODE 77
        )


        add_executable(katz_vulkan_window_render_tests
            Tests/VulkanWindowRenderTests.cpp
        )

        target_link_libraries(katz_vulkan_window_render_tests
            PRIVATE
                Katz::Vulkan
                Katz::Platform
        )

        katz_enable_warnings(katz_vulkan_window_render_tests)

        add_test(
            NAME Katz.Render.VulkanWindowPresentation
            COMMAND katz_vulkan_window_render_tests
        )

        set_tests_properties(
            Katz.Render.VulkanWindowPresentation
            PROPERTIES SKIP_RETURN_CODE 77
        )


        add_executable(katz_vulkan_tests
            Tests/VulkanContextTests.cpp
        )

        target_link_libraries(katz_vulkan_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_tests)

        add_test(
            NAME Katz.Render.VulkanContext
            COMMAND katz_vulkan_tests
        )


        add_executable(katz_vulkan_command_tests
            Tests/VulkanCommandTests.cpp
        )

        target_link_libraries(katz_vulkan_command_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_command_tests)

        add_test(
            NAME Katz.Render.VulkanCommands
            COMMAND katz_vulkan_command_tests
        )


        add_executable(katz_vulkan_buffer_tests
            Tests/VulkanBufferTests.cpp
        )

        target_link_libraries(katz_vulkan_buffer_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_buffer_tests)

        add_test(
            NAME Katz.Render.VulkanBuffers
            COMMAND katz_vulkan_buffer_tests
        )


        add_executable(katz_vulkan_buffer_registry_tests
            Tests/VulkanBufferRegistryTests.cpp
        )

        target_link_libraries(katz_vulkan_buffer_registry_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_buffer_registry_tests)

        add_test(
            NAME Katz.Render.VulkanBufferRegistry
            COMMAND katz_vulkan_buffer_registry_tests
        )


        add_executable(katz_vulkan_render_device_tests
            Tests/VulkanRenderDeviceTests.cpp
        )

        target_link_libraries(katz_vulkan_render_device_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_render_device_tests)

        add_test(
            NAME Katz.Render.VulkanRenderDevice
            COMMAND katz_vulkan_render_device_tests
        )


        add_executable(katz_vulkan_texture_registry_tests
            Tests/VulkanTextureRegistryTests.cpp
        )

        target_link_libraries(katz_vulkan_texture_registry_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_texture_registry_tests)

        add_test(
            NAME Katz.Render.VulkanTextureRegistry
            COMMAND katz_vulkan_texture_registry_tests
        )

        add_executable(katz_vulkan_render_target_registry_tests
            Tests/VulkanRenderTargetRegistryTests.cpp
        )

        target_link_libraries(katz_vulkan_render_target_registry_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_render_target_registry_tests)

        add_test(
            NAME Katz.Render.VulkanRenderTargetRegistry
            COMMAND katz_vulkan_render_target_registry_tests
        )

        add_executable(katz_vulkan_render_commands_tests
            Tests/VulkanRenderCommandsTests.cpp
        )

        target_link_libraries(katz_vulkan_render_commands_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_render_commands_tests)

        add_test(
            NAME Katz.Render.VulkanRenderCommands
            COMMAND katz_vulkan_render_commands_tests
        )


        add_executable(katz_vulkan_image_tests
            Tests/VulkanImageTests.cpp
        )

        target_link_libraries(katz_vulkan_image_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_image_tests)

        add_test(
            NAME Katz.Render.VulkanImages
            COMMAND katz_vulkan_image_tests
        )


        find_program(KATZ_GLSLANG_VALIDATOR NAMES glslangValidator)
        if(NOT KATZ_GLSLANG_VALIDATOR)
            message(FATAL_ERROR
                "glslangValidator is required for Vulkan shader tests."
            )
        endif()

        set(KATZ_VULKAN_TEST_SHADER_DIR
            "${CMAKE_CURRENT_BINARY_DIR}/KatzTestShaders"
        )

        set(KATZ_VULKAN_VERTEX_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/offscreen_triangle.vert.spv"
        )

        set(KATZ_VULKAN_FRAGMENT_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/offscreen_triangle.frag.spv"
        )

        set(KATZ_VULKAN_INDEXED_VERTEX_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/indexed_triangle.vert.spv"
        )

        set(KATZ_VULKAN_TEXTURED_VERTEX_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/textured_triangle.vert.spv"
        )

        set(KATZ_VULKAN_TEXTURED_FRAGMENT_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/textured_triangle.frag.spv"
        )

        set(KATZ_VULKAN_TEXTURED_MESH_VERTEX_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/textured_mesh.vert.spv"
        )

        set(KATZ_VULKAN_DEPTH_VERTEX_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/depth_triangle.vert.spv"
        )

        set(KATZ_VULKAN_DEPTH_FRAGMENT_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/depth_triangle.frag.spv"
        )

        set(KATZ_VULKAN_MVP_VERTEX_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/mvp_scene.vert.spv"
        )

        set(KATZ_VULKAN_MVP_FRAGMENT_SPIRV
            "${KATZ_VULKAN_TEST_SHADER_DIR}/mvp_scene.frag.spv"
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_VERTEX_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/offscreen_triangle.vert"
                -o "${KATZ_VULKAN_VERTEX_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/offscreen_triangle.vert"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_FRAGMENT_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/offscreen_triangle.frag"
                -o "${KATZ_VULKAN_FRAGMENT_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/offscreen_triangle.frag"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_INDEXED_VERTEX_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/indexed_triangle.vert"
                -o "${KATZ_VULKAN_INDEXED_VERTEX_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/indexed_triangle.vert"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_TEXTURED_VERTEX_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/textured_triangle.vert"
                -o "${KATZ_VULKAN_TEXTURED_VERTEX_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/textured_triangle.vert"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_TEXTURED_FRAGMENT_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/textured_triangle.frag"
                -o "${KATZ_VULKAN_TEXTURED_FRAGMENT_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/textured_triangle.frag"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_TEXTURED_MESH_VERTEX_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/textured_mesh.vert"
                -o "${KATZ_VULKAN_TEXTURED_MESH_VERTEX_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/textured_mesh.vert"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_DEPTH_VERTEX_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/depth_triangle.vert"
                -o "${KATZ_VULKAN_DEPTH_VERTEX_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/depth_triangle.vert"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_DEPTH_FRAGMENT_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/depth_triangle.frag"
                -o "${KATZ_VULKAN_DEPTH_FRAGMENT_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/depth_triangle.frag"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_MVP_VERTEX_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/mvp_scene.vert"
                -o "${KATZ_VULKAN_MVP_VERTEX_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/mvp_scene.vert"
            VERBATIM
        )

        add_custom_command(
            OUTPUT "${KATZ_VULKAN_MVP_FRAGMENT_SPIRV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${KATZ_VULKAN_TEST_SHADER_DIR}"
            COMMAND "${KATZ_GLSLANG_VALIDATOR}"
                --target-env vulkan1.2
                -V
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/mvp_scene.frag"
                -o "${KATZ_VULKAN_MVP_FRAGMENT_SPIRV}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Shaders/mvp_scene.frag"
            VERBATIM
        )

        add_custom_target(katz_vulkan_test_shaders
            DEPENDS
                "${KATZ_VULKAN_VERTEX_SPIRV}"
                "${KATZ_VULKAN_FRAGMENT_SPIRV}"
                "${KATZ_VULKAN_INDEXED_VERTEX_SPIRV}"
                "${KATZ_VULKAN_TEXTURED_VERTEX_SPIRV}"
                "${KATZ_VULKAN_TEXTURED_FRAGMENT_SPIRV}"
                "${KATZ_VULKAN_TEXTURED_MESH_VERTEX_SPIRV}"
                "${KATZ_VULKAN_DEPTH_VERTEX_SPIRV}"
                "${KATZ_VULKAN_DEPTH_FRAGMENT_SPIRV}"
                "${KATZ_VULKAN_MVP_VERTEX_SPIRV}"
                "${KATZ_VULKAN_MVP_FRAGMENT_SPIRV}"
        )


        add_executable(katz_vulkan_shader_registry_tests
            Tests/VulkanShaderRegistryTests.cpp
        )

        add_dependencies(
            katz_vulkan_shader_registry_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_shader_registry_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_shader_registry_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_shader_registry_tests)

        add_test(
            NAME Katz.Render.VulkanShaderRegistry
            COMMAND katz_vulkan_shader_registry_tests
        )

        add_executable(katz_vulkan_renderpass_tests
            Tests/VulkanRenderPassTests.cpp
        )

        add_dependencies(
            katz_vulkan_renderpass_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_renderpass_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_renderpass_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_renderpass_tests)

        add_test(
            NAME Katz.Render.VulkanRenderPass
            COMMAND katz_vulkan_renderpass_tests
        )


        add_executable(katz_vulkan_descriptor_tests
            Tests/VulkanDescriptorTests.cpp
        )

        target_link_libraries(katz_vulkan_descriptor_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_descriptor_tests)

        add_test(
            NAME Katz.Render.VulkanDescriptors
            COMMAND katz_vulkan_descriptor_tests
        )


        add_executable(katz_vulkan_pipeline_layout_tests
            Tests/VulkanPipelineLayoutTests.cpp
        )

        target_link_libraries(katz_vulkan_pipeline_layout_tests
            PRIVATE
                Katz::Vulkan
        )

        katz_enable_warnings(katz_vulkan_pipeline_layout_tests)

        add_test(
            NAME Katz.Render.VulkanPipelineLayout
            COMMAND katz_vulkan_pipeline_layout_tests
        )


        add_executable(katz_vulkan_graphics_pipeline_tests
            Tests/VulkanGraphicsPipelineTests.cpp
        )

        add_dependencies(
            katz_vulkan_graphics_pipeline_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_graphics_pipeline_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_graphics_pipeline_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_graphics_pipeline_tests)

        add_test(
            NAME Katz.Render.VulkanGraphicsPipeline
            COMMAND katz_vulkan_graphics_pipeline_tests
        )


        add_executable(katz_vulkan_mesh_draw_tests
            Tests/VulkanMeshDrawTests.cpp
        )

        add_dependencies(
            katz_vulkan_mesh_draw_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_mesh_draw_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_mesh_draw_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_mesh_draw_tests)

        add_test(
            NAME Katz.Render.VulkanMeshDraw
            COMMAND katz_vulkan_mesh_draw_tests
        )

        add_executable(katz_vulkan_render_device_pipeline_tests
            Tests/VulkanRenderDevicePipelineTests.cpp
        )

        add_dependencies(
            katz_vulkan_render_device_pipeline_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_render_device_pipeline_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_render_device_pipeline_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_render_device_pipeline_tests)

        add_test(
            NAME Katz.Render.VulkanRenderDevicePipeline
            COMMAND katz_vulkan_render_device_pipeline_tests
        )

        add_executable(katz_vulkan_textured_rendering_tests
            Tests/VulkanTexturedRenderingTests.cpp
        )

        add_dependencies(
            katz_vulkan_textured_rendering_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_textured_rendering_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_textured_rendering_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_textured_rendering_tests)

        add_test(
            NAME Katz.Render.VulkanTexturedRendering
            COMMAND katz_vulkan_textured_rendering_tests
        )

        add_executable(katz_vulkan_shadow_debug_tests
            Tests/VulkanShadowDebugTests.cpp
        )

        add_dependencies(
            katz_vulkan_shadow_debug_tests
            katz_runtime_shaders
        )

        target_link_libraries(katz_vulkan_shadow_debug_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_shadow_debug_tests
            PRIVATE
                KATZ_TEST_SHADOW_DEBUG_SHADER_DIR="${KATZ_RUNTIME_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_shadow_debug_tests)

        add_test(
            NAME Katz.Render.VulkanShadowDebug
            COMMAND katz_vulkan_shadow_debug_tests
        )

        add_executable(katz_vulkan_textured_renderable_tests
            Tests/VulkanTexturedRenderableTests.cpp
        )

        add_dependencies(
            katz_vulkan_textured_renderable_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_textured_renderable_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_textured_renderable_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_textured_renderable_tests)

        add_test(
            NAME Katz.Render.VulkanTexturedRenderable
            COMMAND katz_vulkan_textured_renderable_tests
        )

        add_executable(katz_vulkan_depth_testing_tests
            Tests/VulkanDepthTestingTests.cpp
        )

        add_dependencies(
            katz_vulkan_depth_testing_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_depth_testing_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_depth_testing_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_depth_testing_tests)

        add_test(
            NAME Katz.Render.VulkanDepthTesting
            COMMAND katz_vulkan_depth_testing_tests
        )

        add_executable(katz_vulkan_mvp_scene_tests
            Tests/VulkanMVPSceneTests.cpp
        )

        add_dependencies(
            katz_vulkan_mvp_scene_tests
            katz_vulkan_test_shaders
        )

        target_link_libraries(katz_vulkan_mvp_scene_tests
            PRIVATE
                Katz::Vulkan
        )

        target_compile_definitions(katz_vulkan_mvp_scene_tests
            PRIVATE
                KATZ_TEST_SHADER_DIR="${KATZ_VULKAN_TEST_SHADER_DIR}"
        )

        katz_enable_warnings(katz_vulkan_mvp_scene_tests)

        add_test(
            NAME Katz.Render.VulkanMVPScene
            COMMAND katz_vulkan_mvp_scene_tests
        )
    endif()

endif()
