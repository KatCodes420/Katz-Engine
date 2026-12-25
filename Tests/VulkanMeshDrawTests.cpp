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
    contextDesc.applicationName = "Katz Vulkan Mesh Draw Tests";

    if (!CheckOperation(
        context.Initialize(contextDesc, error),
        error,
        "Vulkan context initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Load and create the vertex and fragment shaders.
    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADER_DIR
    };

    if (!CheckOperation(
        LoadSpirv(
            shaderDirectory / "indexed_triangle.vert.spv",
            vertexSpirv,
            error
        ),
        error,
        "Indexed vertex shader should load."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        LoadSpirv(
            shaderDirectory / "offscreen_triangle.frag.spv",
            fragmentSpirv,
            error
        ),
        error,
        "Fragment shader should load."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanShaderModule vertexShader;
    VulkanShaderModule fragmentShader;

    if (!CheckOperation(
        vertexShader.Initialize(context, vertexSpirv, error),
        error,
        "Indexed vertex shader module creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        fragmentShader.Initialize(context, fragmentSpirv, error),
        error,
        "Fragment shader module creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Three 2D triangle vertices, uploaded into a real Vulkan vertex buffer.
    constexpr std::array<float, 6U> vertices{
        -0.75F, -0.75F,
         0.75F, -0.75F,
         0.00F,  0.75F
    };

    constexpr std::array<std::uint16_t, 3U> indices16{
        0U, 1U, 2U
    };

    constexpr std::array<std::uint32_t, 3U> indices32{
        0U, 1U, 2U
    };

    VulkanBuffer vertexBuffer;
    VulkanBufferDesc vertexBufferDesc{};
    vertexBufferDesc.size = sizeof(vertices);
    vertexBufferDesc.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    vertexBufferDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    vertexBufferDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!CheckOperation(
        vertexBuffer.Initialize(context, vertexBufferDesc, error),
        error,
        "Vertex buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        vertexBuffer.Write(
            0U,
            std::as_bytes(std::span{vertices}),
            error
        ),
        error,
        "Vertex data upload should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanBuffer indexBuffer16;
    VulkanBufferDesc indexBuffer16Desc{};
    indexBuffer16Desc.size = sizeof(indices16);
    indexBuffer16Desc.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    indexBuffer16Desc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    indexBuffer16Desc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!CheckOperation(
        indexBuffer16.Initialize(context, indexBuffer16Desc, error),
        error,
        "16-bit index buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        indexBuffer16.Write(
            0U,
            std::as_bytes(std::span{indices16}),
            error
        ),
        error,
        "16-bit index upload should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanBuffer indexBuffer32;
    VulkanBufferDesc indexBuffer32Desc{};
    indexBuffer32Desc.size = sizeof(indices32);
    indexBuffer32Desc.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    indexBuffer32Desc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    indexBuffer32Desc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!CheckOperation(
        indexBuffer32.Initialize(context, indexBuffer32Desc, error),
        error,
        "32-bit index buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        indexBuffer32.Write(
            0U,
            std::as_bytes(std::span{indices32}),
            error
        ),
        error,
        "32-bit index upload should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Configure the offscreen color target.
    VulkanImage colorImage;
    VulkanImageDesc imageDesc{};
    imageDesc.extent = {width, height, 1U};
    imageDesc.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageDesc.usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    imageDesc.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    if (!CheckOperation(
        colorImage.Initialize(context, imageDesc, error),
        error,
        "Offscreen color image creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanRenderPass renderPass;
    VulkanRenderPassDesc renderPassDesc{};
    renderPassDesc.colorFormat = imageDesc.format;
    renderPassDesc.colorLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    renderPassDesc.colorStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
    renderPassDesc.colorInitialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    renderPassDesc.colorFinalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

    if (!CheckOperation(
        renderPass.Initialize(context, renderPassDesc, error),
        error,
        "Offscreen render pass creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::array<VkImageView, 1U> attachments{
        colorImage.GetView()
    };

    VulkanFramebuffer framebuffer;

    if (!CheckOperation(
        framebuffer.Initialize(
            context,
            renderPass,
            attachments,
            {width, height},
            1U,
            error
        ),
        error,
        "Offscreen framebuffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Pipeline uses one Float32x2 vertex attribute at location zero.
    VulkanPipelineLayout pipelineLayout;
    VulkanPipelineLayoutDesc pipelineLayoutDesc{};

    if (!CheckOperation(
        pipelineLayout.Initialize(context, pipelineLayoutDesc, error),
        error,
        "Pipeline layout creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanGraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = &vertexShader;
    pipelineDesc.fragmentShader = &fragmentShader;
    pipelineDesc.layout = &pipelineLayout;
    pipelineDesc.renderPass = &renderPass;
    pipelineDesc.topology = PrimitiveTopology::TriangleList;
    pipelineDesc.vertexInput.strideBytes =
        static_cast<std::uint32_t>(2U * sizeof(float));
    pipelineDesc.vertexInput.attributes.push_back({
        0U,
        VertexAttributeFormat::Float32x2,
        0U
    });
    pipelineDesc.rasterization.polygonMode = PolygonMode::Fill;
    pipelineDesc.rasterization.cullMode = CullMode::None;
    pipelineDesc.depthState.testEnable = false;
    pipelineDesc.depthState.writeEnable = false;
    pipelineDesc.colorBlend.enabled = false;

    VulkanGraphicsPipeline pipeline;

    if (!CheckOperation(
        pipeline.Initialize(context, pipelineDesc, error),
        error,
        "Indexed triangle graphics pipeline creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanBuffer readbackBuffer;
    VulkanBufferDesc readbackDesc{};
    readbackDesc.size = imageByteCount;
    readbackDesc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    readbackDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    readbackDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!CheckOperation(
        readbackBuffer.Initialize(context, readbackDesc, error),
        error,
        "Image readback buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanCommandPool commandPool;

    if (!CheckOperation(
        commandPool.Initialize(
            context,
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
            error
        ),
        error,
        "Graphics command pool creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    std::vector<VkCommandBuffer> commandBuffers;

    if (!CheckOperation(
        commandPool.AllocatePrimary(1U, commandBuffers, error),
        error,
        "Primary command buffer allocation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const VkCommandBuffer commandBuffer = commandBuffers.front();

    if (!CheckOperation(
        commandPool.Begin(
            commandBuffer,
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            error
        ),
        error,
        "Command buffer begin should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Reject invalid resource usage and offsets without recording Vulkan
    // binding commands.
    if (!Check(
        !commandPool.BindVertexBuffer(
            commandBuffer,
            indexBuffer16,
            0U,
            error
        ),
        "Index buffers must not be accepted as vertex buffers."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.BindVertexBuffer(
            commandBuffer,
            vertexBuffer,
            vertexBuffer.GetSize(),
            error
        ),
        "Vertex buffer offset at the end of the buffer must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.BindIndexBuffer(
            commandBuffer,
            vertexBuffer,
            0U,
            IndexType::UInt16,
            error
        ),
        "Vertex buffers must not be accepted as index buffers."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.BindIndexBuffer(
            commandBuffer,
            indexBuffer16,
            1U,
            IndexType::UInt16,
            error
        ),
        "Misaligned 16-bit index buffer offsets must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        commandPool.BindVertexBuffer(
            commandBuffer,
            vertexBuffer,
            0U,
            error
        ),
        error,
        "Vertex buffer binding should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        commandPool.BindIndexBuffer(
            commandBuffer,
            indexBuffer16,
            0U,
            IndexType::UInt16,
            error
        ),
        error,
        "16-bit index buffer binding should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Zero counts and out-of-range index ranges must not reach Vulkan.
    if (!Check(
        !commandPool.Draw(
            commandBuffer,
            0U,
            1U,
            0U,
            0U,
            error
        ),
        "Zero-vertex draws must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.DrawIndexed(
            commandBuffer,
            0U,
            1U,
            0U,
            0,
            0U,
            error
        ),
        "Zero-index draws must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.DrawIndexed(
            commandBuffer,
            4U,
            1U,
            0U,
            0,
            0U,
            error
        ),
        "Indexed draw exceeding the 16-bit index buffer must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.DrawIndexed(
            commandBuffer,
            2U,
            1U,
            2U,
            0,
            0U,
            error
        ),
        "Indexed draw whose starting range exceeds the remaining index data must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.BindIndexBuffer(
            commandBuffer,
            indexBuffer32,
            2U,
            IndexType::UInt32,
            error
        ),
        "Misaligned 32-bit index buffer offsets must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    // Record the render pass and both draw forms.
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
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;

    VkRect2D scissor{};
    scissor.extent = {width, height};

    vkCmdSetViewport(commandBuffer, 0U, 1U, &viewport);
    vkCmdSetScissor(commandBuffer, 0U, 1U, &scissor);

    vkCmdBindPipeline(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipeline.GetHandle()
    );

    // Non-indexed draw.
    if (!CheckOperation(
        commandPool.Draw(
            commandBuffer,
            3U,
            1U,
            0U,
            0U,
            error
        ),
        error,
        "Non-indexed draw recording should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Bind and draw with 32-bit indices.
    if (!CheckOperation(
        commandPool.BindIndexBuffer(
            commandBuffer,
            indexBuffer32,
            0U,
            IndexType::UInt32,
            error
        ),
        error,
        "32-bit index buffer binding should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        commandPool.DrawIndexed(
            commandBuffer,
            3U,
            1U,
            0U,
            0,
            0U,
            error
        ),
        error,
        "32-bit indexed draw recording should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Rebind and draw with 16-bit indices.
    if (!CheckOperation(
        commandPool.BindIndexBuffer(
            commandBuffer,
            indexBuffer16,
            0U,
            IndexType::UInt16,
            error
        ),
        error,
        "16-bit index buffer rebinding should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        commandPool.DrawIndexed(
            commandBuffer,
            3U,
            1U,
            0U,
            0,
            0U,
            error
        ),
        error,
        "16-bit indexed draw recording should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    vkCmdEndRenderPass(commandBuffer);

    if (!CheckOperation(
        colorImage.RecordCopyToBuffer(
            commandBuffer,
            readbackBuffer,
            0U,
            error
        ),
        error,
        "Rendered image copy should be recordable."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        commandPool.End(commandBuffer, error),
        error,
        "Command buffer end should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !commandPool.Draw(
            commandBuffer,
            3U,
            1U,
            0U,
            0U,
            error
        ),
        "Draw commands must be rejected after command buffer recording ends."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanFence fence;

    if (!CheckOperation(
        fence.Initialize(context, false, error),
        error,
        "Render fence creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::array<VkCommandBuffer, 1U> submitBuffers{
        commandBuffer
    };

    if (!CheckOperation(
        context.Submit(
            submitBuffers,
            std::span<const VkSemaphore>{},
            std::span<const VkPipelineStageFlags>{},
            std::span<const VkSemaphore>{},
            fence.GetHandle(),
            error
        ),
        error,
        "Mesh draw command submission should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        fence.Wait(
            std::numeric_limits<std::uint64_t>::max(),
            error
        ),
        error,
        "Mesh draw completion fence should signal."
    ))
    {
        return EXIT_FAILURE;
    }

    std::vector<std::byte> pixels(
        static_cast<std::size_t>(imageByteCount)
    );

    if (!CheckOperation(
        readbackBuffer.Read(
            0U,
            std::span<std::byte>(pixels),
            error
        ),
        error,
        "Rendered mesh pixels should be readable."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::size_t center = PixelOffset(
        width / 2U,
        height / 2U,
        width
    );

    const unsigned int red = Channel(pixels, center);
    const unsigned int green = Channel(pixels, center + 1U);
    const unsigned int blue = Channel(pixels, center + 2U);
    const unsigned int alpha = Channel(pixels, center + 3U);

    if (!Check(
        red >= 250U &&
        green >= 62U && green <= 65U &&
        blue >= 30U && blue <= 33U &&
        alpha >= 250U,
        "Indexed mesh draw should produce the expected center pixel."
    ))
    {
        std::cerr
            << "Center RGBA = ("
            << red << ", " << green << ", "
            << blue << ", " << alpha << ")\n";
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Vulkan vertex/index buffer binding, non-indexed drawing, "
           "16-bit and 32-bit indexed drawing, bounds validation, and "
           "offscreen mesh readback. Center pixel = ("
        << red << ", " << green << ", " << blue << ", " << alpha << ").\n";

    return EXIT_SUCCESS;
}
