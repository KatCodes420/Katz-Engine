#include <Katz/Render/VulkanBufferRegistry.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <string>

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
}

int main()
{
    using namespace Katz::Render;

    std::string error;

    VulkanContext context;
    VulkanContextDesc contextDesc{};
    contextDesc.applicationName = "Katz Vulkan Buffer Registry Tests";

    if (!CheckOperation(
        context.Initialize(contextDesc, error),
        error,
        "Vulkan context initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanBufferRegistry registry;

    if (!CheckOperation(
        registry.Initialize(context, 1024U, error),
        error,
        "Vulkan buffer registry initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        registry.IsInitialized() &&
        registry.GetActiveBufferCount() == 0U,
        "Initialized registry should initially contain no active buffers."
    ))
    {
        return EXIT_FAILURE;
    }

    constexpr std::array<std::byte, 8U> initialData{
        std::byte{0x10},
        std::byte{0x20},
        std::byte{0x30},
        std::byte{0x40},
        std::byte{0x50},
        std::byte{0x60},
        std::byte{0x70},
        std::byte{0x80}
    };

    BufferDesc desc{};
    desc.sizeBytes = 64U;
    desc.usage = BufferUsage::Vertex;

    const BufferCreateResult created =
        registry.CreateBuffer(desc, initialData);

    if (!Check(
        created.Succeeded(),
        "Vertex buffer creation with initial data should succeed."
    ))
    {
        std::cerr << created.error << '\n';
        return EXIT_FAILURE;
    }

    const BufferHandle originalHandle = created.handle;

    if (!Check(
        registry.IsBufferValid(originalHandle) &&
        registry.GetActiveBufferCount() == 1U,
        "Created buffer handle should be valid and counted."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto storedDesc = registry.GetBufferDesc(originalHandle);

    if (!Check(
        storedDesc.has_value() &&
        storedDesc->sizeBytes == desc.sizeBytes &&
        storedDesc->usage == BufferUsage::Vertex &&
        storedDesc->dynamic == desc.dynamic,
        "Buffer description should be preserved."
    ))
    {
        return EXIT_FAILURE;
    }

    VulkanBuffer* nativeBuffer =
        registry.GetNativeBuffer(originalHandle);

    if (!Check(
        nativeBuffer != nullptr &&
        nativeBuffer->IsInitialized() &&
        nativeBuffer->GetSize() == desc.sizeBytes &&
        (nativeBuffer->GetUsage() &
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) != 0U,
        "Registry should expose a valid native vertex buffer."
    ))
    {
        return EXIT_FAILURE;
    }

    std::array<std::byte, initialData.size()> initialReadback{};

    if (!CheckOperation(
        nativeBuffer->Read(0U, initialReadback, error),
        error,
        "Initial data should be readable from the native buffer."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        initialReadback == initialData,
        "Initial buffer data should match exactly."
    ))
    {
        return EXIT_FAILURE;
    }

    constexpr std::array<std::byte, 4U> updateData{
        std::byte{0xA1},
        std::byte{0xB2},
        std::byte{0xC3},
        std::byte{0xD4}
    };

    if (!CheckOperation(
        registry.WriteBuffer(originalHandle, 16U, updateData, error),
        error,
        "Writing through the RHI buffer handle should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    std::array<std::byte, updateData.size()> updateReadback{};

    if (!CheckOperation(
        nativeBuffer->Read(16U, updateReadback, error),
        error,
        "Updated buffer range should be readable."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        updateReadback == updateData,
        "Updated buffer bytes should match the written data."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.WriteBuffer(
            originalHandle,
            63U,
            updateData,
            error
        ),
        "Writes exceeding buffer capacity must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    // Invalid descriptions must not consume registry slots.
    {
        BufferDesc invalidDesc{};
        invalidDesc.sizeBytes = 1025U;
        invalidDesc.usage = BufferUsage::Vertex;

        const BufferCreateResult invalid =
            registry.CreateBuffer(invalidDesc);

        if (!Check(
            !invalid.Succeeded() &&
            registry.GetActiveBufferCount() == 1U,
            "Buffers exceeding the configured size limit must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        BufferDesc invalidDesc{};
        invalidDesc.sizeBytes = 16U;
        invalidDesc.usage = static_cast<BufferUsage>(0xFFU);

        const BufferCreateResult invalid =
            registry.CreateBuffer(invalidDesc);

        if (!Check(
            !invalid.Succeeded() &&
            registry.GetActiveBufferCount() == 1U,
            "Unknown buffer usage values must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    {
        BufferDesc invalidDesc{};
        invalidDesc.sizeBytes = 4U;
        invalidDesc.usage = BufferUsage::Vertex;

        const std::array<std::byte, 8U> tooMuchData{};

        const BufferCreateResult invalid =
            registry.CreateBuffer(invalidDesc, tooMuchData);

        if (!Check(
            !invalid.Succeeded() &&
            registry.GetActiveBufferCount() == 1U,
            "Initial data larger than buffer capacity must be rejected."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    // Release and reuse the slot with a new generation.
    if (!CheckOperation(
        registry.DestroyBuffer(originalHandle, error),
        error,
        "Destroying a valid buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.IsBufferValid(originalHandle) &&
        registry.GetNativeBuffer(originalHandle) == nullptr &&
        registry.GetActiveBufferCount() == 0U,
        "Destroyed buffer handle should become invalid."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.DestroyBuffer(originalHandle, error),
        "Destroying a stale buffer handle must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    BufferDesc replacementDesc{};
    replacementDesc.sizeBytes = 32U;
    replacementDesc.usage = BufferUsage::Index;

    const BufferCreateResult replacement =
        registry.CreateBuffer(replacementDesc);

    if (!Check(
        replacement.Succeeded(),
        "Creating a replacement buffer should succeed."
    ))
    {
        std::cerr << replacement.error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        replacement.handle.index == originalHandle.index &&
        replacement.handle.generation != originalHandle.generation &&
        registry.IsBufferValid(replacement.handle) &&
        !registry.IsBufferValid(originalHandle),
        "Reused buffer slot must receive a new generation."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        (registry.GetNativeBuffer(replacement.handle)->GetUsage() &
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT) != 0U,
        "Index buffers must map to Vulkan index buffer usage."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !registry.WriteBuffer(originalHandle, 0U, updateData, error),
        "Stale handles must not write into a reused slot."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        registry.DestroyBuffer(replacement.handle, error),
        error,
        "Destroying the replacement buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    registry.Shutdown();

    if (!Check(
        !registry.IsInitialized() &&
        !registry.IsBufferValid(replacement.handle) &&
        registry.GetActiveBufferCount() == 0U,
        "Registry shutdown should release all buffers and invalidate handles."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Vulkan RHI buffer registry, initial uploads, writes, "
           "usage mapping, capacity validation, generation handles, "
           "and resource lifetime.\n";

    return EXIT_SUCCESS;
}
