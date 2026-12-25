#include <Katz/Render/VulkanTextureRegistry.hpp>

#include <Katz/Render/VulkanBuffer.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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

    bool ReadBackRGBA(
        Katz::Render::VulkanContext& context,
        Katz::Render::VulkanImage& image,
        std::vector<std::byte>& pixels,
        std::string& error
    )
    {
        using namespace Katz::Render;

        const VkExtent3D extent = image.GetExtent();

        const VkDeviceSize byteCount =
            static_cast<VkDeviceSize>(extent.width) *
            static_cast<VkDeviceSize>(extent.height) * 4U;

        VulkanBuffer readback;
        VulkanBufferDesc readbackDesc{};
        readbackDesc.size = byteCount;
        readbackDesc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        readbackDesc.requiredMemoryProperties =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        readbackDesc.preferredMemoryProperties =
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
            VK_MEMORY_PROPERTY_HOST_CACHED_BIT;

        if (!readback.Initialize(context, readbackDesc, error))
        {
            return false;
        }

        VulkanCommandPool pool;
        if (!pool.Initialize(
            context,
            VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            error
        ))
        {
            return false;
        }

        std::vector<VkCommandBuffer> commands;
        if (!pool.AllocatePrimary(1U, commands, error))
        {
            return false;
        }

        const VkCommandBuffer command = commands.front();

        if (!pool.Begin(
            command,
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            error
        ))
        {
            return false;
        }

        if (!image.RecordLayoutTransition(
            command,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            error
        ))
        {
            return false;
        }

        if (!image.RecordLayoutTransition(
            command,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            error
        ))
        {
            return false;
        }

        if (!image.RecordCopyToBuffer(command, readback, 0U, error))
        {
            return false;
        }

        if (!image.RecordLayoutTransition(
            command,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            error
        ))
        {
            return false;
        }

        if (!pool.End(command, error))
        {
            return false;
        }

        VulkanFence fence;
        if (!fence.Initialize(context, false, error))
        {
            return false;
        }

        const std::array<VkCommandBuffer, 1U> submitBuffers{command};

        if (!context.Submit(
            submitBuffers,
            std::span<const VkSemaphore>{},
            std::span<const VkPipelineStageFlags>{},
            std::span<const VkSemaphore>{},
            fence.GetHandle(),
            error
        ))
        {
            return false;
        }

        if (!fence.Wait(UINT64_MAX, error))
        {
            return false;
        }

        pixels.resize(static_cast<std::size_t>(byteCount));

        return readback.Read(
            0U,
            std::span<std::byte>(pixels),
            error
        );
    }
}

int main()
{
    using namespace Katz::Render;

    std::string error;

    VulkanContext context;
    VulkanContextDesc contextDesc{};
    contextDesc.applicationName = "Katz Vulkan Texture Registry Tests";

    if (!CheckOperation(
        context.Initialize(contextDesc, error),
        error,
        "Vulkan context initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanTextureRegistry registry;

    if (!CheckOperation(
        registry.Initialize(context, 1024U, 16U, error),
        error,
        "Vulkan texture registry initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        registry.IsInitialized() &&
        registry.GetActiveTextureCount() == 0U,
        "New texture registry should be empty."
    ))
    {
        return EXIT_FAILURE;
    }

    TextureDesc desc{};
    desc.width = 4U;
    desc.height = 4U;
    desc.format = TextureFormat::RGBA8_UNorm;

    constexpr std::array<std::byte, 7U> partialInitialData{
        std::byte{0x11},
        std::byte{0x22},
        std::byte{0x33},
        std::byte{0x44},
        std::byte{0x55},
        std::byte{0x66},
        std::byte{0x77}
    };

    const TextureCreateResult created = registry.CreateTexture(
        desc,
        partialInitialData
    );

    if (!Check(
        created.Succeeded(),
        "RGBA texture creation and initial upload should succeed."
    ))
    {
        std::cerr << created.error << '\n';
        return EXIT_FAILURE;
    }

    const TextureHandle handle = created.handle;

    if (!Check(
        registry.IsTextureValid(handle) &&
        registry.GetActiveTextureCount() == 1U,
        "Created texture handle should be active and valid."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto storedDesc = registry.GetTextureDesc(handle);
    VulkanImage* image = registry.GetNativeImage(handle);

    if (!Check(
        storedDesc.has_value() &&
        storedDesc->width == desc.width &&
        storedDesc->height == desc.height &&
        storedDesc->format == desc.format &&
        image != nullptr &&
        image->IsInitialized() &&
        image->GetFormat() == VK_FORMAT_R8G8B8A8_UNORM &&
        image->GetView() != VK_NULL_HANDLE &&
        registry.GetCurrentLayout(handle) ==
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        "Texture metadata, native image, view, and layout should be valid."
    ))
    {
        return EXIT_FAILURE;
    }

    // Partial initial data must be followed by zero-filled bytes.
    std::vector<std::byte> pixels;

    if (!CheckOperation(
        ReadBackRGBA(context, *image, pixels, error),
        error,
        "Reading the initial texture upload back should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    std::vector<std::byte> expectedInitial(64U, std::byte{0});
    std::copy(
        partialInitialData.begin(),
        partialInitialData.end(),
        expectedInitial.begin()
    );

    if (!Check(
        pixels == expectedInitial,
        "Partial initial texture data should be zero-filled and preserved."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        registry.GetCurrentLayout(handle) ==
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        "Readback should restore the expected shader-read layout."
    ))
    {
        return EXIT_FAILURE;
    }

    // Full texture updates must replace the entire image contents.
    std::array<std::byte, 64U> updatedPixels{};

    for (std::size_t index = 0U; index < updatedPixels.size(); ++index)
    {
        updatedPixels[index] = static_cast<std::byte>(
            (index * 29U + 7U) & 0xFFU
        );
    }

    if (!CheckOperation(
        registry.WriteTexture(handle, updatedPixels, error),
        error,
        "Full Vulkan texture update should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        ReadBackRGBA(context, *image, pixels, error),
        error,
        "Reading the updated texture back should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        pixels == std::vector<std::byte>(
            updatedPixels.begin(),
            updatedPixels.end()
        ),
        "Texture readback should exactly match the updated pixels."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.WriteTexture(
            handle,
            std::span<const std::byte>(updatedPixels.data(), 16U),
            error
        ),
        "Partial texture updates must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.WriteTexture(
            TextureHandle{},
            updatedPixels,
            error
        ),
        "Invalid texture handles must not be writable."
    ))
    {
        return EXIT_FAILURE;
    }

    // Reference tracking protects resources owned by future render targets
    // and descriptor sets.
    if (!CheckOperation(
        registry.AcquireReference(handle, error),
        error,
        "Acquiring a texture reference should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        registry.GetReferenceCount(handle) == 1U &&
        !registry.DestroyTexture(handle, error),
        "Referenced textures must not be destroyable."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        registry.ReleaseReference(handle, error),
        error,
        "Releasing a texture reference should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.ReleaseReference(handle, error),
        "Releasing a texture reference twice must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    // Validate format and depth image mappings.
    {
        TextureDesc depthDesc{};
        depthDesc.width = 2U;
        depthDesc.height = 2U;
        depthDesc.format = TextureFormat::Depth32_Float;

        const TextureCreateResult depth =
            registry.CreateTexture(depthDesc);

        if (!Check(
            depth.Succeeded(),
            "Depth32 texture creation should succeed."
        ))
        {
            std::cerr << depth.error << '\n';
            return EXIT_FAILURE;
        }

        const VulkanImage* depthImage =
            registry.GetNativeImage(depth.handle);

        if (!Check(
            depthImage != nullptr &&
            depthImage->GetFormat() == VK_FORMAT_D32_SFLOAT &&
            depthImage->GetAspect() == VK_IMAGE_ASPECT_DEPTH_BIT &&
            registry.GetCurrentLayout(depth.handle) ==
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            "Depth32 texture should use the correct Vulkan format, aspect, and layout."
        ))
        {
            return EXIT_FAILURE;
        }

        if (!CheckOperation(
            registry.DestroyTexture(depth.handle, error),
            error,
            "Depth texture destruction should succeed."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    // A small bounded registry verifies dimension and byte limits.
    {
        VulkanTextureRegistry limited;

        if (!CheckOperation(
            limited.Initialize(context, 8U, 2U, error),
            error,
            "Limited texture registry initialization should succeed."
        ))
        {
            return EXIT_FAILURE;
        }

        TextureDesc tooLarge = desc;

        if (!Check(
            !limited.CreateTexture(tooLarge).Succeeded(),
            "Texture dimensions and byte limits must be enforced."
        ))
        {
            return EXIT_FAILURE;
        }

        TextureDesc invalid = desc;
        invalid.width = 0U;

        if (!Check(
            !limited.CreateTexture(invalid).Succeeded(),
            "Zero-sized textures must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }

        invalid = desc;
        invalid.format = static_cast<TextureFormat>(0xFFU);

        if (!Check(
            !limited.CreateTexture(invalid).Succeeded(),
            "Unknown texture formats must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    if (!CheckOperation(
        registry.DestroyTexture(handle, error),
        error,
        "Texture destruction should succeed after references are released."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.IsTextureValid(handle) &&
        registry.GetNativeImage(handle) == nullptr &&
        !registry.DestroyTexture(handle, error),
        "Destroyed texture handles must become invalid."
    ))
    {
        return EXIT_FAILURE;
    }

    const TextureCreateResult replacement = registry.CreateTexture(desc);

    if (!Check(
        replacement.Succeeded() &&
        replacement.handle.index == handle.index &&
        replacement.handle.generation != handle.generation &&
        !registry.IsTextureValid(handle) &&
        registry.IsTextureValid(replacement.handle),
        "Reused texture slots must receive a new generation."
    ))
    {
        std::cerr << replacement.error << '\n';
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        registry.DestroyTexture(replacement.handle, error),
        error,
        "Replacement texture destruction should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    registry.Shutdown();

    if (!Check(
        !registry.IsInitialized() &&
        registry.GetActiveTextureCount() == 0U &&
        !registry.IsTextureValid(replacement.handle),
        "Texture registry shutdown should release all images and invalidate handles."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Vulkan texture registry, format mapping, staging uploads, "
           "full updates, readback, depth images, limits, references, "
           "generation handles, and lifetime.\n";

    return EXIT_SUCCESS;
}
