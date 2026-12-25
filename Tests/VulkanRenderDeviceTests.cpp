#include <Katz/Render/VulkanRenderDevice.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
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
    VulkanRenderDevice device;

    if (!Check(
        !device.IsInitialized() &&
        device.GetBackend() == RenderBackend::Vulkan,
        "An uninitialized Vulkan device should report the Vulkan backend."
    ))
    {
        return EXIT_FAILURE;
    }

    RenderDeviceDesc deviceDesc{};
    deviceDesc.applicationName = "Katz Vulkan Render Device Tests";
    deviceDesc.maximumBufferBytes = 1024U;

    if (!CheckOperation(
        device.Initialize(deviceDesc, error),
        error,
        "Vulkan render device initialization should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        device.IsInitialized() &&
        device.FrameIndex() == 0U,
        "Initialized device should start at frame zero."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.Initialize(deviceDesc, error),
        "Initializing an already initialized device must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    constexpr std::array<std::uint32_t, 4U> vertexData{
        0x10203040U,
        0x50607080U,
        0x90A0B0C0U,
        0xD0E0F000U
    };

    BufferDesc vertexDesc{};
    vertexDesc.sizeBytes = sizeof(vertexData);
    vertexDesc.usage = BufferUsage::Vertex;

    const BufferCreateResult vertexBuffer = device.CreateBuffer(
        vertexDesc,
        std::as_bytes(std::span{vertexData})
    );

    if (!Check(
        vertexBuffer.Succeeded(),
        "Vulkan vertex buffer creation should succeed."
    ))
    {
        std::cerr << vertexBuffer.error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        device.IsBufferValid(vertexBuffer.handle),
        "Created Vulkan buffer handle should be valid."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto storedVertexDesc = device.GetBufferDesc(vertexBuffer.handle);

    if (!Check(
        storedVertexDesc.has_value() &&
        storedVertexDesc->sizeBytes == sizeof(vertexData) &&
        storedVertexDesc->usage == BufferUsage::Vertex,
        "Vulkan buffer description should be preserved."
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
        device.WriteBuffer(vertexBuffer.handle, 0U, updateData, error),
        error,
        "Writing to a Vulkan RHI buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.WriteBuffer(
            vertexBuffer.handle,
            vertexDesc.sizeBytes - 1U,
            updateData,
            error
        ),
        "Out-of-range Vulkan buffer writes must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    BufferDesc oversizedDesc{};
    oversizedDesc.sizeBytes = 2048U;
    oversizedDesc.usage = BufferUsage::Vertex;

    if (!Check(
        !device.CreateBuffer(oversizedDesc).Succeeded(),
        "Buffers exceeding the device limit must be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    constexpr std::array<std::uint16_t, 3U> indexData{
        0U, 1U, 2U
    };

    BufferDesc indexDesc{};
    indexDesc.sizeBytes = sizeof(indexData);
    indexDesc.usage = BufferUsage::Index;

    const BufferCreateResult indexBuffer = device.CreateBuffer(
        indexDesc,
        std::as_bytes(std::span{indexData})
    );

    if (!Check(
        indexBuffer.Succeeded(),
        "Vulkan index buffer creation should succeed."
    ))
    {
        std::cerr << indexBuffer.error << '\n';
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BeginFrame(error),
        error,
        "Beginning a Vulkan frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.IsFrameSuspended(),
        "A successfully begun headless Vulkan frame should not be suspended."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        device.FrameIndex() == 1U &&
        !device.BeginFrame(error),
        "Frame index should advance and nested BeginFrame must fail."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.BindIndexBuffer(
            vertexBuffer.handle,
            0U,
            IndexType::UInt16,
            error
        ),
        "A vertex-only buffer must not be accepted as an index buffer."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindVertexBuffer(vertexBuffer.handle, 0U, error),
        error,
        "Binding a Vulkan vertex buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BindIndexBuffer(
            indexBuffer.handle,
            0U,
            IndexType::UInt16,
            error
        ),
        error,
        "Binding a Vulkan index buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.DestroyBuffer(vertexBuffer.handle, error),
        "Buffers referenced by an active frame must not be destroyed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.Draw(3U, 1U, 0U, 0U, error),
        "Draw must report that pipeline/render-target integration is pending."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.EndFrame(error),
        error,
        "Vulkan frame submission and fence wait should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const RenderFrameStats frameStats = device.GetLastFrameStats();

    if (!Check(
        frameStats.commandCount == 2U &&
        frameStats.drawCallCount == 0U &&
        frameStats.indexedDrawCallCount == 0U,
        "Frame statistics should count the two buffer-bind commands."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.AbortFrame(error),
        error,
        "Aborting when no frame is active should be safe."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.BeginFrame(error),
        error,
        "Beginning a second Vulkan frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.AbortFrame(error),
        error,
        "Aborting an active Vulkan frame should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        device.GetLastFrameStats().commandCount == 2U,
        "Aborting a frame must preserve the previous submitted frame statistics."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyBuffer(vertexBuffer.handle, error),
        error,
        "Destroying a vertex buffer after frame completion should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !device.IsBufferValid(vertexBuffer.handle),
        "Destroyed Vulkan buffer handles must become invalid."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyBuffer(indexBuffer.handle, error),
        error,
        "Destroying an index buffer after frame completion should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    const BufferCreateResult replacement = device.CreateBuffer(vertexDesc);

    if (!Check(
        replacement.Succeeded() &&
        replacement.handle.index == indexBuffer.handle.index &&
        replacement.handle.generation != indexBuffer.handle.generation &&
        !device.IsBufferValid(vertexBuffer.handle) &&
        !device.IsBufferValid(indexBuffer.handle),
        "The most recently freed buffer slot must be reused with a new generation."
    ))
    {
        std::cerr << replacement.error << '\n';
        return EXIT_FAILURE;
    }

    if (!CheckOperation(
        device.DestroyBuffer(replacement.handle, error),
        error,
        "Destroying the replacement buffer should succeed."
    ))
    {
        return EXIT_FAILURE;
    }

    device.Shutdown();

    if (!Check(
        !device.IsInitialized() &&
        !device.IsBufferValid(replacement.handle),
        "Vulkan device shutdown should release resources and invalidate handles."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Vulkan RHI device lifecycle, frame submission, abort, "
           "buffer operations, vertex/index binding, and resource lifetime.\n";

    return EXIT_SUCCESS;
}
