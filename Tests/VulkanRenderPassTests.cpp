#include <Katz/Render/VulkanImage.hpp>
#include <Katz/Render/VulkanRenderPass.hpp>
#include <Katz/Render/VulkanShaderModule.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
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
            (byteCount % static_cast<std::streamsize>(sizeof(std::uint32_t))) != 0)
        {
            error = "SPIR-V file has an invalid size.";
            return false;
        }

        file.seekg(0, std::ios::beg);

        const std::size_t wordCount =
            static_cast<std::size_t>(byteCount) / sizeof(std::uint32_t);

        words.resize(wordCount);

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
    VulkanContextDesc contextDesc;
    contextDesc.applicationName = "Katz Vulkan Render Pass Tests";
    contextDesc.engineName = "Katz Engine";

    if (!Check(
        context.Initialize(contextDesc, error),
        "Vulkan context initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Child Vulkan objects are declared after the context and are therefore
    // destroyed before it.
    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADER_DIR
    };

    if (!Check(
        LoadSpirv(
            shaderDirectory / "offscreen_triangle.vert.spv",
            vertexSpirv,
            error
        ),
        "Vertex SPIR-V should load successfully."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        LoadSpirv(
            shaderDirectory / "offscreen_triangle.frag.spv",
            fragmentSpirv,
            error
        ),
        "Fragment SPIR-V should load successfully."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanShaderModule vertexModule;
    VulkanShaderModule fragmentModule;

    if (!Check(
        vertexModule.Initialize(context, vertexSpirv, error),
        "Vertex shader module creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        fragmentModule.Initialize(context, fragmentSpirv, error),
        "Fragment shader module creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        vertexModule.IsCompatibleWith(context) &&
        fragmentModule.IsCompatibleWith(context),
        "Shader modules should belong to the initialized context."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::vector<std::uint32_t> invalidSpirv(5U, 0U);
    VulkanShaderModule invalidModule;

    if (!Check(
        !invalidModule.Initialize(context, invalidSpirv, error),
        "Invalid SPIR-V magic should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    constexpr std::uint32_t width = 64U;
    constexpr std::uint32_t height = 64U;

    VulkanImage colorImage;
    VulkanImageDesc colorImageDesc;
    colorImageDesc.extent = {width, height, 1U};
    colorImageDesc.format = VK_FORMAT_R8G8B8A8_UNORM;
    colorImageDesc.usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    colorImageDesc.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    if (!Check(
        colorImage.Initialize(context, colorImageDesc, error),
        "Color attachment image creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanImage depthImage;
    VulkanImageDesc depthImageDesc;
    depthImageDesc.extent = {width, height, 1U};
    depthImageDesc.format = VK_FORMAT_D32_SFLOAT;
    depthImageDesc.usage =
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    depthImageDesc.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;

    if (!Check(
        depthImage.Initialize(context, depthImageDesc, error),
        "Depth attachment image creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanRenderPassDesc renderPassDesc;
    renderPassDesc.colorFormat = colorImageDesc.format;
    renderPassDesc.depthFormat = depthImageDesc.format;

    VulkanRenderPass renderPass;

    if (!Check(
        renderPass.Initialize(context, renderPassDesc, error),
        "Color and depth render pass creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        renderPass.IsInitialized() &&
        renderPass.HasDepthAttachment() &&
        renderPass.GetAttachmentCount() == 2U &&
        renderPass.GetColorFinalLayout() ==
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        "Render pass should expose its attachments and default final layout."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanRenderPassDesc presentPassDesc{};
    presentPassDesc.colorFormat = colorImageDesc.format;
    presentPassDesc.colorFinalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VulkanRenderPass presentPass;

    if (!Check(
        presentPass.Initialize(context, presentPassDesc, error),
        "Presentation render pass creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        presentPass.GetColorFinalLayout() == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        "Presentation render pass should report PRESENT_SRC_KHR."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::array<VkImageView, 2U> attachments{
        colorImage.GetView(),
        depthImage.GetView()
    };

    VulkanFramebuffer framebuffer;

    if (!Check(
        framebuffer.Initialize(
            context,
            renderPass,
            attachments,
            {width, height},
            1U,
            error
        ),
        "Framebuffer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        framebuffer.IsInitialized() &&
        framebuffer.GetHandle() != VK_NULL_HANDLE &&
        framebuffer.GetExtent().width == width &&
        framebuffer.GetExtent().height == height,
        "Framebuffer should expose its handle and extent."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanRenderPassDesc invalidPassDesc = renderPassDesc;
    invalidPassDesc.colorFormat = VK_FORMAT_UNDEFINED;

    VulkanRenderPass invalidPass;

    if (!Check(
        !invalidPass.Initialize(context, invalidPassDesc, error),
        "Render pass with undefined color format must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanFramebuffer invalidFramebuffer;
    const std::array<VkImageView, 1U> oneAttachment{
        colorImage.GetView()
    };

    if (!Check(
        !invalidFramebuffer.Initialize(
            context,
            renderPass,
            oneAttachment,
            {width, height},
            1U,
            error
        ),
        "Framebuffer with an incorrect attachment count must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !invalidFramebuffer.Initialize(
            context,
            renderPass,
            attachments,
            {0U, height},
            1U,
            error
        ),
        "Framebuffer with zero width must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    // Also cover a color-only render pass.
    VulkanRenderPassDesc colorOnlyDesc;
    colorOnlyDesc.colorFormat = colorImageDesc.format;

    VulkanRenderPass colorOnlyPass;

    if (!Check(
        colorOnlyPass.Initialize(context, colorOnlyDesc, error),
        "Color-only render pass creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        !colorOnlyPass.HasDepthAttachment() &&
        colorOnlyPass.GetAttachmentCount() == 1U,
        "Color-only render pass should expose one attachment."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Vulkan shader modules, render passes, "
                 "and framebuffers.\n";

    return EXIT_SUCCESS;
}
