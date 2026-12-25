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
    using Katz::Render::TextureDesc;
    using Katz::Render::TextureFormat;
    using Katz::Render::SamplerAddressMode;
    using Katz::Render::SamplerDesc;
    using Katz::Render::SamplerFilter;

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

    TextureDesc textureDesc;
    textureDesc.width = 4U;
    textureDesc.height = 4U;
    textureDesc.format = TextureFormat::RGBA8_UNorm;

    SamplerDesc samplerDesc;
    samplerDesc.minFilter = SamplerFilter::Nearest;
    samplerDesc.magFilter = SamplerFilter::Linear;
    samplerDesc.addressU = SamplerAddressMode::Repeat;
    samplerDesc.addressV = SamplerAddressMode::ClampToEdge;

    if (!Check(
        !device.CreateTexture(textureDesc).Succeeded(),
        "Texture creation before initialization must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateSampler(samplerDesc).Succeeded(),
        "Sampler creation before initialization must fail."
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
    deviceDesc.maximumTextureBytes = 128U;
    deviceDesc.maximumTextureDimension2D = 64U;
    deviceDesc.maximumSamplerCount = 2U;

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


    // Texture description and allocation validation.
    TextureDesc zeroWidthTexture = textureDesc;
    zeroWidthTexture.width = 0U;

    if (!Check(
        !device.CreateTexture(zeroWidthTexture).Succeeded(),
        "Zero-width textures must be rejected."
    ))
        return EXIT_FAILURE;

    TextureDesc zeroHeightTexture = textureDesc;
    zeroHeightTexture.height = 0U;

    if (!Check(
        !device.CreateTexture(zeroHeightTexture).Succeeded(),
        "Zero-height textures must be rejected."
    ))
        return EXIT_FAILURE;

    TextureDesc oversizedTexture = textureDesc;
    oversizedTexture.width = 8U;
    oversizedTexture.height = 8U;

    if (!Check(
        !device.CreateTexture(oversizedTexture).Succeeded(),
        "Textures exceeding the device byte limit must be rejected."
    ))
        return EXIT_FAILURE;

    TextureDesc overDimensionTexture = textureDesc;
    overDimensionTexture.width = 65U;
    overDimensionTexture.height = 1U;
    overDimensionTexture.format = TextureFormat::R8_UNorm;

    if (!Check(
        !device.CreateTexture(overDimensionTexture).Succeeded(),
        "Textures exceeding the device dimension limit must be rejected."
    ))
        return EXIT_FAILURE;

    TextureDesc invalidFormatTexture = textureDesc;
    invalidFormatTexture.format = static_cast<TextureFormat>(255U);

    if (!Check(
        !device.CreateTexture(invalidFormatTexture).Succeeded(),
        "Unsupported texture formats must be rejected."
    ))
        return EXIT_FAILURE;

    std::array<std::byte, 65> oversizedTextureData{};

    if (!Check(
        !device.CreateTexture(textureDesc, oversizedTextureData).Succeeded(),
        "Initial texture data exceeding capacity must be rejected."
    ))
        return EXIT_FAILURE;

    std::array<std::byte, 64> textureInitialData{};

    const auto createdTexture =
        device.CreateTexture(textureDesc, textureInitialData);

    if (!Check(
        createdTexture.Succeeded(),
        "Valid texture creation should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.IsTextureValid(createdTexture.handle),
        "New texture handle should be valid."
    ))
        return EXIT_FAILURE;

    const auto storedTextureDescription =
        device.GetTextureDesc(createdTexture.handle);

    if (!Check(
        storedTextureDescription.has_value() &&
        storedTextureDescription->width == 4U &&
        storedTextureDescription->height == 4U &&
        storedTextureDescription->format == TextureFormat::RGBA8_UNorm,
        "Created texture description should be preserved."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.WriteTexture(
            createdTexture.handle,
            textureInitialData,
            error
        ),
        "A full-size texture update should succeed."
    ))
        return EXIT_FAILURE;

    std::array<std::byte, 63> undersizedTextureData{};

    if (!Check(
        !device.WriteTexture(
            createdTexture.handle,
            undersizedTextureData,
            error
        ),
        "Texture updates with an incorrect data size must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DestroyTexture(createdTexture.handle, error),
        "Destroying a valid texture should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsTextureValid(createdTexture.handle),
        "Destroyed texture handle must become invalid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyTexture(createdTexture.handle, error),
        "Destroying a stale texture handle must fail."
    ))
        return EXIT_FAILURE;

    const auto reusedTexture = device.CreateTexture(textureDesc);

    if (!Check(
        reusedTexture.Succeeded(),
        "Texture slots should be reusable."
    ))
        return EXIT_FAILURE;

    if (!Check(
        reusedTexture.handle.index == createdTexture.handle.index &&
        reusedTexture.handle.generation != createdTexture.handle.generation,
        "Reused texture slots must have a different generation."
    ))
        return EXIT_FAILURE;


    // Sampler description validation and resource lifetime.
    SamplerDesc invalidFilterSampler = samplerDesc;
    invalidFilterSampler.minFilter =
        static_cast<SamplerFilter>(255U);

    if (!Check(
        !device.CreateSampler(invalidFilterSampler).Succeeded(),
        "Unsupported sampler filters must be rejected."
    ))
        return EXIT_FAILURE;

    SamplerDesc invalidAddressSampler = samplerDesc;
    invalidAddressSampler.addressU =
        static_cast<SamplerAddressMode>(255U);

    if (!Check(
        !device.CreateSampler(invalidAddressSampler).Succeeded(),
        "Unsupported sampler address modes must be rejected."
    ))
        return EXIT_FAILURE;

    const auto createdSampler = device.CreateSampler(samplerDesc);

    if (!Check(
        createdSampler.Succeeded(),
        "Valid sampler creation should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.IsSamplerValid(createdSampler.handle),
        "New sampler handle should be valid."
    ))
        return EXIT_FAILURE;

    const auto storedSamplerDescription =
        device.GetSamplerDesc(createdSampler.handle);

    if (!Check(
        storedSamplerDescription.has_value() &&
        storedSamplerDescription->minFilter == SamplerFilter::Nearest &&
        storedSamplerDescription->magFilter == SamplerFilter::Linear &&
        storedSamplerDescription->addressU == SamplerAddressMode::Repeat &&
        storedSamplerDescription->addressV ==
            SamplerAddressMode::ClampToEdge,
        "Created sampler description should be preserved."
    ))
        return EXIT_FAILURE;

    const auto secondSampler = device.CreateSampler(samplerDesc);

    if (!Check(
        secondSampler.Succeeded(),
        "Device should allow a second sampler within its limit."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateSampler(samplerDesc).Succeeded(),
        "Sampler creation beyond the device limit must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DestroySampler(createdSampler.handle, error),
        "Destroying a valid sampler should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsSamplerValid(createdSampler.handle),
        "Destroyed sampler handle must become invalid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.GetSamplerDesc(createdSampler.handle).has_value(),
        "Destroyed sampler description must not be accessible."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroySampler(createdSampler.handle, error),
        "Destroying a stale sampler handle must fail."
    ))
        return EXIT_FAILURE;

    const auto reusedSampler = device.CreateSampler(samplerDesc);

    if (!Check(
        reusedSampler.Succeeded(),
        "Sampler slot should be reusable after destruction."
    ))
        return EXIT_FAILURE;

    if (!Check(
        reusedSampler.handle.index == createdSampler.handle.index &&
        reusedSampler.handle.generation !=
            createdSampler.handle.generation,
        "Reused sampler slots must have a different generation."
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
        !device.IsTextureValid(reusedTexture.handle),
        "Shutdown must invalidate outstanding texture handles."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsSamplerValid(reusedSampler.handle) &&
        !device.IsSamplerValid(secondSampler.handle),
        "Shutdown must invalidate outstanding sampler handles."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateTexture(textureDesc).Succeeded(),
        "Texture creation after shutdown must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateSampler(samplerDesc).Succeeded(),
        "Sampler creation after shutdown must fail."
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
        !device.IsBufferValid(reused.handle) &&
        !device.IsTextureValid(createdTexture.handle) &&
        !device.IsTextureValid(reusedTexture.handle) &&
        !device.IsSamplerValid(createdSampler.handle) &&
        !device.IsSamplerValid(secondSampler.handle) &&
        !device.IsSamplerValid(reusedSampler.handle),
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

    const auto textureAfterRestart =
        device.CreateTexture(textureDesc);

    if (!Check(
        textureAfterRestart.Succeeded() &&
        textureAfterRestart.handle != reusedTexture.handle,
        "New device session should generate fresh texture handles."
    ))
        return EXIT_FAILURE;

    const auto samplerAfterRestart =
        device.CreateSampler(samplerDesc);

    if (!Check(
        samplerAfterRestart.Succeeded() &&
        samplerAfterRestart.handle != reusedSampler.handle,
        "New device session should generate fresh sampler handles."
    ))
        return EXIT_FAILURE;

    device.Shutdown();

    std::cout
        << "[PASS] Katz Engine RHI initialization, frames, buffers, "
        << "textures, samplers, validation and handle lifetime tests passed.\n";

    return EXIT_SUCCESS;
}
