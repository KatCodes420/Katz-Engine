#include <Katz/Render/NullRenderDevice.hpp>
#include <Katz/Render/Material.hpp>
#include <Katz/Render/Mesh.hpp>
#include <Katz/Render/Renderable.hpp>
#include <Katz/Render/RenderUniforms.hpp>
#include <Katz/Render/RenderQueue.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <span>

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
    using Katz::Render::ShaderBinaryFormat;
    using Katz::Render::ShaderDesc;
    using Katz::Render::ShaderStage;
    using Katz::Render::GraphicsPipelineDesc;
    using Katz::Render::Material;
    using Katz::Render::MaterialDesc;
    using Katz::Render::Mesh;
    using Katz::Render::MeshDesc;
    using Katz::Render::Renderable;
    using Katz::Render::RenderableDesc;
    using Katz::Render::CameraUniformData;
    using Katz::Render::ObjectUniformData;
    using Katz::Render::Transform3D;
    using Katz::Render::RenderQueue;
    using Katz::Render::PrimitiveTopology;
    using Katz::Render::IndexType;
    using Katz::Render::RenderTargetDesc;
    using Katz::Render::PolygonMode;
    using Katz::Render::CullMode;
    using Katz::Render::FrontFace;
    using Katz::Render::CompareOperation;
    using Katz::Render::BlendFactor;
    using Katz::Render::BlendOperation;
    using Katz::Render::ColorWriteMask;
    using Katz::Render::DescriptorResourceType;
    using Katz::Render::ShaderStageFlags;
    using Katz::Render::DescriptorBindingDesc;
    using Katz::Render::DescriptorSetLayoutDesc;
    using Katz::Render::VertexAttributeDesc;
    using Katz::Render::VertexAttributeFormat;
    using Katz::Render::VertexInputLayout;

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

    ShaderDesc shaderDesc;
    shaderDesc.stage = ShaderStage::Vertex;
    shaderDesc.binaryFormat = ShaderBinaryFormat::SPIRV;
    shaderDesc.entryPoint = "main";

    GraphicsPipelineDesc pipelineDesc;
    RenderTargetDesc renderTargetDesc;

    std::array<std::byte, 16> shaderBytecode{
        std::byte{0x03}, std::byte{0x02},
        std::byte{0x23}, std::byte{0x07},
        std::byte{0x00}, std::byte{0x00},
        std::byte{0x01}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00},
        std::byte{0x01}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00}
    };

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
        !device.CreateShader(shaderDesc, shaderBytecode).Succeeded(),
        "Shader creation before initialization must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateGraphicsPipeline(pipelineDesc).Succeeded(),
        "Graphics pipeline creation before initialization must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateRenderTarget(renderTargetDesc).Succeeded(),
        "Render target creation before initialization must fail."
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
    deviceDesc.maximumBufferBytes = 512U;
    deviceDesc.maximumTextureBytes = 128U;
    deviceDesc.maximumTextureDimension2D = 64U;
    deviceDesc.maximumSamplerCount = 2U;
    deviceDesc.maximumShaderBytes = 64U;
    deviceDesc.maximumShaderCount = 3U;
    deviceDesc.maximumGraphicsPipelineCount = 2U;
    deviceDesc.maximumRenderTargetCount = 2U;
    deviceDesc.maximumDescriptorSetLayoutCount = 2U;
    deviceDesc.maximumDescriptorSetCount = 3U;
    deviceDesc.maximumDescriptorBindingsPerSet = 4U;
    deviceDesc.maximumDescriptorElementsPerSet = 8U;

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
        !device.IsFrameSuspended(),
        "Null renderer should never report a suspended frame."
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
        !device.IsFrameSuspended(),
        "An active Null render frame should not be suspended."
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
    oversizedBuffer.sizeBytes = 513U;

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

    for (std::size_t index = 0U;
         index < textureInitialData.size();
         ++index)
    {
        textureInitialData[index] = static_cast<std::byte>(index);
    }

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

    std::array<std::byte, 64> textureReadback{};

    if (!Check(
        device.ReadTexture(
            createdTexture.handle,
            textureReadback,
            error
        ) &&
        textureReadback == textureInitialData,
        "Texture readback should return the exact stored texture bytes."
    ))
        return EXIT_FAILURE;

    std::array<std::byte, 63> undersizedReadback{};

    if (!Check(
        !device.ReadTexture(
            createdTexture.handle,
            undersizedReadback,
            error
        ),
        "Texture readback must reject an incorrectly sized output."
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



    // Render target attachment validation and resource lifetime.
    TextureDesc depthTextureDesc = textureDesc;
    depthTextureDesc.format = TextureFormat::Depth32_Float;

    const auto depthTexture =
        device.CreateTexture(depthTextureDesc);

    if (!Check(
        depthTexture.Succeeded(),
        "Depth32 render-target texture creation should succeed."
    ))
        return EXIT_FAILURE;

    TextureDesc mismatchedDepthDesc = depthTextureDesc;
    mismatchedDepthDesc.width = 2U;
    mismatchedDepthDesc.height = 2U;

    const auto mismatchedDepthTexture =
        device.CreateTexture(mismatchedDepthDesc);

    if (!Check(
        mismatchedDepthTexture.Succeeded(),
        "Mismatched depth texture setup should succeed."
    ))
        return EXIT_FAILURE;

    RenderTargetDesc invalidColorTarget;
    invalidColorTarget.colorAttachment = depthTexture.handle;

    if (!Check(
        !device.CreateRenderTarget(invalidColorTarget).Succeeded(),
        "Depth formats must be rejected as color attachments."
    ))
        return EXIT_FAILURE;

    RenderTargetDesc invalidDepthFormatTarget;
    invalidDepthFormatTarget.colorAttachment = reusedTexture.handle;
    invalidDepthFormatTarget.depthAttachment = reusedTexture.handle;

    if (!Check(
        !device.CreateRenderTarget(invalidDepthFormatTarget).Succeeded(),
        "Color formats must be rejected as depth attachments."
    ))
        return EXIT_FAILURE;

    RenderTargetDesc mismatchedTarget;
    mismatchedTarget.colorAttachment = reusedTexture.handle;
    mismatchedTarget.depthAttachment = mismatchedDepthTexture.handle;

    if (!Check(
        !device.CreateRenderTarget(mismatchedTarget).Succeeded(),
        "Mismatched attachment dimensions must be rejected."
    ))
        return EXIT_FAILURE;

    RenderTargetDesc invalidAttachmentTarget;

    if (!Check(
        !device.CreateRenderTarget(invalidAttachmentTarget).Succeeded(),
        "Render targets with invalid color handles must be rejected."
    ))
        return EXIT_FAILURE;

    RenderTargetDesc sampledDepthWithoutAttachment;
    sampledDepthWithoutAttachment.colorAttachment = reusedTexture.handle;
    sampledDepthWithoutAttachment.sampledDepthAttachment = true;

    if (!Check(
        !device.CreateRenderTarget(sampledDepthWithoutAttachment).Succeeded(),
        "Sampled depth targets must require a depth attachment."
    ))
        return EXIT_FAILURE;

    // Create a target with color and sampled depth attachments.
    renderTargetDesc.colorAttachment = reusedTexture.handle;
    renderTargetDesc.depthAttachment = depthTexture.handle;
    renderTargetDesc.sampledDepthAttachment = true;

    const auto createdRenderTarget =
        device.CreateRenderTarget(renderTargetDesc);

    if (!Check(
        createdRenderTarget.Succeeded() &&
        device.IsRenderTargetValid(createdRenderTarget.handle),
        "Valid color and depth render target creation should succeed."
    ))
        return EXIT_FAILURE;

    const auto storedRenderTargetDesc =
        device.GetRenderTargetDesc(createdRenderTarget.handle);

    if (!Check(
        storedRenderTargetDesc.has_value() &&
        storedRenderTargetDesc->colorAttachment == reusedTexture.handle &&
        storedRenderTargetDesc->depthAttachment == depthTexture.handle &&
        storedRenderTargetDesc->sampledDepthAttachment,
        "Sampled depth render target descriptions should be preserved."
    ))
        return EXIT_FAILURE;

    // Color-only render targets are supported too.
    RenderTargetDesc colorOnlyTargetDesc;
    colorOnlyTargetDesc.colorAttachment = reusedTexture.handle;

    const auto colorOnlyTarget =
        device.CreateRenderTarget(colorOnlyTargetDesc);

    if (!Check(
        colorOnlyTarget.Succeeded(),
        "Color-only render target creation should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateRenderTarget(colorOnlyTargetDesc).Succeeded(),
        "Render target creation beyond the device limit must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DestroyRenderTarget(createdRenderTarget.handle, error),
        "Destroying an unbound render target should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsRenderTargetValid(createdRenderTarget.handle),
        "Destroyed render target handle must become invalid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyRenderTarget(createdRenderTarget.handle, error),
        "Destroying a stale render target must fail."
    ))
        return EXIT_FAILURE;

    const auto reusedRenderTarget =
        device.CreateRenderTarget(renderTargetDesc);

    if (!Check(
        reusedRenderTarget.Succeeded(),
        "Render target slot should be reusable after destruction."
    ))
        return EXIT_FAILURE;

    if (!Check(
        reusedRenderTarget.handle.index ==
            createdRenderTarget.handle.index &&
        reusedRenderTarget.handle.generation !=
            createdRenderTarget.handle.generation,
        "Reused render target slots must have a different generation."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyTexture(reusedTexture.handle, error),
        "Attached color textures must not be destroyable."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyTexture(depthTexture.handle, error),
        "Attached depth textures must not be destroyable."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DestroyTexture(mismatchedDepthTexture.handle, error),
        "Unattached depth textures should remain destroyable."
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


    // Dedicated resources for descriptor set tests.
    BufferDesc uniformBufferDesc;
    uniformBufferDesc.sizeBytes = 64U;
    uniformBufferDesc.usage = BufferUsage::Uniform;

    const auto descriptorUniformBuffer =
        device.CreateBuffer(uniformBufferDesc);

    if (!Check(
        descriptorUniformBuffer.Succeeded(),
        "Descriptor uniform buffer creation should succeed."
    ))
        return EXIT_FAILURE;

    BufferDesc cameraUniformBufferDesc;
    cameraUniformBufferDesc.sizeBytes = 128U;
    cameraUniformBufferDesc.usage = BufferUsage::Uniform;

    const auto cameraUniformBuffer =
        device.CreateBuffer(cameraUniformBufferDesc);

    if (!Check(
        cameraUniformBuffer.Succeeded(),
        "Camera uniform buffer creation should succeed."
    ))
        return EXIT_FAILURE;

    const auto descriptorSampledTexture =
        device.CreateTexture(textureDesc);

    if (!Check(
        descriptorSampledTexture.Succeeded(),
        "Descriptor sampled texture creation should succeed."
    ))
        return EXIT_FAILURE;


    // Descriptor set layout validation and creation.
    DescriptorSetLayoutDesc invalidDescriptorLayout;
    invalidDescriptorLayout.bindings.push_back({
        0U,
        static_cast<DescriptorResourceType>(255U),
        ShaderStageFlags::Fragment,
        1U
    });

    if (!Check(
        !device.CreateDescriptorSetLayout(invalidDescriptorLayout).Succeeded(),
        "Invalid descriptor resource types must be rejected."
    ))
        return EXIT_FAILURE;

    invalidDescriptorLayout.bindings.clear();
    invalidDescriptorLayout.bindings.push_back({
        0U,
        DescriptorResourceType::UniformBuffer,
        ShaderStageFlags::None,
        1U
    });

    if (!Check(
        !device.CreateDescriptorSetLayout(invalidDescriptorLayout).Succeeded(),
        "Descriptor bindings with no shader stages must be rejected."
    ))
        return EXIT_FAILURE;

    invalidDescriptorLayout.bindings.clear();
    invalidDescriptorLayout.bindings.push_back({
        0U,
        DescriptorResourceType::UniformBuffer,
        ShaderStageFlags::Vertex,
        0U
    });

    if (!Check(
        !device.CreateDescriptorSetLayout(invalidDescriptorLayout).Succeeded(),
        "Descriptor bindings with zero elements must be rejected."
    ))
        return EXIT_FAILURE;

    invalidDescriptorLayout.bindings.clear();
    invalidDescriptorLayout.bindings = {
        {0U, DescriptorResourceType::UniformBuffer,
         ShaderStageFlags::Vertex, 1U},
        {0U, DescriptorResourceType::Sampler,
         ShaderStageFlags::Fragment, 1U}
    };

    if (!Check(
        !device.CreateDescriptorSetLayout(invalidDescriptorLayout).Succeeded(),
        "Duplicate descriptor binding numbers must be rejected."
    ))
        return EXIT_FAILURE;

    invalidDescriptorLayout.bindings.clear();
    for (std::uint32_t binding = 0U; binding < 5U; ++binding)
    {
        invalidDescriptorLayout.bindings.push_back({
            binding,
            DescriptorResourceType::UniformBuffer,
            ShaderStageFlags::Vertex,
            1U
        });
    }

    if (!Check(
        !device.CreateDescriptorSetLayout(invalidDescriptorLayout).Succeeded(),
        "Layouts exceeding the maximum binding count must be rejected."
    ))
        return EXIT_FAILURE;

    invalidDescriptorLayout.bindings = {
        {0U, DescriptorResourceType::Sampler,
         ShaderStageFlags::Fragment, 9U}
    };

    if (!Check(
        !device.CreateDescriptorSetLayout(invalidDescriptorLayout).Succeeded(),
        "Layouts exceeding the maximum descriptor element count must be rejected."
    ))
        return EXIT_FAILURE;

    DescriptorSetLayoutDesc descriptorLayoutDesc;
    descriptorLayoutDesc.bindings = {
        {
            0U,
            DescriptorResourceType::UniformBuffer,
            ShaderStageFlags::Vertex | ShaderStageFlags::Fragment,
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
            2U
        },
        {
            3U,
            DescriptorResourceType::UniformBuffer,
            ShaderStageFlags::Vertex | ShaderStageFlags::Fragment,
            1U
        }
    };

    const auto descriptorSetLayout =
        device.CreateDescriptorSetLayout(descriptorLayoutDesc);

    if (!Check(
        descriptorSetLayout.Succeeded(),
        "A valid descriptor set layout should be created."
    ))
        return EXIT_FAILURE;

    const auto storedDescriptorLayout =
        device.GetDescriptorSetLayoutDesc(descriptorSetLayout.handle);

    if (!Check(
        storedDescriptorLayout.has_value() &&
        storedDescriptorLayout->bindings.size() == 4U,
        "Descriptor layout descriptions should be retrievable."
    ))
        return EXIT_FAILURE;

    DescriptorSetLayoutDesc alternateDescriptorLayoutDesc;
    alternateDescriptorLayoutDesc.bindings = {
        {
            0U,
            DescriptorResourceType::SampledTexture,
            ShaderStageFlags::Fragment,
            1U
        }
    };

    const auto alternateDescriptorSetLayout =
        device.CreateDescriptorSetLayout(alternateDescriptorLayoutDesc);

    if (!Check(
        alternateDescriptorSetLayout.Succeeded(),
        "A second valid descriptor set layout should be created."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateDescriptorSetLayout(alternateDescriptorLayoutDesc).Succeeded(),
        "Descriptor set layout capacity must be enforced."
    ))
        return EXIT_FAILURE;

    // Descriptor set creation and typed resource writes.
    const auto descriptorSet =
        device.CreateDescriptorSet(descriptorSetLayout.handle);

    const auto incompleteDescriptorSet =
        device.CreateDescriptorSet(descriptorSetLayout.handle);

    const auto alternateDescriptorSet =
        device.CreateDescriptorSet(alternateDescriptorSetLayout.handle);

    if (!Check(
        descriptorSet.Succeeded() &&
        incompleteDescriptorSet.Succeeded() &&
        alternateDescriptorSet.Succeeded(),
        "Descriptor sets should be created from valid layouts."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateDescriptorSet(descriptorSetLayout.handle).Succeeded(),
        "Descriptor set capacity must be enforced."
    ))
        return EXIT_FAILURE;

    const auto descriptorSetLayoutForSet =
        device.GetDescriptorSetLayout(descriptorSet.handle);

    if (!Check(
        descriptorSetLayoutForSet.has_value() &&
        *descriptorSetLayoutForSet == descriptorSetLayout.handle,
        "Descriptor sets should report their associated layout."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.WriteDescriptorBuffer(
            descriptorSet.handle,
            0U,
            0U,
            descriptorUniformBuffer.handle,
            0U,
            64U,
            error
        ),
        "A valid uniform buffer descriptor write should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.WriteDescriptorBuffer(
            descriptorSet.handle,
            3U,
            0U,
            cameraUniformBuffer.handle,
            0U,
            sizeof(CameraUniformData),
            error
        ),
        "A valid camera uniform descriptor write should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.WriteDescriptorTexture(
            descriptorSet.handle,
            1U,
            0U,
            descriptorSampledTexture.handle,
            error
        ),
        "A valid sampled texture descriptor write should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.WriteDescriptorSampler(
            descriptorSet.handle,
            2U,
            0U,
            reusedSampler.handle,
            error
        ) &&
        device.WriteDescriptorSampler(
            descriptorSet.handle,
            2U,
            1U,
            secondSampler.handle,
            error
        ),
        "Both sampler array elements should accept valid sampler writes."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.WriteDescriptorTexture(
            alternateDescriptorSet.handle,
            0U,
            0U,
            descriptorSampledTexture.handle,
            error
        ),
        "The alternate descriptor set should accept its sampled texture."
    ))
        return EXIT_FAILURE;

    // Descriptor write validation.
    if (!Check(
        !device.WriteDescriptorBuffer(
            descriptorSet.handle, 0U, 0U, reused.handle, 0U, 64U, error
        ),
        "Uniform descriptors must reject buffers without uniform usage."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.WriteDescriptorBuffer(
            descriptorSet.handle, 0U, 0U,
            descriptorUniformBuffer.handle, 0U, 0U, error
        ),
        "Uniform descriptors must reject zero-sized ranges."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.WriteDescriptorBuffer(
            descriptorSet.handle, 0U, 0U,
            descriptorUniformBuffer.handle, 32U, 64U, error
        ),
        "Uniform descriptors must reject out-of-range buffer ranges."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.WriteDescriptorBuffer(
            descriptorSet.handle, 0U, 0U,
            Katz::Render::BufferHandle{}, 0U, 16U, error
        ),
        "Uniform descriptors must reject invalid buffer handles."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.WriteDescriptorTexture(
            descriptorSet.handle, 0U, 0U,
            descriptorSampledTexture.handle, error
        ),
        "Texture writes must reject bindings of another resource type."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.WriteDescriptorSampler(
            descriptorSet.handle, 1U, 0U,
            reusedSampler.handle, error
        ),
        "Sampler writes must reject bindings of another resource type."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.WriteDescriptorSampler(
            descriptorSet.handle, 2U, 2U,
            reusedSampler.handle, error
        ),
        "Descriptor writes must reject out-of-range array elements."
    ))
        return EXIT_FAILURE;

    // Descriptor sets must keep referenced resources alive.
    if (!Check(
        !device.DestroyBuffer(descriptorUniformBuffer.handle, error),
        "A buffer referenced by a descriptor set must not be destroyed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyBuffer(cameraUniformBuffer.handle, error),
        "The camera buffer referenced by a descriptor set must not be destroyed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyTexture(descriptorSampledTexture.handle, error),
        "A texture referenced by a descriptor set must not be destroyed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroySampler(reusedSampler.handle, error),
        "A sampler referenced by a descriptor set must not be destroyed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyDescriptorSetLayout(descriptorSetLayout.handle, error) &&
        !device.DestroyDescriptorSetLayout(alternateDescriptorSetLayout.handle, error),
        "Layouts referenced by live descriptor sets must not be destroyed."
    ))
        return EXIT_FAILURE;

    // Shader validation and resource lifetime.
    ShaderDesc invalidStageShader = shaderDesc;
    invalidStageShader.stage = static_cast<ShaderStage>(255U);

    if (!Check(
        !device.CreateShader(invalidStageShader, shaderBytecode).Succeeded(),
        "Unsupported shader stages must be rejected."
    ))
        return EXIT_FAILURE;

    ShaderDesc invalidFormatShader = shaderDesc;
    invalidFormatShader.binaryFormat =
        static_cast<ShaderBinaryFormat>(255U);

    if (!Check(
        !device.CreateShader(invalidFormatShader, shaderBytecode).Succeeded(),
        "Unsupported shader binary formats must be rejected."
    ))
        return EXIT_FAILURE;

    ShaderDesc emptyEntryPointShader = shaderDesc;
    emptyEntryPointShader.entryPoint.clear();

    if (!Check(
        !device.CreateShader(
            emptyEntryPointShader,
            shaderBytecode
        ).Succeeded(),
        "Empty shader entry points must be rejected."
    ))
        return EXIT_FAILURE;

    const std::span<const std::byte> emptyShaderBytecode{};

    if (!Check(
        !device.CreateShader(shaderDesc, emptyShaderBytecode).Succeeded(),
        "Empty shader binaries must be rejected."
    ))
        return EXIT_FAILURE;

    std::array<std::byte, 3> misalignedSPIRV{};

    if (!Check(
        !device.CreateShader(shaderDesc, misalignedSPIRV).Succeeded(),
        "SPIR-V bytecode not aligned to four-byte words must be rejected."
    ))
        return EXIT_FAILURE;

    // 68 bytes is aligned to four bytes but exceeds the 64-byte limit.
    std::array<std::byte, 68> oversizedShaderBytecode{};

    if (!Check(
        !device.CreateShader(shaderDesc, oversizedShaderBytecode).Succeeded(),
        "Shaders exceeding the device byte limit must be rejected."
    ))
        return EXIT_FAILURE;

    const auto createdShader =
        device.CreateShader(shaderDesc, shaderBytecode);

    if (!Check(
        createdShader.Succeeded(),
        "Valid vertex shader creation should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.IsShaderValid(createdShader.handle),
        "New shader handle should be valid."
    ))
        return EXIT_FAILURE;

    const auto storedShaderDescription =
        device.GetShaderDesc(createdShader.handle);

    if (!Check(
        storedShaderDescription.has_value() &&
        storedShaderDescription->stage == ShaderStage::Vertex &&
        storedShaderDescription->binaryFormat ==
            ShaderBinaryFormat::SPIRV &&
        storedShaderDescription->entryPoint == "main",
        "Created shader description should be preserved."
    ))
        return EXIT_FAILURE;

    ShaderDesc fragmentShaderDesc;
    fragmentShaderDesc.stage = ShaderStage::Fragment;
    fragmentShaderDesc.binaryFormat = ShaderBinaryFormat::DXIL;
    fragmentShaderDesc.entryPoint = "PSMain";

    const auto secondShader =
        device.CreateShader(fragmentShaderDesc, shaderBytecode);

    if (!Check(
        secondShader.Succeeded(),
        "Valid fragment DXIL shader creation should succeed."
    ))
        return EXIT_FAILURE;

    const auto storedFragmentDescription =
        device.GetShaderDesc(secondShader.handle);

    if (!Check(
        storedFragmentDescription.has_value() &&
        storedFragmentDescription->stage == ShaderStage::Fragment &&
        storedFragmentDescription->binaryFormat ==
            ShaderBinaryFormat::DXIL &&
        storedFragmentDescription->entryPoint == "PSMain",
        "Fragment shader description should be preserved."
    ))
        return EXIT_FAILURE;

    const auto vertexPipelineShader =
        device.CreateShader(shaderDesc, shaderBytecode);

    if (!Check(
        vertexPipelineShader.Succeeded(),
        "A third shader within the configured limit should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateShader(shaderDesc, shaderBytecode).Succeeded(),
        "Shader creation beyond the device count limit must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DestroyShader(createdShader.handle, error),
        "Destroying a valid shader should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsShaderValid(createdShader.handle),
        "Destroyed shader handle must become invalid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.GetShaderDesc(createdShader.handle).has_value(),
        "Destroyed shader description must not be accessible."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyShader(createdShader.handle, error),
        "Destroying a stale shader handle must fail."
    ))
        return EXIT_FAILURE;

    // Reuse the released slot for a compute shader.
    ShaderDesc computeShaderDesc = shaderDesc;
    computeShaderDesc.stage = ShaderStage::Compute;

    const auto reusedShader =
        device.CreateShader(computeShaderDesc, shaderBytecode);

    if (!Check(
        reusedShader.Succeeded(),
        "Shader slot should be reusable after destruction."
    ))
        return EXIT_FAILURE;

    if (!Check(
        reusedShader.handle.index == createdShader.handle.index &&
        reusedShader.handle.generation !=
            createdShader.handle.generation,
        "Reused shader slots must have a different generation."
    ))
        return EXIT_FAILURE;

    const auto storedComputeDescription =
        device.GetShaderDesc(reusedShader.handle);

    if (!Check(
        storedComputeDescription.has_value() &&
        storedComputeDescription->stage == ShaderStage::Compute,
        "Compute shader stage should be preserved."
    ))
        return EXIT_FAILURE;


    // Graphics pipeline validation and resource lifetime.
    pipelineDesc.vertexShader = vertexPipelineShader.handle;
    pipelineDesc.fragmentShader = secondShader.handle;
    pipelineDesc.topology = PrimitiveTopology::TriangleList;

    pipelineDesc.vertexInput.strideBytes = 20U;
    pipelineDesc.vertexInput.attributes = {
        VertexAttributeDesc{
            0U, VertexAttributeFormat::Float32x3, 0U
        },
        VertexAttributeDesc{
            1U, VertexAttributeFormat::Float32x2, 12U
        }
    };

    pipelineDesc.rasterization.polygonMode = PolygonMode::Line;
    pipelineDesc.rasterization.cullMode = CullMode::Back;
    pipelineDesc.rasterization.frontFace = FrontFace::Clockwise;

    pipelineDesc.depthState.testEnable = true;
    pipelineDesc.depthState.writeEnable = true;
    pipelineDesc.depthState.compareOperation =
        CompareOperation::GreaterOrEqual;

    pipelineDesc.colorBlend.enabled = true;
    pipelineDesc.colorBlend.sourceColorFactor =
        BlendFactor::SourceAlpha;
    pipelineDesc.colorBlend.destinationColorFactor =
        BlendFactor::OneMinusSourceAlpha;
    pipelineDesc.colorBlend.colorOperation = BlendOperation::Add;
    pipelineDesc.colorBlend.sourceAlphaFactor = BlendFactor::One;
    pipelineDesc.colorBlend.destinationAlphaFactor = BlendFactor::Zero;
    pipelineDesc.colorBlend.alphaOperation = BlendOperation::Max;
    pipelineDesc.colorBlend.writeMask =
        ColorWriteMask::Red |
        ColorWriteMask::Green |
        ColorWriteMask::Alpha;

    GraphicsPipelineDesc invalidVertexPipeline = pipelineDesc;
    invalidVertexPipeline.vertexShader = secondShader.handle;
    invalidVertexPipeline.fragmentShader = vertexPipelineShader.handle;

    if (!Check(
        !device.CreateGraphicsPipeline(invalidVertexPipeline).Succeeded(),
        "A fragment shader cannot be used as the vertex shader."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidFragmentPipeline = pipelineDesc;
    invalidFragmentPipeline.fragmentShader = reusedShader.handle;

    if (!Check(
        !device.CreateGraphicsPipeline(invalidFragmentPipeline).Succeeded(),
        "A compute shader cannot be used as the fragment shader."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidTopologyPipeline = pipelineDesc;
    invalidTopologyPipeline.topology =
        static_cast<PrimitiveTopology>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(invalidTopologyPipeline).Succeeded(),
        "Unsupported primitive topologies must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidPolygonModePipeline = pipelineDesc;
    invalidPolygonModePipeline.rasterization.polygonMode =
        static_cast<PolygonMode>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(invalidPolygonModePipeline).Succeeded(),
        "Unsupported polygon modes must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidCullModePipeline = pipelineDesc;
    invalidCullModePipeline.rasterization.cullMode =
        static_cast<CullMode>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(invalidCullModePipeline).Succeeded(),
        "Unsupported cull modes must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidFrontFacePipeline = pipelineDesc;
    invalidFrontFacePipeline.rasterization.frontFace =
        static_cast<FrontFace>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(invalidFrontFacePipeline).Succeeded(),
        "Unsupported front-face winding values must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidDepthComparePipeline = pipelineDesc;
    invalidDepthComparePipeline.depthState.compareOperation =
        static_cast<CompareOperation>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(invalidDepthComparePipeline).Succeeded(),
        "Unsupported depth comparison operations must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidSourceBlendFactorPipeline = pipelineDesc;
    invalidSourceBlendFactorPipeline.colorBlend.sourceColorFactor =
        static_cast<BlendFactor>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(
            invalidSourceBlendFactorPipeline
        ).Succeeded(),
        "Unsupported source color blend factors must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidDestinationBlendFactorPipeline = pipelineDesc;
    invalidDestinationBlendFactorPipeline.colorBlend.destinationAlphaFactor =
        static_cast<BlendFactor>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(
            invalidDestinationBlendFactorPipeline
        ).Succeeded(),
        "Unsupported destination alpha blend factors must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidColorBlendOperationPipeline = pipelineDesc;
    invalidColorBlendOperationPipeline.colorBlend.colorOperation =
        static_cast<BlendOperation>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(
            invalidColorBlendOperationPipeline
        ).Succeeded(),
        "Unsupported color blend operations must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidAlphaBlendOperationPipeline = pipelineDesc;
    invalidAlphaBlendOperationPipeline.colorBlend.alphaOperation =
        static_cast<BlendOperation>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(
            invalidAlphaBlendOperationPipeline
        ).Succeeded(),
        "Unsupported alpha blend operations must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidColorWriteMaskPipeline = pipelineDesc;
    invalidColorWriteMaskPipeline.colorBlend.writeMask =
        static_cast<ColorWriteMask>(0x10U);

    if (!Check(
        !device.CreateGraphicsPipeline(
            invalidColorWriteMaskPipeline
        ).Succeeded(),
        "Color write masks containing unsupported bits must be rejected."
    ))
        return EXIT_FAILURE;

    pipelineDesc.descriptorSetLayouts = {descriptorSetLayout.handle};

    GraphicsPipelineDesc invalidZeroStridePipeline = pipelineDesc;
    invalidZeroStridePipeline.vertexInput.strideBytes = 0U;

    if (!Check(
        !device.CreateGraphicsPipeline(invalidZeroStridePipeline).Succeeded(),
        "Non-empty vertex layouts must have a non-zero stride."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidAttributeRangePipeline = pipelineDesc;
    invalidAttributeRangePipeline.vertexInput.attributes[1].offsetBytes = 16U;

    if (!Check(
        !device.CreateGraphicsPipeline(
            invalidAttributeRangePipeline
        ).Succeeded(),
        "Vertex attributes extending beyond the stride must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidDuplicateLocationPipeline = pipelineDesc;
    invalidDuplicateLocationPipeline.vertexInput.attributes[1].location = 0U;

    if (!Check(
        !device.CreateGraphicsPipeline(
            invalidDuplicateLocationPipeline
        ).Succeeded(),
        "Duplicate vertex attribute locations must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidFormatPipeline = pipelineDesc;
    invalidFormatPipeline.vertexInput.attributes[0].format =
        static_cast<VertexAttributeFormat>(255U);

    if (!Check(
        !device.CreateGraphicsPipeline(invalidFormatPipeline).Succeeded(),
        "Unsupported vertex attribute formats must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidAlignmentPipeline = pipelineDesc;
    invalidAlignmentPipeline.vertexInput.attributes[1].offsetBytes = 14U;

    if (!Check(
        !device.CreateGraphicsPipeline(invalidAlignmentPipeline).Succeeded(),
        "Misaligned floating-point vertex attributes must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidEmptyStridePipeline = pipelineDesc;
    invalidEmptyStridePipeline.vertexInput.strideBytes = 20U;
    invalidEmptyStridePipeline.vertexInput.attributes.clear();

    if (!Check(
        !device.CreateGraphicsPipeline(invalidEmptyStridePipeline).Succeeded(),
        "An empty vertex layout must use a zero stride."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidHandlePipeline = pipelineDesc;
    invalidHandlePipeline.vertexShader = {};

    if (!Check(
        !device.CreateGraphicsPipeline(invalidHandlePipeline).Succeeded(),
        "Invalid shader handles must be rejected."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc invalidDescriptorLayoutPipeline = pipelineDesc;
    invalidDescriptorLayoutPipeline.descriptorSetLayouts = {
        Katz::Render::DescriptorSetLayoutHandle{}
    };

    if (!Check(
        !device.CreateGraphicsPipeline(
            invalidDescriptorLayoutPipeline
        ).Succeeded(),
        "Pipelines with invalid descriptor set layouts must be rejected."
    ))
        return EXIT_FAILURE;

    const auto createdPipeline =
        device.CreateGraphicsPipeline(pipelineDesc);

    if (!Check(
        createdPipeline.Succeeded(),
        "Valid graphics pipeline creation should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.IsGraphicsPipelineValid(createdPipeline.handle),
        "New graphics pipeline handle should be valid."
    ))
        return EXIT_FAILURE;

    const auto storedPipelineDescription =
        device.GetGraphicsPipelineDesc(createdPipeline.handle);

    if (!Check(
        storedPipelineDescription.has_value() &&
        storedPipelineDescription->vertexShader ==
            vertexPipelineShader.handle &&
        storedPipelineDescription->fragmentShader ==
            secondShader.handle &&
        storedPipelineDescription->descriptorSetLayouts.size() == 1U &&
        storedPipelineDescription->descriptorSetLayouts[0] ==
            descriptorSetLayout.handle &&
        storedPipelineDescription->topology ==
            PrimitiveTopology::TriangleList &&
        storedPipelineDescription->vertexInput.strideBytes == 20U &&
        storedPipelineDescription->vertexInput.attributes.size() == 2U &&
        storedPipelineDescription->vertexInput.attributes[0].location == 0U &&
        storedPipelineDescription->vertexInput.attributes[0].format ==
            VertexAttributeFormat::Float32x3 &&
        storedPipelineDescription->vertexInput.attributes[0].offsetBytes == 0U &&
        storedPipelineDescription->vertexInput.attributes[1].location == 1U &&
        storedPipelineDescription->vertexInput.attributes[1].format ==
            VertexAttributeFormat::Float32x2 &&
        storedPipelineDescription->vertexInput.attributes[1].offsetBytes == 12U &&
        storedPipelineDescription->rasterization.polygonMode ==
            PolygonMode::Line &&
        storedPipelineDescription->rasterization.cullMode ==
            CullMode::Back &&
        storedPipelineDescription->rasterization.frontFace ==
            FrontFace::Clockwise &&
        storedPipelineDescription->depthState.testEnable &&
        storedPipelineDescription->depthState.writeEnable &&
        storedPipelineDescription->depthState.compareOperation ==
            CompareOperation::GreaterOrEqual &&
        storedPipelineDescription->colorBlend.enabled &&
        storedPipelineDescription->colorBlend.sourceColorFactor ==
            BlendFactor::SourceAlpha &&
        storedPipelineDescription->colorBlend.destinationColorFactor ==
            BlendFactor::OneMinusSourceAlpha &&
        storedPipelineDescription->colorBlend.colorOperation ==
            BlendOperation::Add &&
        storedPipelineDescription->colorBlend.sourceAlphaFactor ==
            BlendFactor::One &&
        storedPipelineDescription->colorBlend.destinationAlphaFactor ==
            BlendFactor::Zero &&
        storedPipelineDescription->colorBlend.alphaOperation ==
            BlendOperation::Max &&
        storedPipelineDescription->colorBlend.writeMask ==
            (ColorWriteMask::Red |
             ColorWriteMask::Green |
             ColorWriteMask::Alpha),
        "Pipeline vertex, rasterization, depth, and blend states should be preserved."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc secondPipelineDesc = pipelineDesc;
    secondPipelineDesc.topology = PrimitiveTopology::LineList;
    secondPipelineDesc.depthState = {};
    secondPipelineDesc.colorBlend = {};
    secondPipelineDesc.descriptorSetLayouts.clear();

    const auto secondPipeline =
        device.CreateGraphicsPipeline(secondPipelineDesc);

    if (!Check(
        secondPipeline.Succeeded(),
        "A second graphics pipeline within the device limit should succeed."
    ))
        return EXIT_FAILURE;

    const auto storedSecondPipelineDescription =
        device.GetGraphicsPipelineDesc(secondPipeline.handle);

    if (!Check(
        storedSecondPipelineDescription.has_value() &&
        !storedSecondPipelineDescription->colorBlend.enabled &&
        storedSecondPipelineDescription->colorBlend.sourceColorFactor ==
            BlendFactor::One &&
        storedSecondPipelineDescription->colorBlend.destinationColorFactor ==
            BlendFactor::Zero &&
        storedSecondPipelineDescription->colorBlend.colorOperation ==
            BlendOperation::Add &&
        storedSecondPipelineDescription->colorBlend.alphaOperation ==
            BlendOperation::Add &&
        storedSecondPipelineDescription->colorBlend.writeMask ==
            ColorWriteMask::All,
        "Default color blend state should be preserved."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateGraphicsPipeline(pipelineDesc).Succeeded(),
        "Graphics pipeline creation beyond the device limit must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DestroyGraphicsPipeline(createdPipeline.handle, error),
        "Destroying a valid graphics pipeline should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsGraphicsPipelineValid(createdPipeline.handle),
        "Destroyed graphics pipeline handle must become invalid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyGraphicsPipeline(createdPipeline.handle, error),
        "Destroying a stale graphics pipeline handle must fail."
    ))
        return EXIT_FAILURE;

    const auto reusedPipeline =
        device.CreateGraphicsPipeline(pipelineDesc);

    if (!Check(
        reusedPipeline.Succeeded(),
        "Graphics pipeline slot should be reusable."
    ))
        return EXIT_FAILURE;

    if (!Check(
        reusedPipeline.handle.index == createdPipeline.handle.index &&
        reusedPipeline.handle.generation !=
            createdPipeline.handle.generation,
        "Reused pipeline slots must have a different generation."
    ))
        return EXIT_FAILURE;

    // Material creation and validation.
    if (!Check(
        device.IsDescriptorSetComplete(descriptorSet.handle) &&
        !device.IsDescriptorSetComplete(incompleteDescriptorSet.handle),
        "Descriptor completeness queries should distinguish populated sets."
    ))
        return EXIT_FAILURE;

    MaterialDesc materialDesc;
    materialDesc.pipeline = reusedPipeline.handle;
    materialDesc.descriptorSets = {descriptorSet.handle};

    const auto material = Material::Create(device, materialDesc, error);

    if (!Check(
        material.has_value(),
        "A material with a compatible pipeline and descriptor set should be created."
    ))
        return EXIT_FAILURE;

    if (!Check(
        material->IsValid(),
        "A newly created material should be valid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        material->GetDesc().pipeline == reusedPipeline.handle &&
        material->GetDesc().descriptorSets.size() == 1U &&
        material->GetDesc().descriptorSets[0] == descriptorSet.handle,
        "Material descriptions should preserve their pipeline and descriptor sets."
    ))
        return EXIT_FAILURE;

    MaterialDesc invalidMaterialDesc = materialDesc;
    invalidMaterialDesc.pipeline = {};

    if (!Check(
        !Material::Create(device, invalidMaterialDesc, error).has_value(),
        "Materials with invalid pipeline handles must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMaterialDesc = materialDesc;
    invalidMaterialDesc.pipeline = createdPipeline.handle;

    if (!Check(
        !Material::Create(device, invalidMaterialDesc, error).has_value(),
        "Materials with stale pipeline handles must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMaterialDesc = materialDesc;
    invalidMaterialDesc.descriptorSets.clear();

    if (!Check(
        !Material::Create(device, invalidMaterialDesc, error).has_value(),
        "Materials missing required descriptor sets must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMaterialDesc = materialDesc;
    invalidMaterialDesc.descriptorSets.push_back(descriptorSet.handle);

    if (!Check(
        !Material::Create(device, invalidMaterialDesc, error).has_value(),
        "Materials with excess descriptor sets must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMaterialDesc = materialDesc;
    invalidMaterialDesc.descriptorSets = {alternateDescriptorSet.handle};

    if (!Check(
        !Material::Create(device, invalidMaterialDesc, error).has_value(),
        "Materials with incompatible descriptor set layouts must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMaterialDesc = materialDesc;
    invalidMaterialDesc.descriptorSets = {incompleteDescriptorSet.handle};

    if (!Check(
        !Material::Create(device, invalidMaterialDesc, error).has_value(),
        "Materials with incomplete descriptor sets must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMaterialDesc = materialDesc;
    invalidMaterialDesc.descriptorSets = {
        Katz::Render::DescriptorSetHandle{}
    };

    if (!Check(
        !Material::Create(device, invalidMaterialDesc, error).has_value(),
        "Materials with invalid descriptor set handles must be rejected."
    ))
        return EXIT_FAILURE;

    BufferDesc indexBufferDesc;
    indexBufferDesc.sizeBytes = 32U;
    indexBufferDesc.usage = BufferUsage::Index;

    std::array<std::byte, 32> indexInitialData{};
    const std::array<std::uint32_t, 2> validIndexValues{1U, 2U};
    const std::uint16_t outOfRangeIndex = 6U;

    std::memcpy(
        indexInitialData.data(),
        validIndexValues.data(),
        sizeof(validIndexValues)
    );

    std::memcpy(
        indexInitialData.data() + 14U * sizeof(std::uint16_t),
        &outOfRangeIndex,
        sizeof(outOfRangeIndex)
    );

    const auto indexBuffer =
        device.CreateBuffer(indexBufferDesc, indexInitialData);

    if (!Check(
        indexBuffer.Succeeded(),
        "Index buffer creation should succeed."
    ))
        return EXIT_FAILURE;

    // Mesh creation and buffer-range validation.
    MeshDesc indexedMeshDesc;
    indexedMeshDesc.vertexBuffer = reused.handle;
    indexedMeshDesc.vertexCount = 6U;
    indexedMeshDesc.vertexStrideBytes = 20U;
    indexedMeshDesc.indexBuffer = indexBuffer.handle;
    indexedMeshDesc.indexCount = 6U;
    indexedMeshDesc.indexType = IndexType::UInt16;

    const auto indexedMesh =
        Mesh::Create(device, indexedMeshDesc, error);

    if (!Check(
        indexedMesh.has_value() && indexedMesh->IsValid(),
        "A valid indexed mesh should be created."
    ))
        return EXIT_FAILURE;

    if (!Check(
        indexedMesh->GetDesc().vertexBuffer == reused.handle &&
        indexedMesh->GetDesc().indexBuffer == indexBuffer.handle &&
        indexedMesh->GetDesc().vertexCount == 6U &&
        indexedMesh->GetDesc().indexCount == 6U,
        "Mesh descriptions should preserve their buffer configuration."
    ))
        return EXIT_FAILURE;

    MeshDesc nonIndexedMeshDesc = indexedMeshDesc;
    nonIndexedMeshDesc.indexBuffer.reset();
    nonIndexedMeshDesc.indexBufferOffset = 0U;
    nonIndexedMeshDesc.indexCount = 0U;

    const auto nonIndexedMesh =
        Mesh::Create(device, nonIndexedMeshDesc, error);

    if (!Check(
        nonIndexedMesh.has_value() && nonIndexedMesh->IsValid(),
        "A valid non-indexed mesh should be created."
    ))
        return EXIT_FAILURE;

    MeshDesc invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.vertexBuffer = {};

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Meshes with invalid vertex handles must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.vertexBuffer = indexBuffer.handle;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Index buffers must not be accepted as mesh vertex buffers."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.vertexStrideBytes = 0U;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Meshes with zero vertex stride must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.vertexCount = 0U;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Meshes with zero vertices must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.vertexCount = 7U;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Meshes exceeding vertex buffer capacity must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.vertexBufferOffset = 120U;
    invalidMeshDesc.vertexCount = 1U;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Meshes with insufficient vertex data after their offset must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.indexBuffer = reused.handle;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Vertex buffers must not be accepted as mesh index buffers."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.indexCount = 0U;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Indexed meshes with zero indices must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.indexCount = 17U;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Meshes exceeding index buffer capacity must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.indexBufferOffset = 1U;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Misaligned mesh index buffer offsets must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = indexedMeshDesc;
    invalidMeshDesc.indexType = static_cast<IndexType>(255U);

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Meshes with unsupported index types must be rejected."
    ))
        return EXIT_FAILURE;

    invalidMeshDesc = nonIndexedMeshDesc;
    invalidMeshDesc.indexCount = 1U;

    if (!Check(
        !Mesh::Create(device, invalidMeshDesc, error).has_value(),
        "Non-indexed meshes must not specify an index count."
    ))
        return EXIT_FAILURE;

    // Renderable creation, transform validation, and compatibility.
    Transform3D initialTransform;
    initialTransform.position = {1.0F, 2.0F, 3.0F};
    initialTransform.rotation =
        Katz::Math::Quaternion::FromEulerRadians({0.0F, 0.5F, 0.0F});
    initialTransform.scale = {1.0F, 1.0F, 1.0F};

    // Camera and object uniform data preparation and upload.
    Katz::Math::CameraDesc uploadCameraDesc;
    uploadCameraDesc.transform.position = {2.0F, 3.0F, 4.0F};

    const auto uploadCamera = Katz::Math::Camera::Create(
        uploadCameraDesc,
        error
    );

    if (!Check(
        uploadCamera.has_value(),
        "Camera for uniform upload tests should be valid."
    ))
        return EXIT_FAILURE;

    Katz::Render::LightingSettings lightingSettings{};
    lightingSettings.lightDirection = {-0.45F, 0.80F, 0.60F};
    lightingSettings.lightColor = {0.90F, 0.80F, 0.70F};
    lightingSettings.lightIntensity = 0.75F;
    lightingSettings.ambientStrength = 0.20F;
    lightingSettings.diffuseStrength = 0.85F;
    lightingSettings.pointLightCount = 1U;
    lightingSettings.pointLights[0].position = {1.0F, 2.0F, 3.0F};
    lightingSettings.pointLights[0].color = {0.4F, 0.6F, 1.0F};
    lightingSettings.pointLights[0].intensity = 2.0F;
    lightingSettings.pointLights[0].range = 12.0F;
    lightingSettings.pointLights[0].attenuationConstant = 1.0F;
    lightingSettings.pointLights[0].attenuationLinear = 0.08F;
    lightingSettings.pointLights[0].attenuationQuadratic = 0.02F;

    lightingSettings.spotLightCount = 1U;
    lightingSettings.spotLights[0].position = {4.0F, 5.0F, 6.0F};
    lightingSettings.spotLights[0].direction = {0.0F, -2.0F, 0.0F};
    lightingSettings.spotLights[0].color = {0.7F, 0.8F, 1.0F};
    lightingSettings.spotLights[0].intensity = 3.0F;
    lightingSettings.spotLights[0].range = 18.0F;
    lightingSettings.spotLights[0].innerConeAngleRadians = 0.25F;
    lightingSettings.spotLights[0].outerConeAngleRadians = 0.50F;
    lightingSettings.spotLights[0].attenuationConstant = 0.8F;
    lightingSettings.spotLights[0].attenuationLinear = 0.07F;
    lightingSettings.spotLights[0].attenuationQuadratic = 0.015F;

    Katz::Render::LightingUniformData lightingUniformData{};

    if (!Check(
        Katz::Render::BuildLightingUniformData(
            lightingSettings,
            lightingUniformData,
            error
        ),
        "Valid lighting settings should produce uniform data."
    ))
        return EXIT_FAILURE;

    const float normalizedDirectionLengthSquared =
        lightingUniformData.lightDirection[0] *
            lightingUniformData.lightDirection[0] +
        lightingUniformData.lightDirection[1] *
            lightingUniformData.lightDirection[1] +
        lightingUniformData.lightDirection[2] *
            lightingUniformData.lightDirection[2];

    if (!Check(
        normalizedDirectionLengthSquared > 0.999F &&
        normalizedDirectionLengthSquared < 1.001F &&
        lightingUniformData.lightDirection[3] == 0.0F &&
        lightingUniformData.lightColorIntensity[0] == 0.90F &&
        lightingUniformData.lightColorIntensity[1] == 0.80F &&
        lightingUniformData.lightColorIntensity[2] == 0.70F &&
        lightingUniformData.lightColorIntensity[3] == 0.75F &&
        lightingUniformData.surfaceResponse[0] == 0.20F &&
        lightingUniformData.surfaceResponse[1] == 0.85F &&
        lightingUniformData.surfaceResponse[2] == 1.0F &&
        lightingUniformData.surfaceResponse[3] == 1.0F &&
        lightingUniformData.pointLights[0].positionRange[0] == 1.0F &&
        lightingUniformData.pointLights[0].positionRange[1] == 2.0F &&
        lightingUniformData.pointLights[0].positionRange[2] == 3.0F &&
        lightingUniformData.pointLights[0].positionRange[3] == 12.0F &&
        lightingUniformData.pointLights[0].colorIntensity[3] == 2.0F &&
        lightingUniformData.pointLights[0].attenuation[0] == 1.0F &&
        lightingUniformData.surfaceResponse[3] == 1.0F &&
        lightingUniformData.spotLights[0].positionRange[0] == 4.0F &&
        lightingUniformData.spotLights[0].positionRange[1] == 5.0F &&
        lightingUniformData.spotLights[0].positionRange[2] == 6.0F &&
        lightingUniformData.spotLights[0].positionRange[3] == 18.0F &&
        std::abs(lightingUniformData.spotLights[0].directionOuterCos[1] + 1.0F) < 1.0e-5F &&
        std::abs(
            lightingUniformData.spotLights[0].directionOuterCos[3] -
            std::cos(0.50F)
        ) < 1.0e-5F &&
        std::abs(
            lightingUniformData.spotLights[0].attenuationInnerCos[3] -
            std::cos(0.25F)
        ) < 1.0e-5F,
        "Lighting uniforms should contain a normalized direction and configured light response."
    ))
        return EXIT_FAILURE;

    Katz::Render::LightingSettings invalidLightingSettings = lightingSettings;
    invalidLightingSettings.lightDirection = {0.0F, 0.0F, 0.0F};

    if (!Check(
        !Katz::Render::BuildLightingUniformData(
            invalidLightingSettings,
            lightingUniformData,
            error
        ) &&
        !error.empty(),
        "Lighting with a zero direction must be rejected."
    ))
        return EXIT_FAILURE;

    invalidLightingSettings = lightingSettings;
    invalidLightingSettings.ambientStrength = 1.5F;

    if (!Check(
        !Katz::Render::BuildLightingUniformData(
            invalidLightingSettings,
            lightingUniformData,
            error
        ) &&
        !error.empty(),
        "Lighting with an out-of-range ambient strength must be rejected."
    ))
        return EXIT_FAILURE;

    invalidLightingSettings = lightingSettings;
    invalidLightingSettings.pointLights[0].range = 0.0F;

    if (!Check(
        !Katz::Render::BuildLightingUniformData(
            invalidLightingSettings,
            lightingUniformData,
            error
        ) &&
        !error.empty(),
        "Point lights with a zero range must be rejected."
    ))
        return EXIT_FAILURE;

    invalidLightingSettings = lightingSettings;
    invalidLightingSettings.pointLights[0].attenuationConstant = 0.0F;
    invalidLightingSettings.pointLights[0].attenuationLinear = 0.0F;
    invalidLightingSettings.pointLights[0].attenuationQuadratic = 0.0F;

    if (!Check(
        !Katz::Render::BuildLightingUniformData(
            invalidLightingSettings,
            lightingUniformData,
            error
        ) &&
        !error.empty(),
        "Point lights with zero attenuation coefficients must be rejected."
    ))
        return EXIT_FAILURE;

    invalidLightingSettings = lightingSettings;
    invalidLightingSettings.pointLightCount =
        Katz::Render::MaximumPointLights + 1U;

    if (!Check(
        !Katz::Render::BuildLightingUniformData(
            invalidLightingSettings,
            lightingUniformData,
            error
        ) &&
        !error.empty(),
        "Point light counts above the supported maximum must be rejected."
    ))
        return EXIT_FAILURE;

    invalidLightingSettings = lightingSettings;
    invalidLightingSettings.spotLights[0].direction = {0.0F, 0.0F, 0.0F};

    if (!Check(
        !Katz::Render::BuildLightingUniformData(
            invalidLightingSettings,
            lightingUniformData,
            error
        ) &&
        !error.empty(),
        "Spotlights with a zero direction must be rejected."
    ))
        return EXIT_FAILURE;

    invalidLightingSettings = lightingSettings;
    invalidLightingSettings.spotLights[0].innerConeAngleRadians = 0.70F;

    if (!Check(
        !Katz::Render::BuildLightingUniformData(
            invalidLightingSettings,
            lightingUniformData,
            error
        ) &&
        !error.empty(),
        "Spotlights with invalid inner and outer cone angles must be rejected."
    ))
        return EXIT_FAILURE;

    invalidLightingSettings = lightingSettings;
    invalidLightingSettings.spotLightCount =
        Katz::Render::MaximumSpotLights + 1U;

    if (!Check(
        !Katz::Render::BuildLightingUniformData(
            invalidLightingSettings,
            lightingUniformData,
            error
        ) &&
        !error.empty(),
        "Spotlight counts above the supported maximum must be rejected."
    ))
        return EXIT_FAILURE;

    BufferDesc lightingUniformBufferDesc;
    lightingUniformBufferDesc.sizeBytes =
        sizeof(Katz::Render::LightingUniformData);
    lightingUniformBufferDesc.usage = BufferUsage::Uniform;

    const auto lightingUniformBuffer =
        device.CreateBuffer(lightingUniformBufferDesc);

    if (!Check(
        lightingUniformBuffer.Succeeded(),
        "Lighting uniform buffer creation should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        Katz::Render::WriteLightingUniformBuffer(
            device,
            lightingUniformBuffer.handle,
            0U,
            lightingSettings,
            error
        ),
        "Valid lighting uniforms should upload to a uniform buffer."
    ))
        return EXIT_FAILURE;

    CameraUniformData cameraUniformData{};

    if (!Check(
        BuildCameraUniformData(
            *uploadCamera,
            cameraUniformData,
            error
        ) &&
        cameraUniformData.cameraPosition[0] == 2.0F &&
        cameraUniformData.cameraPosition[1] == 3.0F &&
        cameraUniformData.cameraPosition[2] == 4.0F &&
        cameraUniformData.cameraPosition[3] == 1.0F,
        "Camera uniform data should contain the view-projection matrix and world position."
    ))
        return EXIT_FAILURE;

    // The renderer must flip clip-space Y relative to the engine's
    // world-up camera convention for Vulkan's positive-height viewport.
    const auto sourceViewProjection =
        uploadCamera->GetViewProjectionMatrix().Data();

    if (!Check(
        cameraUniformData.viewProjection[1U] == -sourceViewProjection[1U] &&
        cameraUniformData.viewProjection[5U] == -sourceViewProjection[5U] &&
        cameraUniformData.viewProjection[9U] == -sourceViewProjection[9U] &&
        cameraUniformData.viewProjection[13U] == -sourceViewProjection[13U],
        "Camera uniform upload should flip clip-space Y for Vulkan."
    ))
        return EXIT_FAILURE;

    if (!Check(
        WriteCameraUniformBuffer(
            device,
            cameraUniformBuffer.handle,
            0U,
            *uploadCamera,
            error
        ),
        "Camera uniform data should upload to a valid uniform buffer."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !WriteCameraUniformBuffer(
            device,
            cameraUniformBuffer.handle,
            64U,
            *uploadCamera,
            error
        ),
        "Camera uniform uploads exceeding buffer capacity must fail."
    ))
        return EXIT_FAILURE;

    ObjectUniformData objectUniformData{};

    if (!Check(
        BuildObjectUniformData(
            initialTransform,
            objectUniformData,
            error
        ) &&
        objectUniformData.model[12] == 1.0F &&
        objectUniformData.model[13] == 2.0F &&
        objectUniformData.model[14] == 3.0F,
        "Object uniform data should contain the model matrix."
    ))
        return EXIT_FAILURE;

    if (!Check(
        WriteObjectUniformBuffer(
            device,
            descriptorUniformBuffer.handle,
            0U,
            initialTransform,
            error
        ),
        "Object uniform data should upload to a valid uniform buffer."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !WriteObjectUniformBuffer(
            device,
            reused.handle,
            0U,
            initialTransform,
            error
        ),
        "Object uniform uploads must reject non-uniform buffers."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !WriteObjectUniformBuffer(
            device,
            descriptorUniformBuffer.handle,
            1U,
            initialTransform,
            error
        ),
        "Object uniform uploads exceeding buffer capacity must fail."
    ))
        return EXIT_FAILURE;

    RenderableDesc indexedRenderableDesc;
    indexedRenderableDesc.mesh = *indexedMesh;
    indexedRenderableDesc.material = *material;
    indexedRenderableDesc.transform = initialTransform;
    indexedRenderableDesc.objectUniformBuffer =
        descriptorUniformBuffer.handle;

    auto indexedRenderable =
        Renderable::Create(device, indexedRenderableDesc, error);

    if (!Check(
        indexedRenderable.has_value() && indexedRenderable->IsValid(),
        "A compatible indexed renderable should be created."
    ))
        return EXIT_FAILURE;

    RenderableDesc invalidObjectBufferRenderableDesc =
        indexedRenderableDesc;
    invalidObjectBufferRenderableDesc.objectUniformBuffer = reused.handle;

    if (!Check(
        !Renderable::Create(
            device,
            invalidObjectBufferRenderableDesc,
            error
        ).has_value(),
        "Renderable object uniform buffers must have uniform usage."
    ))
        return EXIT_FAILURE;

    invalidObjectBufferRenderableDesc = indexedRenderableDesc;
    invalidObjectBufferRenderableDesc.objectUniformBufferOffset = 1U;

    if (!Check(
        !Renderable::Create(
            device,
            invalidObjectBufferRenderableDesc,
            error
        ).has_value(),
        "Renderable object uniform buffers must have sufficient capacity."
    ))
        return EXIT_FAILURE;

    RenderableDesc nonIndexedRenderableDesc = indexedRenderableDesc;
    nonIndexedRenderableDesc.mesh = *nonIndexedMesh;

    const auto nonIndexedRenderable =
        Renderable::Create(device, nonIndexedRenderableDesc, error);

    if (!Check(
        nonIndexedRenderable.has_value() && nonIndexedRenderable->IsValid(),
        "A compatible non-indexed renderable should be created."
    ))
        return EXIT_FAILURE;

    // Render queue creation, submission and validation.
    RenderQueue renderQueue(device);

    if (!Check(
        renderQueue.IsEmpty() && renderQueue.Size() == 0U,
        "A new render queue should be empty."
    ))
        return EXIT_FAILURE;

    if (!Check(
        renderQueue.Submit(*indexedRenderable, error) &&
        renderQueue.Submit(*nonIndexedRenderable, error),
        "Valid renderables should be submitted to the queue."
    ))
        return EXIT_FAILURE;

    if (!Check(
        renderQueue.Size() == 2U && !renderQueue.IsEmpty(),
        "Render queue size should match its submitted renderables."
    ))
        return EXIT_FAILURE;

    Renderable invalidRenderable;

    if (!Check(
        !renderQueue.Submit(invalidRenderable, error) &&
        renderQueue.Size() == 2U,
        "Invalid renderables must be rejected without changing the queue."
    ))
        return EXIT_FAILURE;

    if (!Check(
        indexedRenderable->GetDesc().transform.position.x == 1.0F &&
        indexedRenderable->GetDesc().transform.position.y == 2.0F &&
        indexedRenderable->GetDesc().transform.position.z == 3.0F &&
        indexedRenderable->GetDesc().transform.rotation == initialTransform.rotation &&
        indexedRenderable->GetDesc().transform.scale.x == 1.0F,
        "Renderable transform values should be preserved."
    ))
        return EXIT_FAILURE;

    Transform3D updatedTransform = initialTransform;
    updatedTransform.position.x = 4.0F;

    if (!Check(
        indexedRenderable->SetTransform(updatedTransform, error) &&
        indexedRenderable->GetDesc().transform.position.x == 4.0F,
        "Renderable transforms should be updateable."
    ))
        return EXIT_FAILURE;

    Transform3D invalidTransform = updatedTransform;
    invalidTransform.scale.y =
        std::numeric_limits<float>::infinity();

    if (!Check(
        !indexedRenderable->SetTransform(invalidTransform, error) &&
        indexedRenderable->GetDesc().transform.scale.y == 1.0F,
        "Non-finite transforms must be rejected without changing stored state."
    ))
        return EXIT_FAILURE;

    RenderableDesc invalidRenderableDesc = indexedRenderableDesc;
    invalidRenderableDesc.transform.position.x =
        std::numeric_limits<float>::quiet_NaN();

    if (!Check(
        !Renderable::Create(device, invalidRenderableDesc, error).has_value(),
        "Renderable creation must reject non-finite transforms."
    ))
        return EXIT_FAILURE;

    MeshDesc mismatchedStrideMeshDesc = indexedMeshDesc;
    mismatchedStrideMeshDesc.vertexStrideBytes = 16U;

    const auto mismatchedStrideMesh =
        Mesh::Create(device, mismatchedStrideMeshDesc, error);

    if (!Check(
        mismatchedStrideMesh.has_value(),
        "A mesh with a valid but different stride should be independently creatable."
    ))
        return EXIT_FAILURE;

    invalidRenderableDesc = indexedRenderableDesc;
    invalidRenderableDesc.mesh = *mismatchedStrideMesh;

    if (!Check(
        !Renderable::Create(device, invalidRenderableDesc, error).has_value(),
        "Renderable creation must reject mesh and pipeline stride mismatches."
    ))
        return EXIT_FAILURE;

    NullRenderDevice foreignDevice;
    RenderDeviceDesc foreignDeviceDesc = deviceDesc;
    foreignDeviceDesc.applicationName = "Katz Renderable Compatibility Tests";
    std::string foreignDeviceError;

    if (!Check(
        foreignDevice.Initialize(foreignDeviceDesc, foreignDeviceError),
        "A second render device should initialize for compatibility testing."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !Renderable::Create(
            foreignDevice,
            indexedRenderableDesc,
            error
        ).has_value(),
        "Meshes and materials from another device must be rejected."
    ))
        return EXIT_FAILURE;

    RenderQueue foreignQueue(foreignDevice);

    if (!Check(
        !foreignQueue.Submit(*indexedRenderable, error),
        "A queue must reject renderables from another device."
    ))
        return EXIT_FAILURE;

    foreignDevice.Shutdown();

    // Pipeline-owned shader snapshots must survive source destruction.
    if (!Check(
        device.DestroyShader(vertexPipelineShader.handle, error),
        "Destroying the pipeline's source vertex shader should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DestroyShader(secondShader.handle, error),
        "Destroying the pipeline's source fragment shader should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DestroyShader(reusedShader.handle, error),
        "Destroying the source compute shader should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.IsGraphicsPipelineValid(reusedPipeline.handle) &&
        device.IsGraphicsPipelineValid(secondPipeline.handle),
        "Pipelines must remain valid after source shader destruction."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.GetGraphicsPipelineDesc(reusedPipeline.handle).has_value(),
        "Pipeline description must remain accessible after shader destruction."
    ))
        return EXIT_FAILURE;


    // --------------------------------------------------------
    // Command recording and draw submission tests.
    // --------------------------------------------------------

    // Commands cannot be recorded outside a frame.
    if (!Check(
        !device.BindGraphicsPipeline(reusedPipeline.handle, error),
        "Pipeline binding outside a frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindDescriptorSet(0U, descriptorSet.handle, error),
        "Descriptor set binding outside a frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !material->Bind(error),
        "Material binding outside a render frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !indexedMesh->Draw(error),
        "Mesh drawing outside a render frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !indexedRenderable->Draw(error),
        "Renderable drawing outside a render frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !renderQueue.Execute(error) &&
        renderQueue.Size() == 2U,
        "Queue execution outside a frame must fail and preserve its entries."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindVertexBuffer(reused.handle, 0U, error),
        "Vertex buffer binding outside a frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(3U, 1U, 0U, 0U, error),
        "Draw outside a frame must fail."
    ))
        return EXIT_FAILURE;

    const Katz::Render::RenderViewport validViewport{
        0.0F, 0.0F, 4.0F, 4.0F, 0.0F, 1.0F
    };

    const Katz::Render::ScissorRect validScissor{
        0, 0, 4U, 4U
    };

    const Katz::Render::ClearColorValue validClearColor{
        0.1F, 0.2F, 0.3F, 1.0F
    };

    if (!Check(
        !device.BindRenderTarget(reusedRenderTarget.handle, error),
        "Render target binding outside a frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.SetViewport(validViewport, error),
        "Viewport changes outside a frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.SetScissor(validScissor, error),
        "Scissor changes outside a frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.ClearColor(validClearColor, error),
        "Color clears outside a frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.ClearDepth(1.0F, error),
        "Depth clears outside a frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BeginFrame(error),
        "Command recording frame should begin successfully."
    ))
        return EXIT_FAILURE;

    // Draws require a pipeline and vertex buffer.
    if (!Check(
        !device.Draw(3U, 1U, 0U, 0U, error),
        "Draw without a bound pipeline must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindGraphicsPipeline({}, error),
        "Invalid pipeline handles must be rejected during binding."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindGraphicsPipeline(reusedPipeline.handle, error),
        "Valid graphics pipeline binding should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindDescriptorSet(
            0U,
            Katz::Render::DescriptorSetHandle{},
            error
        ),
        "Invalid descriptor set handles must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindDescriptorSet(
            0U,
            alternateDescriptorSet.handle,
            error
        ),
        "Descriptor sets with incompatible layouts must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindDescriptorSet(
            1U,
            descriptorSet.handle,
            error
        ),
        "Descriptor set indices outside the pipeline layout must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindDescriptorSet(
            0U,
            incompleteDescriptorSet.handle,
            error
        ),
        "Incomplete descriptor sets must not be bound."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindVertexBuffer(indexBuffer.handle, 0U, error),
        "Index buffers must not be accepted as vertex buffers."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindVertexBuffer(reused.handle, 0U, error),
        "Valid vertex buffer binding should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(3U, 1U, 0U, 0U, error),
        "Draw without a bound render target must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindRenderTarget(reusedRenderTarget.handle, error),
        "Valid render target binding should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindRenderTarget({}, error),
        "Invalid render target handles must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyRenderTarget(reusedRenderTarget.handle, error),
        "A render target bound during a frame must not be destroyable."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.SetViewport(
            Katz::Render::RenderViewport{
                0.0F, 0.0F, 0.0F, 4.0F, 0.0F, 1.0F
            },
            error
        ),
        "Zero-width viewports must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.SetViewport(
            Katz::Render::RenderViewport{
                3.0F, 0.0F, 2.0F, 1.0F, 0.0F, 1.0F
            },
            error
        ),
        "Viewports extending beyond the render target must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.SetViewport(
            Katz::Render::RenderViewport{
                0.0F, 0.0F, 4.0F, 4.0F, 0.8F, 0.2F
            },
            error
        ),
        "Invalid viewport depth ranges must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.SetViewport(validViewport, error),
        "A valid viewport should be accepted."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.SetScissor(
            Katz::Render::ScissorRect{0, 0, 0U, 4U},
            error
        ),
        "Zero-width scissor rectangles must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.SetScissor(
            Katz::Render::ScissorRect{-1, 0, 1U, 1U},
            error
        ),
        "Negative scissor origins must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.SetScissor(
            Katz::Render::ScissorRect{3, 0, 2U, 1U},
            error
        ),
        "Scissor rectangles extending beyond the target must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.SetScissor(validScissor, error),
        "A valid scissor rectangle should be accepted."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.ClearColor(
            Katz::Render::ClearColorValue{1.1F, 0.0F, 0.0F, 1.0F},
            error
        ),
        "Out-of-range clear color components must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.ClearColor(validClearColor, error),
        "A valid color clear should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.ClearDepth(1.1F, error),
        "Out-of-range depth clear values must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.ClearDepth(1.0F, error),
        "A valid depth clear should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindIndexBuffer(
            reused.handle,
            0U,
            IndexType::UInt16,
            error
        ),
        "Vertex buffers must not be accepted as index buffers."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindIndexBuffer(
            indexBuffer.handle,
            1U,
            IndexType::UInt16,
            error
        ),
        "Misaligned index buffer offsets must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.BindIndexBuffer(
            indexBuffer.handle,
            0U,
            static_cast<IndexType>(255U),
            error
        ),
        "Unsupported index types must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(0U, 1U, 0U, 0U, error),
        "Zero-vertex draw commands must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(3U, 0U, 0U, 0U, error),
        "Zero-instance draw commands must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(3U, 1U, 0U, 0U, error),
        "Draws with required descriptor sets unbound must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyDescriptorSet(incompleteDescriptorSet.handle, error),
        "Descriptor sets must not be destroyed during an active frame."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.WriteDescriptorBuffer(
            descriptorSet.handle,
            0U,
            0U,
            descriptorUniformBuffer.handle,
            0U,
            64U,
            error
        ),
        "Descriptor writes during an active frame must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        material->Bind(error),
        "A valid material should bind its pipeline and descriptor sets."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DestroyDescriptorSet(descriptorSet.handle, error),
        "A bound descriptor set must not be destroyed during an active frame."
    ))
        return EXIT_FAILURE;

    if (!Check(
        renderQueue.Execute(error),
        "Render queue should draw all submitted renderables."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(1U, 1U, 6U, 0U, error),
        "Draws fetching vertices beyond vertex buffer capacity must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindIndexBuffer(
            indexBuffer.handle,
            0U,
            IndexType::UInt16,
            error
        ),
        "Valid 16-bit index buffer binding should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DrawIndexed(1U, 1U, 16U, 0, 0U, error),
        "Indexed draws beyond index buffer capacity must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DrawIndexed(0U, 1U, 0U, 0, 0U, error),
        "Zero-index draw commands must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DrawIndexed(1U, 1U, 0U, -2, 0U, error),
        "Indexed draws producing negative vertex indices must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.DrawIndexed(1U, 1U, 14U, 0, 0U, error),
        "Indexed draws referencing vertices beyond buffer capacity must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        renderQueue.Size() == 2U,
        "Successful execution should preserve queue entries until cleared."
    ))
        return EXIT_FAILURE;

    renderQueue.Clear();

    if (!Check(
        renderQueue.IsEmpty() && renderQueue.Size() == 0U,
        "Clearing the render queue should remove all submitted renderables."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.EndFrame(error),
        "Command recording frame should submit successfully."
    ))
        return EXIT_FAILURE;

    const auto firstFrameStats = device.GetLastFrameStats();

    if (!Check(
        firstFrameStats.commandCount == 19U &&
        firstFrameStats.drawCallCount == 2U &&
        firstFrameStats.indexedDrawCallCount == 1U &&
        firstFrameStats.clearCallCount == 2U,
        "Submitted frame statistics should count bindings and draw calls."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(3U, 1U, 0U, 0U, error),
        "Draw after frame submission must fail."
    ))
        return EXIT_FAILURE;

    // A new frame must reset pipeline and buffer binding state.
    if (!Check(
        device.BeginFrame(error),
        "A second command recording frame should begin successfully."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(3U, 1U, 0U, 0U, error),
        "Pipeline and buffer bindings must not carry over between frames."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindGraphicsPipeline(secondPipeline.handle, error),
        "Pipeline binding in the second frame should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindVertexBuffer(reused.handle, 0U, error),
        "Vertex buffer binding in the second frame should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindRenderTarget(colorOnlyTarget.handle, error),
        "Color-only render target binding in the second frame should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        material->Bind(error),
        "Material should bind the depth-enabled pipeline and its descriptor set."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.Draw(1U, 1U, 0U, 0U, error),
        "Depth-enabled draws must fail on color-only render targets."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindGraphicsPipeline(secondPipeline.handle, error),
        "Depth-disabled pipeline should be restored for the color-only target."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.ClearDepth(1.0F, error),
        "Depth clears must fail for color-only render targets."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.BindIndexBuffer(
            indexBuffer.handle,
            0U,
            IndexType::UInt32,
            error
        ),
        "Valid 32-bit index buffer binding should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.DrawIndexed(2U, 1U, 0U, -1, 0U, error),
        "Valid 32-bit indexed draw should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.EndFrame(error),
        "Second command frame should submit successfully."
    ))
        return EXIT_FAILURE;

    const auto secondFrameStats = device.GetLastFrameStats();

    if (!Check(
        secondFrameStats.commandCount == 8U &&
        secondFrameStats.drawCallCount == 1U &&
        secondFrameStats.indexedDrawCallCount == 1U &&
        secondFrameStats.clearCallCount == 0U,
        "Second frame statistics should be independent of the first frame."
    ))
        return EXIT_FAILURE;

    // Empty frames must produce zero command and draw statistics.
    if (!Check(
        device.BeginFrame(error),
        "Empty frame should begin successfully."
    ))
        return EXIT_FAILURE;

    if (!Check(
        device.EndFrame(error),
        "Empty frame should submit successfully."
    ))
        return EXIT_FAILURE;

    const auto emptyFrameStats = device.GetLastFrameStats();

    if (!Check(
        emptyFrameStats.commandCount == 0U &&
        emptyFrameStats.drawCallCount == 0U &&
        emptyFrameStats.indexedDrawCallCount == 0U &&
        emptyFrameStats.clearCallCount == 0U,
        "Empty frame statistics should all be zero."
    ))
        return EXIT_FAILURE;

    // Shutdown invalidates outstanding handles.
    device.Shutdown();

    if (!Check(
        !device.IsInitialized(),
        "Shutdown should disable the render device."
    ))
        return EXIT_FAILURE;

    const auto shutdownStats = device.GetLastFrameStats();

    if (!Check(
        shutdownStats.commandCount == 0U &&
        shutdownStats.drawCallCount == 0U &&
        shutdownStats.indexedDrawCallCount == 0U &&
        shutdownStats.clearCallCount == 0U,
        "Shutdown should clear render frame statistics."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsBufferValid(reused.handle),
        "Shutdown must invalidate outstanding buffer handles."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsRenderTargetValid(reusedRenderTarget.handle) &&
        !device.IsRenderTargetValid(colorOnlyTarget.handle),
        "Shutdown must invalidate outstanding render target handles."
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
        !device.IsShaderValid(reusedShader.handle) &&
        !device.IsShaderValid(secondShader.handle),
        "Shutdown must invalidate outstanding shader handles."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsGraphicsPipelineValid(reusedPipeline.handle) &&
        !device.IsGraphicsPipelineValid(secondPipeline.handle),
        "Shutdown must invalidate outstanding graphics pipeline handles."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !material->IsValid(),
        "Materials must become invalid when their render device shuts down."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !indexedMesh->IsValid() &&
        !nonIndexedMesh->IsValid(),
        "Meshes must become invalid when their buffers are destroyed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !indexedRenderable->IsValid() &&
        !nonIndexedRenderable->IsValid(),
        "Renderables must become invalid when their resources are destroyed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !indexedRenderable->Draw(error),
        "Invalid renderables must reject drawing after device shutdown."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !renderQueue.Submit(*indexedRenderable, error) &&
        !renderQueue.Execute(error),
        "Render queues must reject operations after device shutdown."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !indexedMesh->Draw(error),
        "Invalid meshes must reject drawing after device shutdown."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !material->Bind(error),
        "Invalid materials must reject binding after device shutdown."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsDescriptorSetValid(descriptorSet.handle) &&
        !device.IsDescriptorSetValid(incompleteDescriptorSet.handle) &&
        !device.IsDescriptorSetValid(alternateDescriptorSet.handle),
        "Shutdown must invalidate outstanding descriptor set handles."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.IsDescriptorSetLayoutValid(descriptorSetLayout.handle) &&
        !device.IsDescriptorSetLayoutValid(alternateDescriptorSetLayout.handle),
        "Shutdown must invalidate outstanding descriptor set layout handles."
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
        !device.CreateShader(shaderDesc, shaderBytecode).Succeeded(),
        "Shader creation after shutdown must fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !device.CreateGraphicsPipeline(pipelineDesc).Succeeded(),
        "Graphics pipeline creation after shutdown must fail."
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
        !device.IsSamplerValid(reusedSampler.handle) &&
        !device.IsShaderValid(createdShader.handle) &&
        !device.IsShaderValid(secondShader.handle) &&
        !device.IsShaderValid(reusedShader.handle) &&
        !device.IsGraphicsPipelineValid(createdPipeline.handle) &&
        !device.IsGraphicsPipelineValid(secondPipeline.handle) &&
        !device.IsGraphicsPipelineValid(reusedPipeline.handle),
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

    const auto shaderAfterRestart =
        device.CreateShader(shaderDesc, shaderBytecode);

    if (!Check(
        shaderAfterRestart.Succeeded() &&
        shaderAfterRestart.handle != reusedShader.handle,
        "New device session should generate fresh shader handles."
    ))
        return EXIT_FAILURE;

    ShaderDesc fragmentAfterRestartDesc;
    fragmentAfterRestartDesc.stage = ShaderStage::Fragment;
    fragmentAfterRestartDesc.binaryFormat = ShaderBinaryFormat::DXIL;
    fragmentAfterRestartDesc.entryPoint = "PSMain";

    const auto fragmentAfterRestart =
        device.CreateShader(
            fragmentAfterRestartDesc,
            shaderBytecode
        );

    if (!Check(
        shaderAfterRestart.Succeeded() &&
        fragmentAfterRestart.Succeeded(),
        "Fresh pipeline shaders should be created after restart."
    ))
        return EXIT_FAILURE;

    GraphicsPipelineDesc pipelineAfterRestartDesc;
    pipelineAfterRestartDesc.vertexShader = shaderAfterRestart.handle;
    pipelineAfterRestartDesc.fragmentShader =
        fragmentAfterRestart.handle;
    pipelineAfterRestartDesc.topology = PrimitiveTopology::TriangleList;

    const auto pipelineAfterRestart =
        device.CreateGraphicsPipeline(pipelineAfterRestartDesc);

    if (!Check(
        pipelineAfterRestart.Succeeded() &&
        pipelineAfterRestart.handle != reusedPipeline.handle &&
        pipelineAfterRestart.handle != secondPipeline.handle,
        "New device session should generate fresh pipeline handles."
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
