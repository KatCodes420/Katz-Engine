#include <Katz/Render/VulkanShaderRegistry.hpp>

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

int main()
{
    using namespace Katz::Render;

    std::string error;

    VulkanContext context;
    VulkanContextDesc contextDesc{};
    contextDesc.applicationName = "Katz Vulkan Shader Registry Tests";

    if (!CheckOperation(
        context.Initialize(contextDesc, error),
        error,
        "Vulkan context initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanShaderRegistry registry;

    if (!CheckOperation(
        registry.Initialize(context, 1024U * 1024U, 2U, error),
        error,
        "Vulkan shader registry initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        registry.IsInitialized() &&
        registry.GetActiveShaderCount() == 0U,
        "New shader registry should have no active shaders."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADER_DIR
    };

    std::vector<std::uint32_t> vertexWords;
    std::vector<std::uint32_t> fragmentWords;

    if (!CheckOperation(
        LoadSpirv(
            shaderDirectory / "offscreen_triangle.vert.spv",
            vertexWords,
            error
        ),
        error,
        "Vertex SPIR-V should load successfully."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        LoadSpirv(
            shaderDirectory / "offscreen_triangle.frag.spv",
            fragmentWords,
            error
        ),
        error,
        "Fragment SPIR-V should load successfully."
    ))
    {
        return EXIT_FAILURE;
    }

    ShaderDesc vertexDesc{};
    vertexDesc.stage = ShaderStage::Vertex;
    vertexDesc.binaryFormat = ShaderBinaryFormat::SPIRV;
    vertexDesc.entryPoint = "main";

    const ShaderCreateResult vertex = registry.CreateShader(
        vertexDesc,
        std::as_bytes(std::span{vertexWords})
    );

    if (!Check(
        vertex.Succeeded(),
        "Vertex shader creation should succeed."
    ))
    {
        std::cerr << vertex.error << '\n';
        return EXIT_FAILURE;
    }

    ShaderDesc fragmentDesc{};
    fragmentDesc.stage = ShaderStage::Fragment;
    fragmentDesc.binaryFormat = ShaderBinaryFormat::SPIRV;

    const ShaderCreateResult fragment = registry.CreateShader(
        fragmentDesc,
        std::as_bytes(std::span{fragmentWords})
    );

    if (!Check(
        fragment.Succeeded(),
        "Fragment shader creation should succeed."
    ))
    {
        std::cerr << fragment.error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        registry.GetActiveShaderCount() == 2U &&
        registry.IsShaderValid(vertex.handle) &&
        registry.IsShaderValid(fragment.handle),
        "Both shader handles should be active and valid."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto storedVertexDesc = registry.GetShaderDesc(vertex.handle);
    const auto storedFragmentDesc = registry.GetShaderDesc(fragment.handle);

    if (!Check(
        storedVertexDesc.has_value() &&
        storedVertexDesc->stage == ShaderStage::Vertex &&
        storedVertexDesc->binaryFormat == ShaderBinaryFormat::SPIRV &&
        storedVertexDesc->entryPoint == "main" &&
        storedFragmentDesc.has_value() &&
        storedFragmentDesc->stage == ShaderStage::Fragment,
        "Shader stage, binary format, and entry point should be preserved."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanShaderModule* nativeVertex =
        registry.GetNativeShader(vertex.handle);

    if (!Check(
        nativeVertex != nullptr &&
        nativeVertex->IsInitialized() &&
        nativeVertex->IsCompatibleWith(context) &&
        nativeVertex->GetHandle() != VK_NULL_HANDLE,
        "Registry should expose a valid compatible native shader module."
    ))
    {
        return EXIT_FAILURE;
    }

    // Reject invalid descriptions without consuming registry capacity.
    {
        ShaderDesc invalidDesc = vertexDesc;
        invalidDesc.entryPoint.clear();

        const ShaderCreateResult result = registry.CreateShader(
            invalidDesc,
            std::as_bytes(std::span{vertexWords})
        );

        if (!Check(
            !result.Succeeded() &&
            registry.GetActiveShaderCount() == 2U,
            "An empty shader entry point must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        ShaderDesc invalidDesc = vertexDesc;
        invalidDesc.binaryFormat = ShaderBinaryFormat::DXIL;

        const ShaderCreateResult result = registry.CreateShader(
            invalidDesc,
            std::as_bytes(std::span{vertexWords})
        );

        if (!Check(
            !result.Succeeded() &&
            registry.GetActiveShaderCount() == 2U,
            "DXIL must be rejected by the Vulkan shader registry."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        ShaderDesc invalidDesc = vertexDesc;
        invalidDesc.stage = static_cast<ShaderStage>(0xFFU);

        const ShaderCreateResult result = registry.CreateShader(
            invalidDesc,
            std::as_bytes(std::span{vertexWords})
        );

        if (!Check(
            !result.Succeeded() &&
            registry.GetActiveShaderCount() == 2U,
            "Unknown shader stages must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        const std::array<std::byte, 3U> invalidBytes{};

        const ShaderCreateResult result = registry.CreateShader(
            vertexDesc,
            invalidBytes
        );

        if (!Check(
            !result.Succeeded(),
            "SPIR-V bytecode with a non-word-aligned size must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        const std::array<std::uint32_t, 5U> invalidWords{};

        const ShaderCreateResult result = registry.CreateShader(
            vertexDesc,
            std::as_bytes(std::span{invalidWords})
        );

        if (!Check(
            !result.Succeeded(),
            "SPIR-V with an invalid magic value must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        ShaderDesc invalidDesc = vertexDesc;
        const std::span<const std::byte> emptyData{};

        const ShaderCreateResult result = registry.CreateShader(
            invalidDesc,
            emptyData
        );

        if (!Check(
            !result.Succeeded(),
            "Empty shader bytecode must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        ShaderDesc invalidDesc = vertexDesc;
        const std::array<std::byte, 4U> oversizedData{};

        VulkanShaderRegistry limitedRegistry;
        if (!CheckOperation(
            limitedRegistry.Initialize(context, 3U, 1U, error),
            error,
            "Limited shader registry initialization should succeed."
        ))
        {
            return EXIT_FAILURE;
        }

        const ShaderCreateResult result = limitedRegistry.CreateShader(
            invalidDesc,
            oversizedData
        );

        if (!Check(
            !result.Succeeded() &&
            limitedRegistry.GetActiveShaderCount() == 0U,
            "Shaders exceeding the byte limit must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        const ShaderCreateResult result = registry.CreateShader(
            vertexDesc,
            std::as_bytes(std::span{vertexWords})
        );

        if (!Check(
            !result.Succeeded() &&
            registry.GetActiveShaderCount() == 2U,
            "Shader capacity must be enforced."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    // Release both slots. The registry uses LIFO slot reuse.
    if (!CheckOperation(
        registry.DestroyShader(vertex.handle, error),
        error,
        "Destroying the vertex shader should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.IsShaderValid(vertex.handle) &&
        registry.GetNativeShader(vertex.handle) == nullptr,
        "Destroyed vertex shader handle should become invalid."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.DestroyShader(vertex.handle, error),
        "Destroying a stale shader handle must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        registry.DestroyShader(fragment.handle, error),
        error,
        "Destroying the fragment shader should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const ShaderCreateResult replacement = registry.CreateShader(
        vertexDesc,
        std::as_bytes(std::span{vertexWords})
    );

    if (!Check(
        replacement.Succeeded() &&
        replacement.handle.index == fragment.handle.index &&
        replacement.handle.generation != fragment.handle.generation &&
        !registry.IsShaderValid(vertex.handle) &&
        !registry.IsShaderValid(fragment.handle) &&
        registry.IsShaderValid(replacement.handle),
        "Reused shader slot must receive a new generation."
    ))
    {
        std::cerr << replacement.error << '\n';
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        registry.DestroyShader(replacement.handle, error),
        error,
        "Destroying the replacement shader should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    registry.Shutdown();

    if (!Check(
        !registry.IsInitialized() &&
        !registry.IsShaderValid(replacement.handle) &&
        registry.GetActiveShaderCount() == 0U,
        "Shader registry shutdown should release all modules and invalidate handles."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Vulkan shader registry, SPIR-V validation, stage and "
           "entry-point metadata, limits, native modules, generation handles, "
           "and resource lifetime.\n";

    return EXIT_SUCCESS;
}
