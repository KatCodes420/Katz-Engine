#include <Katz/Render/VulkanBuffer.hpp>
#include <Katz/Render/VulkanCommand.hpp>
#include <Katz/Render/VulkanImage.hpp>
#include <Katz/Render/VulkanSampler.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <vector>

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
}

int main()
{
    using namespace Katz::Render;

    std::string error;

    VulkanContext context;
    VulkanContextDesc contextDesc;
    contextDesc.applicationName = "Katz Vulkan Image Tests";
    contextDesc.engineName = "Katz Engine";

    if (!Check(
        context.Initialize(contextDesc, error),
        "Vulkan context initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Child resources are declared after context and therefore destroyed
    // before it.
    VulkanCommandPool commandPool;

    if (!Check(
        commandPool.Initialize(
            context,
            VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            error
        ),
        "Image test command pool creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    std::vector<VkCommandBuffer> commandBuffers;

    if (!Check(
        commandPool.AllocatePrimary(1U, commandBuffers, error),
        "Image test command buffer allocation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    constexpr std::uint32_t width = 4U;
    constexpr std::uint32_t height = 4U;
    constexpr std::size_t pixelBytes =
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) * 4U;

    std::array<std::byte, pixelBytes> pixels{};

    for (std::size_t index = 0U; index < pixels.size(); ++index)
    {
        pixels[index] = static_cast<std::byte>(
            (index * 37U + 11U) & 0xFFU
        );
    }

    VulkanBufferDesc stagingDesc;
    stagingDesc.size = static_cast<VkDeviceSize>(pixelBytes);
    stagingDesc.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    stagingDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    stagingDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    VulkanBuffer stagingBuffer;

    if (!Check(
        stagingBuffer.Initialize(context, stagingDesc, error),
        "Image staging buffer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        stagingBuffer.Write(0U, pixels, error),
        "Writing texture pixels to staging buffer should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanImageDesc imageDesc;
    imageDesc.extent = {width, height, 1U};
    imageDesc.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageDesc.usage =
        VK_IMAGE_USAGE_TRANSFER_DST_BIT |
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT;
    imageDesc.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    imageDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    imageDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    VulkanImage image;

    if (!Check(
        image.Initialize(context, imageDesc, error),
        "RGBA Vulkan image creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        image.IsInitialized() &&
        image.GetHandle() != VK_NULL_HANDLE &&
        image.GetMemory() != VK_NULL_HANDLE &&
        image.GetView() != VK_NULL_HANDLE,
        "Vulkan image, memory, and image view handles should be valid."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        image.GetExtent().width == width &&
        image.GetExtent().height == height &&
        image.GetFormat() == VK_FORMAT_R8G8B8A8_UNORM,
        "Image metadata should match the requested description."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !image.RecordCopyFromBuffer(
            commandBuffers[0],
            stagingBuffer,
            4U,
            error
        ),
        "Image copy should reject a staging buffer that is too small."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanBufferDesc readbackDesc;
    readbackDesc.size = static_cast<VkDeviceSize>(pixelBytes);
    readbackDesc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    readbackDesc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    readbackDesc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
        VK_MEMORY_PROPERTY_HOST_CACHED_BIT;

    VulkanBuffer readbackBuffer;

    if (!Check(
        readbackBuffer.Initialize(context, readbackDesc, error),
        "Image readback buffer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.Begin(
            commandBuffers[0],
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            error
        ),
        "Image transfer command buffer should begin recording."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        image.RecordLayoutTransition(
            commandBuffers[0],
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            error
        ),
        "Image should transition from undefined to transfer destination."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        image.RecordCopyFromBuffer(
            commandBuffers[0],
            stagingBuffer,
            0U,
            error
        ),
        "Staging buffer should copy into the image."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        image.RecordLayoutTransition(
            commandBuffers[0],
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            error
        ),
        "Image should transition from transfer destination to transfer source."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        image.RecordCopyToBuffer(
            commandBuffers[0],
            readbackBuffer,
            0U,
            error
        ),
        "Image should copy into the readback buffer."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        image.RecordLayoutTransition(
            commandBuffers[0],
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            error
        ),
        "Image should transition to shader-read-only layout."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        !image.RecordLayoutTransition(
            commandBuffers[0],
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            error
        ),
        "Unsupported image layout transitions should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        commandPool.End(commandBuffers[0], error),
        "Image transfer command buffer should end recording."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanFence fence;

    if (!Check(
        fence.Initialize(context, false, error),
        "Image transfer fence creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    const std::span<const VkSemaphore> noSemaphores{};
    const std::span<const VkPipelineStageFlags> noStages{};

    const std::array<VkCommandBuffer, 1U> submitBuffers{
        commandBuffers[0]
    };

    if (!Check(
        context.Submit(
            submitBuffers,
            noSemaphores,
            noStages,
            noSemaphores,
            fence.GetHandle(),
            error
        ),
        "Texture upload and readback command submission should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        fence.Wait(5'000'000'000ULL, error),
        "Image transfer commands should complete."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    std::array<std::byte, pixelBytes> result{};

    if (!Check(
        readbackBuffer.Read(0U, result, error),
        "Reading image pixels back from Vulkan should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        result == pixels,
        "Image readback must exactly match the uploaded RGBA pixels."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanSamplerDesc samplerDesc;
    samplerDesc.minFilter = VK_FILTER_NEAREST;
    samplerDesc.magFilter = VK_FILTER_NEAREST;
    samplerDesc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerDesc.addressU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerDesc.addressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerDesc.addressW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;

    VulkanSampler sampler;

    if (!Check(
        sampler.Initialize(context, samplerDesc, error),
        "Vulkan sampler creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        sampler.IsInitialized() &&
        sampler.GetHandle() != VK_NULL_HANDLE &&
        sampler.IsCompatibleWith(context),
        "Vulkan sampler should expose a valid compatible handle."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanSamplerDesc invalidSamplerDesc = samplerDesc;
    invalidSamplerDesc.minLod = 2.0F;
    invalidSamplerDesc.maxLod = 1.0F;

    VulkanSampler invalidSampler;

    if (!Check(
        !invalidSampler.Initialize(context, invalidSamplerDesc, error),
        "Invalid sampler LOD range should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanImageDesc invalidImageDesc = imageDesc;
    invalidImageDesc.extent.width = 0U;

    VulkanImage invalidImage;

    if (!Check(
        !invalidImage.Initialize(context, invalidImageDesc, error),
        "Zero-width Vulkan images must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Vulkan images, views, transitions, texture upload, "
                 "readback, and samplers.\n";

    return EXIT_SUCCESS;
}
