#include <Katz/Render/NullRenderDevice.hpp>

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
}

int main()
{
    using Katz::Render::BufferDesc;
    using Katz::Render::BufferUsage;
    using Katz::Render::NullRenderDevice;
    using Katz::Render::RenderBackend;
    using Katz::Render::RenderDeviceDesc;

    NullRenderDevice device;

    std::string error;

    BufferDesc bufferDesc;
    bufferDesc.sizeBytes = 128U;
    bufferDesc.usage = BufferUsage::Vertex;
    bufferDesc.dynamic = true;

    std::array<std::byte, 8> initialData{
        std::byte{1},
        std::byte{2},
        std::byte{3},
        std::byte{4},
        std::byte{5},
        std::byte{6},
        std::byte{7},
        std::byte{8}
    };

    // Device must not allow resource creation before initialization.
    if (!Check(
        !device.CreateBuffer(bufferDesc).Succeeded(),
        "Buffer creation before initialization must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BeginFrame(error),
        "Frame creation before initialization must fail."
    ))
        return EXIT_FAILURE;

    // Initialize.
    RenderDeviceDesc deviceDesc;
    deviceDesc.applicationName = "Katz Engine Renderer Tests";
    deviceDesc.maximumBufferBytes = 128U;

    if (!Check(
        device.Initialize(deviceDesc, error),
        "Null renderer initialization should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.IsInitialized(),
        "Renderer should report initialized."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.GetBackend() == RenderBackend::Null,
        "Renderer should identify the Null backend."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Initialize(deviceDesc, error),
        "Double initialization should be rejected."
    ))
        return EXIT_FAILURE;

    // Validate render frame lifecycle.
    if (!Check(
        device.BeginFrame(error),
        "Beginning a render frame should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.FrameIndex() == 1U,
        "First render frame should have index one."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BeginFrame(error),
        "Nested frame creation must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.EndFrame(error),
        "Ending an active frame should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.EndFrame(error),
        "Ending an inactive frame must be rejected."
    ))
        return EXIT_FAILURE;

    // Invalid buffer descriptions.
    BufferDesc zeroBuffer = bufferDesc;
    zeroBuffer.sizeBytes = 0U;

    if (!Check(
        !device.CreateBuffer(zeroBuffer).Succeeded(),
        "Zero-size buffers must be rejected."
    ))
        return EXIT_FAILURE;

    BufferDesc oversizedBuffer = bufferDesc;
    oversizedBuffer.sizeBytes = 129U;

    if (!Check(
        !device.CreateBuffer(oversizedBuffer).Succeeded(),
        "Buffers exceeding the device limit must be rejected."
    ))
        return EXIT_FAILURE;

    std::array<std::byte, 129> oversizedInitialData{};

    if (!Check(
        !device.CreateBuffer(bufferDesc, oversizedInitialData).Succeeded(),
        "Initial data exceeding buffer capacity must be rejected."
    ))
        return EXIT_FAILURE;

    // Valid buffer creation.
    const auto created =
        device.CreateBuffer(bufferDesc, initialData);

    if (!Check(
        created.Succeeded(),
        "Valid buffer creation should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.IsBufferValid(created.handle),
        "New buffer handle should be valid."
    ))
        return EXIT_FAILURE;

    const auto storedDescription =
        device.GetBufferDesc(created.handle);

    if (!Check(
        storedDescription.has_value() &&
        storedDescription->sizeBytes == 128U &&
        storedDescription->usage == BufferUsage::Vertex &&
        storedDescription->dynamic,
        "Created buffer description should be preserved."
    ))
        return EXIT_FAILURE;

    // Buffer updates.
    if (!Check(
        device.WriteBuffer(created.handle, 120U, initialData, error),
        "A valid buffer update should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.WriteBuffer(created.handle, 125U, initialData, error),
        "Out-of-bounds buffer updates must fail."
    ))
        return EXIT_FAILURE;

    // Destroy buffer and reject its stale handle.
    if (!Check(
        device.DestroyBuffer(created.handle, error),
        "Destroying a valid buffer should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsBufferValid(created.handle),
        "Destroyed buffer handle must become invalid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyBuffer(created.handle, error),
        "Destroying a stale buffer handle must fail."
    ))
        return EXIT_FAILURE;

    // Slot reuse must generate a new handle generation.
    const auto reused =
        device.CreateBuffer(bufferDesc);

    if (!Check(
        reused.Succeeded(),
        "Buffer slot should be reusable."
    ))
        return EXIT_FAILURE;

    if (!Check(
        reused.handle.index == created.handle.index &&
        reused.handle.generation != created.handle.generation,
        "Reused buffer slots must have a different generation."
    ))
        return EXIT_FAILURE;

    // Shutdown invalidates outstanding handles.
    device.Shutdown();

    if (!Check(
        !device.IsInitialized(),
        "Shutdown should disable the render device."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsBufferValid(reused.handle),
        "Shutdown must invalidate outstanding buffer handles."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateBuffer(bufferDesc).Succeeded(),
        "Buffer creation after shutdown must fail."
    ))
        return EXIT_FAILURE;

    // Reinitialization must not make old handles valid again.
    if (!Check(
        device.Initialize(deviceDesc, error),
        "Renderer should support reinitialization."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsBufferValid(created.handle) &&
        !device.IsBufferValid(reused.handle),
        "Handles from previous device sessions must remain invalid."
    ))
        return EXIT_FAILURE;

    const auto afterRestart =
        device.CreateBuffer(bufferDesc);

    if (!Check(
        afterRestart.Succeeded() &&
        afterRestart.handle != reused.handle,
        "New device session should generate fresh handles."
    ))
        return EXIT_FAILURE;

    device.Shutdown();

    std::cout
        << "[PASS] Katz Engine RHI initialization, frames, buffers, "
        << "validation and handle lifetime tests passed.\n";

    return EXIT_SUCCESS;
}
