#include <Katz/Render/VulkanBuffer.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <utility>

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
    contextDesc.applicationName = "Katz Vulkan Buffer Tests";
    contextDesc.engineName = "Katz Engine";

    if (!Check(
        context.Initialize(contextDesc, error),
        "Vulkan context initialization should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    VulkanBufferDesc desc;
    desc.size = 256U;
    desc.usage =
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
        VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    desc.requiredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    desc.preferredMemoryProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
        VK_MEMORY_PROPERTY_HOST_CACHED_BIT;

    VulkanBuffer buffer;

    if (!Check(
        buffer.Initialize(context, desc, error),
        "Host-visible Vulkan buffer creation should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        buffer.IsInitialized() &&
        buffer.GetHandle() != VK_NULL_HANDLE &&
        buffer.GetMemory() != VK_NULL_HANDLE,
        "Created buffer and memory handles should be valid."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        buffer.GetSize() == desc.size &&
        buffer.GetAllocationSize() >= desc.size,
        "Buffer size and allocation size should be reported correctly."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        buffer.IsHostVisible(),
        "Selected memory type must be host visible."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::array<std::byte, 16U> uploadData{
        std::byte{0x10}, std::byte{0x21},
        std::byte{0x32}, std::byte{0x43},
        std::byte{0x54}, std::byte{0x65},
        std::byte{0x76}, std::byte{0x87},
        std::byte{0x98}, std::byte{0xA9},
        std::byte{0xBA}, std::byte{0xCB},
        std::byte{0xDC}, std::byte{0xED},
        std::byte{0xFE}, std::byte{0x0F}
    };

    constexpr VkDeviceSize uploadOffset = 13U;

    if (!Check(
        buffer.Write(uploadOffset, uploadData, error),
        "Writing data into the Vulkan buffer should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        !buffer.IsMapped(),
        "Write should release a mapping it created temporarily."
    ))
    {
        return EXIT_FAILURE;
    }

    std::array<std::byte, uploadData.size()> readback{};

    if (!Check(
        buffer.Read(uploadOffset, readback, error),
        "Reading buffer contents should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        readback == uploadData,
        "Readback data must match the uploaded bytes."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !buffer.Write(
            desc.size - 2U,
            uploadData,
            error
        ),
        "Writes exceeding buffer capacity must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !buffer.Read(
            desc.size - 2U,
            readback,
            error
        ),
        "Reads exceeding buffer capacity must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    // Explicit mapping remains active until the caller unmaps.
    void* mapped = nullptr;

    if (!Check(
        buffer.Map(mapped, error) &&
        mapped != nullptr &&
        buffer.IsMapped(),
        "Explicit buffer mapping should succeed."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    void* const originalMapped = mapped;

    if (!Check(
        !buffer.Map(mapped, error) &&
        mapped == originalMapped &&
        buffer.IsMapped(),
        "A rejected duplicate mapping must preserve the original mapping."
    ))
    {
        return EXIT_FAILURE;
    }

    const std::array<std::byte, 4U> directData{
        std::byte{0xA1},
        std::byte{0xB2},
        std::byte{0xC3},
        std::byte{0xD4}
    };

    auto* mappedBytes = static_cast<std::byte*>(mapped);

    for (std::size_t index = 0U; index < directData.size(); ++index)
    {
        mappedBytes[index] = directData[index];
    }

    buffer.Unmap();

    if (!Check(
        !buffer.IsMapped(),
        "Explicit unmapping should clear mapping state."
    ))
    {
        return EXIT_FAILURE;
    }

    std::array<std::byte, directData.size()> directReadback{};

    if (!Check(
        buffer.Read(0U, directReadback, error) &&
        directReadback == directData,
        "Explicit mapped writes should be visible to subsequent readback."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    // Empty operations are harmless no-ops when the offset is valid.
    const std::span<const std::byte> emptyInput;
    const std::span<std::byte> emptyOutput;

    if (!Check(
        buffer.Write(desc.size, emptyInput, error) &&
        buffer.Read(desc.size, emptyOutput, error),
        "Empty buffer operations at the end offset should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    // Move ownership without changing the Vulkan allocation.
    VulkanBuffer movedBuffer(std::move(buffer));

    if (!Check(
        movedBuffer.IsInitialized() &&
        !buffer.IsInitialized(),
        "Move construction should transfer Vulkan buffer ownership."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        movedBuffer.Read(uploadOffset, readback, error) &&
        readback == uploadData,
        "Moved Vulkan buffer should preserve its contents."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    movedBuffer.Shutdown();

    if (!Check(
        !movedBuffer.IsInitialized(),
        "Explicit buffer shutdown should release the resource."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanBufferDesc invalidDesc = desc;
    invalidDesc.size = 0U;

    VulkanBuffer invalidBuffer;

    if (!Check(
        !invalidBuffer.Initialize(context, invalidDesc, error),
        "Zero-size Vulkan buffers must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    invalidDesc = desc;
    invalidDesc.usage = 0U;

    if (!Check(
        !invalidBuffer.Initialize(context, invalidDesc, error),
        "Vulkan buffers with no usage flags must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Vulkan buffer allocation, mapping, upload, "
                 "readback and ownership.\n";

    return EXIT_SUCCESS;
}
