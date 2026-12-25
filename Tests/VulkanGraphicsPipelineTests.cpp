#include <Katz/Render/VulkanBuffer.hpp>
#include <Katz/Render/VulkanCommand.hpp>
#include <Katz/Render/VulkanGraphicsPipeline.hpp>
#include <Katz/Render/VulkanImage.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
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

        const std::size_t wordCount =
            static_cast<std::size_t>(byteCount) /
            sizeof(std::uint32_t);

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

    std::size_t PixelOffset(
        std::uint32_t x,
        std::uint32_t y,
        std::uint32_t width
    )
    {
        return (
            static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) +
            static_cast<std::size_t>(x)
        ) * 4U;
    }

    unsigned int Channel(
        const std::vector<std::byte>& pixels,
        std::size_t offset
    )
    {
        return std::to_integer<unsigned int>(pixels[offset]);
    }
}

int main()
{
    using namespace Katz::Render;

    constexpr std::uint32_t width = 64U;
    constexpr std::uint32_t height = 64U;
    constexpr VkDeviceSize imageByteCount =
        static_cast<VkDeviceSize>(width) *
        static_cast<VkDeviceSize>(height) * 4U;

    std::string error;

    VulkanContext context;
    VulkanContextDesc contextDesc{};
    contextDesc.applicationName = "Katz Vulkan Graphics Pipeline Tests";
    contextDesc.engineName = "Katz Engine";

    if (!Check(
        context.Initialize(contextDesc, error),
        "Vulkan context initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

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
        "Vertex SPIR-V should load."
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
        "Fragment SPIR-V should load."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanShaderModule vertexShader;
    VulkanShaderModule fragmentShader;

    if (!Check(
        vertexShader.Initialize(context, vertexSpirv, error),
        "Vertex shader module creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        fragmentShader.Initialize(context, fragmentSpirv, error),
        "Fragment shader module creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Create a color attachment that can also be copied to a readback buffer.
    VulkanImage colorImage;
    VulkanImageDesc imageDesc{};
    imageDesc.extent = {width, height, 1U};
    imageDesc.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageDesc.usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    imageDesc.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    if (!Check(
        colorImage.Initialize(context, imageDesc, error),
        "Offscreen color image creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanRenderPass renderPass;
    VulkanRenderPassDesc renderPassDesc{};
    renderPassDesc.colorFormat = imageDesc.format;
    renderPassDesc.colorLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    renderPassDesc.colorStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
    renderPassDesc.colorInitialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    renderPassDesc.colorFinalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

    if (!Check(
        renderPass.Initialize(context, renderPassDesc, error),
        "Offscreen render pass creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const std::array<VkImageView, 1U> attachments{
        colorImage.GetView()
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
        "Offscreen framebuffer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // The triangle shader uses gl_VertexIndex, so this pipeline intentionally
    // has no vertex buffers and no descriptor sets.
    VulkanPipelineLayout pipelineLayout;
    VulkanPipelineLayoutDesc pipelineLayoutDesc{};

    if (!Check(
        pipelineLayout.Initialize(context, pipelineLayoutDesc, error),
        "Empty pipeline layout creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanGraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = &vertexShader;
    pipelineDesc.fragmentShader = &fragmentShader;
    pipelineDesc.layout = &pipelineLayout;
    pipelineDesc.renderPass = &renderPass;
    pipelineDesc.topology = PrimitiveTopology::TriangleList;
    pipelineDesc.rasterization.polygonMode = PolygonMode::Fill;
    pipelineDesc.rasterization.cullMode = CullMode::None;
    pipelineDesc.depthState.testEnable = false;
    pipelineDesc.depthState.writeEnable = false;
    pipelineDesc.colorBlend.enabled = false;
    pipelineDesc.vertexInput.strideBytes = 0U;

    VulkanGraphicsPipeline pipeline;

    if (!Check(
        pipeline.Initialize(context, pipelineDesc, error),
        "Offscreen triangle graphics pipeline creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        pipeline.IsInitialized() &&
        pipeline.IsCompatibleWith(context) &&
        pipeline.GetHandle() != VK_NULL_HANDLE,
        "Graphics pipeline should expose a valid compatible handle."
    ))
    {
        return EXIT_FAILURE;
    }

    // Invalid dependency and state descriptions must fail before Vulkan
    // pipeline creation.
    {
        VulkanGraphicsPipelineDesc invalidDesc = pipelineDesc;
        invalidDesc.vertexShader = nullptr;

        VulkanGraphicsPipeline invalidPipeline;
        error.clear();

        if (!Check(
            !invalidPipeline.Initialize(context, invalidDesc, error),
            "Graphics pipeline must reject a missing vertex shader."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        VulkanGraphicsPipelineDesc invalidDesc = pipelineDesc;
        invalidDesc.topology = static_cast<PrimitiveTopology>(0xFFU);

        VulkanGraphicsPipeline invalidPipeline;
        error.clear();

        if (!Check(
            !invalidPipeline.Initialize(context, invalidDesc, error),
            "Graphics pipeline must reject an unknown primitive topology."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        VulkanGraphicsPipelineDesc invalidDesc = pipelineDesc;
        invalidDesc.vertexInput.strideBytes = 16U;
        invalidDesc.vertexInput.attributes.push_back({
            0U,
            VertexAttributeFormat::Float32x3,
            8U
        });

        VulkanGraphicsPipeline invalidPipeline;
        error.clear();

        if (!Check(
            !invalidPipeline.Initialize(context, invalidDesc, error),
            "Graphics pipeline must reject a vertex attribute extending past its stride."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    // Create a host-visible transfer destination for the rendered pixels.
    VulkanBuffer readbackBuffer;
    VulkanBufferDesc readbackDesc{};
    readbackDesc.size = imageByteCount;
    readbackDesc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    readbackDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    readbackDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!Check(
        readbackBuffer.Initialize(context, readbackDesc, error),
        "Host-visible image readback buffer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanCommandPool commandPool;

    if (!Check(
        commandPool.Initialize(
            context,
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
            error
        ),
        "Graphics command pool creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    std::vector<VkCommandBuffer> commandBuffers;

    if (!Check(
        commandPool.AllocatePrimary(1U, commandBuffers, error),
        "Primary graphics command buffer allocation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const VkCommandBuffer commandBuffer = commandBuffers.front();

    if (!Check(
        commandPool.Begin(
            commandBuffer,
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            error
        ),
        "Graphics command buffer begin should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VkClearValue clearValue{};
    clearValue.color.float32[0] = 0.02F;
    clearValue.color.float32[1] = 0.03F;
    clearValue.color.float32[2] = 0.04F;
    clearValue.color.float32[3] = 1.0F;

    VkRenderPassBeginInfo renderPassBegin{};
    renderPassBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassBegin.renderPass = renderPass.GetHandle();
    renderPassBegin.framebuffer = framebuffer.GetHandle();
    renderPassBegin.renderArea.offset = {0, 0};
    renderPassBegin.renderArea.extent = {width, height};
    renderPassBegin.clearValueCount = 1U;
    renderPassBegin.pClearValues = &clearValue;

    vkCmdBeginRenderPass(
        commandBuffer,
        &renderPassBegin,
        VK_SUBPASS_CONTENTS_INLINE
    );

    VkViewport viewport{};
    viewport.x = 0.0F;
    viewport.y = 0.0F;
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {width, height};

    vkCmdSetViewport(commandBuffer, 0U, 1U, &viewport);
    vkCmdSetScissor(commandBuffer, 0U, 1U, &scissor);

    vkCmdBindPipeline(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipeline.GetHandle()
    );

    vkCmdDraw(commandBuffer, 3U, 1U, 0U, 0U);
    vkCmdEndRenderPass(commandBuffer);

    // The render pass leaves the image in TRANSFER_SRC_OPTIMAL.
    if (!Check(
        colorImage.RecordCopyToBuffer(
            commandBuffer,
            readbackBuffer,
            0U,
            error
        ),
        "Rendered image copy to the readback buffer should be recordable."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.End(commandBuffer, error),
        "Graphics command buffer end should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanFence renderFence;

    if (!Check(
        renderFence.Initialize(context, false, error),
        "Render completion fence creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const std::array<VkCommandBuffer, 1U> submitBuffers{
        commandBuffer
    };

    if (!Check(
        context.Submit(
            submitBuffers,
            std::span<const VkSemaphore>{},
            std::span<const VkPipelineStageFlags>{},
            std::span<const VkSemaphore>{},
            renderFence.GetHandle(),
            error
        ),
        "Graphics command buffer submission should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        renderFence.Wait(
            std::numeric_limits<std::uint64_t>::max(),
            error
        ),
        "Graphics fence should signal after the draw and image copy."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    std::vector<std::byte> pixels(
        static_cast<std::size_t>(imageByteCount)
    );

    if (!Check(
        readbackBuffer.Read(
            0U,
            std::span<std::byte>(pixels),
            error
        ),
        "Rendered pixels should be readable from host memory."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // The fragment shader outputs (1.0, 0.25, 0.125, 1.0).
    // UNORM8 conversion should produce approximately (255, 64, 32, 255).
    const std::size_t center = PixelOffset(width / 2U, height / 2U, width);

    const unsigned int centerRed = Channel(pixels, center);
    const unsigned int centerGreen = Channel(pixels, center + 1U);
    const unsigned int centerBlue = Channel(pixels, center + 2U);
    const unsigned int centerAlpha = Channel(pixels, center + 3U);

    if (!Check(
        centerRed >= 250U &&
        centerGreen >= 62U && centerGreen <= 65U &&
        centerBlue >= 30U && centerBlue <= 33U &&
        centerAlpha >= 250U,
        "Center pixel should contain the triangle fragment shader color."
    ))
    {
        std::cerr
            << "Center RGBA = ("
            << centerRed << ", "
            << centerGreen << ", "
            << centerBlue << ", "
            << centerAlpha << ")\n";
        return EXIT_FAILURE;
    }

    // The top-left pixel is outside the triangle and should retain the clear.
    const std::size_t corner = PixelOffset(0U, 0U, width);

    const unsigned int cornerRed = Channel(pixels, corner);
    const unsigned int cornerGreen = Channel(pixels, corner + 1U);
    const unsigned int cornerBlue = Channel(pixels, corner + 2U);
    const unsigned int cornerAlpha = Channel(pixels, corner + 3U);

    if (!Check(
        cornerRed <= 8U &&
        cornerGreen <= 10U &&
        cornerBlue <= 12U &&
        cornerAlpha >= 250U,
        "A pixel outside the triangle should retain the render-pass clear color."
    ))
    {
        std::cerr
            << "Corner RGBA = ("
            << cornerRed << ", "
            << cornerGreen << ", "
            << cornerBlue << ", "
            << cornerAlpha << ")\n";
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Vulkan graphics pipeline creation, offscreen triangle draw, "
           "and RGBA image readback. Center pixel = ("
        << centerRed << ", "
        << centerGreen << ", "
        << centerBlue << ", "
        << centerAlpha << ").\n";

    return EXIT_SUCCESS;
}
