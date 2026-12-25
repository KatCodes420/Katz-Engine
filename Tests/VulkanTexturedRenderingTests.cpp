#include <Katz/Render/VulkanBuffer.hpp>
#include <Katz/Render/VulkanCommand.hpp>
#include <Katz/Render/VulkanDescriptor.hpp>
#include <Katz/Render/VulkanGraphicsPipeline.hpp>
#include <Katz/Render/VulkanImage.hpp>
#include <Katz/Render/VulkanPipelineLayout.hpp>
#include <Katz/Render/VulkanRenderPass.hpp>
#include <Katz/Render/VulkanSampler.hpp>
#include <Katz/Render/VulkanShaderModule.hpp>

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
    contextDesc.applicationName = "Katz Vulkan Textured Rendering Tests";
    contextDesc.engineName = "Katz Engine";

    if (!CheckOperation(
        context.Initialize(contextDesc, error),
        error,
        "Vulkan context initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Declare resources in dependency order. Reverse destruction then keeps
    // descriptor layouts, buffers, images, render passes and the context
    // alive until their dependent objects have been destroyed.

    VulkanBuffer uniformBuffer;
    VulkanBuffer textureUploadBuffer;

    VulkanImage sampledTexture;
    VulkanImage colorImage;

    VulkanSampler sampler;

    VulkanRenderPass renderPass;
    VulkanFramebuffer framebuffer;

    VulkanDescriptorSetLayout descriptorLayout;
    VulkanDescriptorPool descriptorPool;
    VulkanDescriptorSet descriptorSet;

    VulkanPipelineLayout pipelineLayout;

    VulkanShaderModule vertexShader;
    VulkanShaderModule fragmentShader;

    VulkanGraphicsPipeline pipeline;

    VulkanBuffer readbackBuffer;
    VulkanCommandPool commandPool;
    VulkanFence renderFence;

    // Load the dedicated texture-sampling shader fixtures.
    const std::filesystem::path shaderDirectory{
        KATZ_TEST_SHADER_DIR
    };

    std::vector<std::uint32_t> vertexSpirv;
    std::vector<std::uint32_t> fragmentSpirv;

    if (!CheckOperation(
        LoadSpirv(
            shaderDirectory / "textured_triangle.vert.spv",
            vertexSpirv,
            error
        ),
        error,
        "Textured vertex SPIR-V should load."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        LoadSpirv(
            shaderDirectory / "textured_triangle.frag.spv",
            fragmentSpirv,
            error
        ),
        error,
        "Textured fragment SPIR-V should load."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        vertexShader.Initialize(context, vertexSpirv, error),
        error,
        "Textured vertex shader module creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        fragmentShader.Initialize(context, fragmentSpirv, error),
        error,
        "Textured fragment shader module creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Create a uniform buffer containing a deterministic color multiplier.
    const std::array<float, 4U> tint{
        0.5F, 0.5F, 0.5F, 1.0F
    };

    VulkanBufferDesc uniformDesc{};
    uniformDesc.size = sizeof(tint);
    uniformDesc.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    uniformDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    uniformDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!CheckOperation(
        uniformBuffer.Initialize(context, uniformDesc, error),
        error,
        "Uniform buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        uniformBuffer.Write(
            0U,
            std::as_bytes(std::span{tint}),
            error
        ),
        error,
        "Uniform tint upload should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Upload a known RGBA texel into a sampled Vulkan image.
    const std::array<std::byte, 4U> texel{
        std::byte{204U},
        std::byte{102U},
        std::byte{153U},
        std::byte{255U}
    };

    VulkanBufferDesc uploadDesc{};
    uploadDesc.size = texel.size();
    uploadDesc.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    uploadDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    uploadDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!CheckOperation(
        textureUploadBuffer.Initialize(context, uploadDesc, error),
        error,
        "Texture upload buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        textureUploadBuffer.Write(0U, texel, error),
        error,
        "Texture texel upload should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanImageDesc sampledImageDesc{};
    sampledImageDesc.extent = {1U, 1U, 1U};
    sampledImageDesc.format = VK_FORMAT_R8G8B8A8_UNORM;
    sampledImageDesc.usage =
        VK_IMAGE_USAGE_TRANSFER_DST_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT;
    sampledImageDesc.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    if (!CheckOperation(
        sampledTexture.Initialize(context, sampledImageDesc, error),
        error,
        "Sampled texture image creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanSamplerDesc samplerDesc{};
    samplerDesc.minFilter = VK_FILTER_NEAREST;
    samplerDesc.magFilter = VK_FILTER_NEAREST;
    samplerDesc.addressU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerDesc.addressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerDesc.addressW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;

    if (!CheckOperation(
        sampler.Initialize(context, samplerDesc, error),
        error,
        "Texture sampler creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Create the offscreen color attachment.
    VulkanImageDesc colorImageDesc{};
    colorImageDesc.extent = {width, height, 1U};
    colorImageDesc.format = VK_FORMAT_R8G8B8A8_UNORM;
    colorImageDesc.usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    colorImageDesc.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    if (!CheckOperation(
        colorImage.Initialize(context, colorImageDesc, error),
        error,
        "Offscreen color image creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanRenderPassDesc renderPassDesc{};
    renderPassDesc.colorFormat = colorImageDesc.format;
    renderPassDesc.colorLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    renderPassDesc.colorStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
    renderPassDesc.colorInitialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    renderPassDesc.colorFinalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

    if (!CheckOperation(
        renderPass.Initialize(context, renderPassDesc, error),
        error,
        "Textured offscreen render pass creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::array<VkImageView, 1U> attachments{
        colorImage.GetView()
    };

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
        "Textured offscreen framebuffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Set 0:
    //   binding 0: fragment uniform buffer
    //   binding 1: sampled image
    //   binding 2: sampler
    DescriptorSetLayoutDesc descriptorLayoutDesc{};
    descriptorLayoutDesc.bindings = {
        {
            0U,
            DescriptorResourceType::UniformBuffer,
            ShaderStageFlags::Fragment,
            1U
        },
        {
            1U,
            DescriptorResourceType::SampledTexture,
            ShaderStageFlags::Fragment,
            1U
        },
        {
            2U,
            DescriptorResourceType::Sampler,
            ShaderStageFlags::Fragment,
            1U
        }
    };

    if (!CheckOperation(
        descriptorLayout.Initialize(
            context,
            descriptorLayoutDesc,
            error
        ),
        error,
        "Textured descriptor set layout creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanDescriptorPoolDesc poolDesc{};
    poolDesc.maxSets = 1U;
    poolDesc.sizes = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1U},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1U},
        {VK_DESCRIPTOR_TYPE_SAMPLER, 1U}
    };

    if (!CheckOperation(
        descriptorPool.Initialize(context, poolDesc, error),
        error,
        "Textured descriptor pool creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        descriptorPool.Allocate(
            descriptorLayout,
            descriptorSet,
            error
        ),
        error,
        "Textured descriptor set allocation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        descriptorSet.WriteUniformBuffer(
            0U,
            0U,
            uniformBuffer,
            0U,
            sizeof(tint),
            error
        ),
        error,
        "Fragment uniform descriptor write should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        descriptorSet.WriteSampledImage(
            1U,
            0U,
            sampledTexture,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            error
        ),
        error,
        "Sampled image descriptor write should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        descriptorSet.WriteSampler(
            2U,
            0U,
            sampler,
            error
        ),
        error,
        "Sampler descriptor write should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Connect set 0 to the graphics pipeline layout.
    VulkanPipelineLayoutDesc pipelineLayoutDesc{};
    pipelineLayoutDesc.setLayouts.push_back(&descriptorLayout);

    if (!CheckOperation(
        pipelineLayout.Initialize(
            context,
            pipelineLayoutDesc,
            error
        ),
        error,
        "Textured pipeline layout creation should succeed."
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
    pipelineDesc.vertexInput.strideBytes = 0U;
    pipelineDesc.rasterization.polygonMode = PolygonMode::Fill;
    pipelineDesc.rasterization.cullMode = CullMode::None;
    pipelineDesc.depthState.testEnable = false;
    pipelineDesc.depthState.writeEnable = false;
    pipelineDesc.colorBlend.enabled = false;

    if (!CheckOperation(
        pipeline.Initialize(context, pipelineDesc, error),
        error,
        "Textured graphics pipeline creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Create a host-visible destination for the rendered RGBA pixels.
    VulkanBufferDesc readbackDesc{};
    readbackDesc.size = imageByteCount;
    readbackDesc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    readbackDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    readbackDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
        VK_MEMORY_PROPERTY_HOST_CACHED_BIT;

    if (!CheckOperation(
        readbackBuffer.Initialize(context, readbackDesc, error),
        error,
        "Rendered image readback buffer creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        commandPool.Initialize(
            context,
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
            error
        ),
        error,
        "Textured rendering command pool creation should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    std::vector<VkCommandBuffer> commandBuffers;

    if (!CheckOperation(
        commandPool.AllocatePrimary(1U, commandBuffers, error),
        error,
        "Textured rendering command buffer allocation should succeed."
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
        "Textured rendering command buffer should begin recording."
    ))
    {
        return EXIT_FAILURE;
    }

    // Upload the texture and transition it for fragment-shader sampling.
    if (!CheckOperation(
        sampledTexture.RecordLayoutTransition(
            commandBuffer,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            error
        ),
        error,
        "Sampled texture should transition to transfer destination."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        sampledTexture.RecordCopyFromBuffer(
            commandBuffer,
            textureUploadBuffer,
            0U,
            error
        ),
        error,
        "Texture upload buffer should copy into the image."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        sampledTexture.RecordLayoutTransition(
            commandBuffer,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            error
        ),
        error,
        "Sampled texture should transition to shader-read layout."
    ))
    {
        return EXIT_FAILURE;
    }

    VkClearValue clearValue{};
    clearValue.color.float32[0] = 0.0F;
    clearValue.color.float32[1] = 0.0F;
    clearValue.color.float32[2] = 0.0F;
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

    const VkDescriptorSet nativeSet = descriptorSet.GetHandle();

    vkCmdBindDescriptorSets(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipelineLayout.GetHandle(),
        0U,
        1U,
        &nativeSet,
        0U,
        nullptr
    );

    vkCmdDraw(commandBuffer, 3U, 1U, 0U, 0U);
    vkCmdEndRenderPass(commandBuffer);

    // The render pass leaves the color image in TRANSFER_SRC_OPTIMAL.
    if (!CheckOperation(
        colorImage.RecordCopyToBuffer(
            commandBuffer,
            readbackBuffer,
            0U,
            error
        ),
        error,
        "Rendered color image should copy to the readback buffer."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        commandPool.End(commandBuffer, error),
        error,
        "Textured rendering command buffer should end recording."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        renderFence.Initialize(context, false, error),
        error,
        "Textured rendering completion fence creation should succeed."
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
            renderFence.GetHandle(),
            error
        ),
        error,
        "Textured rendering command buffer submission should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        renderFence.Wait(
            std::numeric_limits<std::uint64_t>::max(),
            error
        ),
        error,
        "Textured rendering fence should signal."
    ))
    {
        return EXIT_FAILURE;
    }

    std::vector<std::byte> pixels(
        static_cast<std::size_t>(imageByteCount)
    );

    if (!CheckOperation(
        readbackBuffer.Read(0U, pixels, error),
        error,
        "Rendered textured pixels should be readable."
    ))
    {
        return EXIT_FAILURE;
    }

    // Sampled texel (204,102,153,255) multiplied by tint (0.5,0.5,0.5,1)
    // should produce approximately (102,51,77,255).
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
        red >= 100U && red <= 104U &&
        green >= 49U && green <= 53U &&
        blue >= 75U && blue <= 79U &&
        alpha >= 253U,
        "Center pixel should contain the sampled texture multiplied by the uniform tint."
    ))
    {
        std::cerr
            << "Center RGBA = ("
            << red << ", "
            << green << ", "
            << blue << ", "
            << alpha << ")\n";

        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Vulkan textured rendering, sampled image, sampler, "
        << "uniform descriptor and pixel readback.\n";

    return EXIT_SUCCESS;
}
