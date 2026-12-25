#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace Katz::Render
{
    enum class RenderBackend : std::uint8_t
    {
        Null,
        Vulkan
    };

    enum class BufferUsage : std::uint8_t
    {
        Vertex,
        Index,
        Uniform,
        Storage,
        Staging
    };

    enum class IndexType : std::uint8_t
    {
        UInt16,
        UInt32
    };

    enum class TextureFormat : std::uint8_t
    {
        R8_UNorm,
        RG8_UNorm,
        RGBA8_UNorm,
        BGRA8_UNorm,
        Depth32_Float,
        RGBA8_SRGB,
        BGRA8_SRGB
    };

    enum class SamplerFilter : std::uint8_t
    {
        Nearest,
        Linear
    };

    enum class SamplerAddressMode : std::uint8_t
    {
        Repeat,
        MirroredRepeat,
        ClampToEdge,
        ClampToBorder
    };

    enum class PrimitiveTopology : std::uint8_t
    {
        PointList,
        LineList,
        LineStrip,
        TriangleList,
        TriangleStrip
    };


    enum class PolygonMode : std::uint8_t
    {
        Fill,
        Line,
        Point
    };

    enum class CullMode : std::uint8_t
    {
        None,
        Front,
        Back,
        FrontAndBack
    };

    enum class FrontFace : std::uint8_t
    {
        CounterClockwise,
        Clockwise
    };

    enum class CompareOperation : std::uint8_t
    {
        Never,
        Less,
        Equal,
        LessOrEqual,
        Greater,
        NotEqual,
        GreaterOrEqual,
        Always
    };

    struct RasterizationState final
    {
        PolygonMode polygonMode{PolygonMode::Fill};
        CullMode cullMode{CullMode::None};
        FrontFace frontFace{FrontFace::CounterClockwise};
    };

    struct DepthState final
    {
        bool testEnable{false};
        bool writeEnable{false};
        CompareOperation compareOperation{CompareOperation::Less};
    };


    enum class BlendFactor : std::uint8_t
    {
        Zero,
        One,
        SourceColor,
        OneMinusSourceColor,
        DestinationColor,
        OneMinusDestinationColor,
        SourceAlpha,
        OneMinusSourceAlpha,
        DestinationAlpha,
        OneMinusDestinationAlpha,
        SourceAlphaSaturate
    };

    enum class BlendOperation : std::uint8_t
    {
        Add,
        Subtract,
        ReverseSubtract,
        Min,
        Max
    };

    enum class ColorWriteMask : std::uint8_t
    {
        None  = 0U,
        Red   = 1U << 0U,
        Green = 1U << 1U,
        Blue  = 1U << 2U,
        Alpha = 1U << 3U,
        All   = 0x0FU
    };

    [[nodiscard]] inline constexpr ColorWriteMask operator|(
        ColorWriteMask lhs,
        ColorWriteMask rhs
    ) noexcept
    {
        return static_cast<ColorWriteMask>(
            static_cast<std::uint8_t>(lhs) |
            static_cast<std::uint8_t>(rhs)
        );
    }

    struct ColorBlendState final
    {
        bool enabled{false};

        BlendFactor sourceColorFactor{BlendFactor::One};
        BlendFactor destinationColorFactor{BlendFactor::Zero};
        BlendOperation colorOperation{BlendOperation::Add};

        BlendFactor sourceAlphaFactor{BlendFactor::One};
        BlendFactor destinationAlphaFactor{BlendFactor::Zero};
        BlendOperation alphaOperation{BlendOperation::Add};

        ColorWriteMask writeMask{ColorWriteMask::All};
    };

    enum class ShaderStage : std::uint8_t
    {
        Vertex,
        Fragment,
        Compute
    };

    enum class ShaderBinaryFormat : std::uint8_t
    {
        SPIRV,
        DXIL
    };


    enum class DescriptorResourceType : std::uint8_t
    {
        UniformBuffer,
        SampledTexture,
        Sampler
    };

    enum class ShaderStageFlags : std::uint8_t
    {
        None = 0U,
        Vertex = 1U << 0U,
        Fragment = 1U << 1U,
        Compute = 1U << 2U,
        All = 0x07U
    };

    [[nodiscard]] inline constexpr ShaderStageFlags operator|(
        ShaderStageFlags lhs,
        ShaderStageFlags rhs
    ) noexcept
    {
        return static_cast<ShaderStageFlags>(
            static_cast<std::uint8_t>(lhs) |
            static_cast<std::uint8_t>(rhs)
        );
    }

    struct BufferHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const BufferHandle&,
            const BufferHandle&
        ) = default;
    };

    struct TextureHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const TextureHandle&,
            const TextureHandle&
        ) = default;
    };

    struct SamplerHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const SamplerHandle&,
            const SamplerHandle&
        ) = default;
    };

    struct ShaderHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const ShaderHandle&,
            const ShaderHandle&
        ) = default;
    };

    struct GraphicsPipelineHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const GraphicsPipelineHandle&,
            const GraphicsPipelineHandle&
        ) = default;
    };

    struct RenderTargetHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const RenderTargetHandle&,
            const RenderTargetHandle&
        ) = default;
    };


    struct DescriptorSetLayoutHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const DescriptorSetLayoutHandle&,
            const DescriptorSetLayoutHandle&
        ) = default;
    };

    struct DescriptorSetHandle final
    {
        static constexpr std::uint32_t InvalidIndex =
            std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index{InvalidIndex};
        std::uint32_t generation{0};

        [[nodiscard]] bool IsValid() const noexcept
        {
            return index != InvalidIndex && generation != 0U;
        }

        friend bool operator==(
            const DescriptorSetHandle&,
            const DescriptorSetHandle&
        ) = default;
    };

    struct BufferDesc final
    {
        std::uint64_t sizeBytes{0};
        BufferUsage usage{BufferUsage::Vertex};
        bool dynamic{false};
    };

    struct TextureDesc final
    {
        std::uint32_t width{0};
        std::uint32_t height{0};
        TextureFormat format{TextureFormat::RGBA8_UNorm};
    };


    enum class VertexAttributeFormat : std::uint8_t
    {
        Float32,
        Float32x2,
        Float32x3,
        Float32x4,
        UNorm8x4
    };

    struct VertexAttributeDesc final
    {
        std::uint32_t location{0};
        VertexAttributeFormat format{VertexAttributeFormat::Float32x3};
        std::uint32_t offsetBytes{0};
    };

    struct VertexInputLayout final
    {
        // Zero stride and no attributes represents an empty vertex layout.
        std::uint32_t strideBytes{0};
        std::vector<VertexAttributeDesc> attributes;
    };

    struct SamplerDesc final
    {
        SamplerFilter minFilter{SamplerFilter::Linear};
        SamplerFilter magFilter{SamplerFilter::Linear};
        SamplerAddressMode addressU{SamplerAddressMode::Repeat};
        SamplerAddressMode addressV{SamplerAddressMode::Repeat};
    };

    struct ShaderDesc final
    {
        ShaderStage stage{ShaderStage::Vertex};
        ShaderBinaryFormat binaryFormat{ShaderBinaryFormat::SPIRV};
        std::string entryPoint{"main"};
    };


    struct DescriptorBindingDesc final
    {
        std::uint32_t binding{0U};
        DescriptorResourceType resourceType{
            DescriptorResourceType::UniformBuffer
        };
        ShaderStageFlags shaderStages{
            ShaderStageFlags::Vertex | ShaderStageFlags::Fragment
        };
        std::uint32_t descriptorCount{1U};
    };

    struct DescriptorSetLayoutDesc final
    {
        std::vector<DescriptorBindingDesc> bindings;
    };

    struct GraphicsPipelineDesc final
    {
        ShaderHandle vertexShader{};
        ShaderHandle fragmentShader{};
        PrimitiveTopology topology{PrimitiveTopology::TriangleList};
        VertexInputLayout vertexInput{};
        RasterizationState rasterization{};
        DepthState depthState{};
        ColorBlendState colorBlend{};
        std::vector<DescriptorSetLayoutHandle> descriptorSetLayouts;
    };

    struct RenderTargetDesc final
    {
        TextureHandle colorAttachment{};
        TextureHandle depthAttachment{};
        bool sampledDepthAttachment{false};
    };

    struct RenderViewport final
    {
        float x{0.0F};
        float y{0.0F};
        float width{1.0F};
        float height{1.0F};
        float minDepth{0.0F};
        float maxDepth{1.0F};
    };

    struct ScissorRect final
    {
        std::int32_t x{0};
        std::int32_t y{0};
        std::uint32_t width{1U};
        std::uint32_t height{1U};
    };

    struct ClearColorValue final
    {
        float r{0.0F};
        float g{0.0F};
        float b{0.0F};
        float a{1.0F};
    };

    struct RenderFrameStats final
    {
        std::uint64_t commandCount{0};
        std::uint64_t drawCallCount{0};
        std::uint64_t indexedDrawCallCount{0};
        std::uint64_t clearCallCount{0};
    };

    struct RenderDeviceDesc final
    {
        std::string applicationName{"Katz Engine"};

        // Zero means no additional device-level buffer limit.
        std::uint64_t maximumBufferBytes{
            256ULL * 1024ULL * 1024ULL
        };

        // Zero means no additional device-level texture byte limit.
        std::uint64_t maximumTextureBytes{
            256ULL * 1024ULL * 1024ULL
        };

        // Zero means no additional 2D texture dimension limit.
        std::uint32_t maximumTextureDimension2D{16384U};

        // Zero means no additional device-level sampler limit.
        std::uint32_t maximumSamplerCount{4096U};

        // Zero means no additional per-shader binary size limit.
        std::uint64_t maximumShaderBytes{
            64ULL * 1024ULL * 1024ULL
        };

        // Zero means no additional device-level shader count limit.
        std::uint32_t maximumShaderCount{1024U};

        // Zero means no additional device-level graphics pipeline limit.
        std::uint32_t maximumGraphicsPipelineCount{1024U};

        // Zero means no additional device-level render target limit.
        std::uint32_t maximumRenderTargetCount{1024U};

        // Zero means no additional descriptor set layout limit.
        std::uint32_t maximumDescriptorSetLayoutCount{256U};

        // Zero means no additional descriptor set limit.
        std::uint32_t maximumDescriptorSetCount{1024U};

        // Zero means no additional bindings-per-layout limit.
        std::uint32_t maximumDescriptorBindingsPerSet{32U};

        // Zero means no additional descriptor elements-per-set limit.
        std::uint32_t maximumDescriptorElementsPerSet{1024U};
    };

    struct BufferCreateResult final
    {
        BufferHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };

    struct TextureCreateResult final
    {
        TextureHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };

    struct SamplerCreateResult final
    {
        SamplerHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };


    struct ShaderCreateResult final
    {
        ShaderHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };


    struct GraphicsPipelineCreateResult final
    {
        GraphicsPipelineHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };


    struct RenderTargetCreateResult final
    {
        RenderTargetHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };


    struct DescriptorSetLayoutCreateResult final
    {
        DescriptorSetLayoutHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };

    struct DescriptorSetCreateResult final
    {
        DescriptorSetHandle handle{};
        std::string error;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return handle.IsValid();
        }
    };

}
