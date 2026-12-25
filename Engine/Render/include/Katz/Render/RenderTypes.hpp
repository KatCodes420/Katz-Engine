#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>

namespace Katz::Render
{
    enum class RenderBackend : std::uint8_t
    {
        Null
    };

    enum class BufferUsage : std::uint8_t
    {
        Vertex,
        Index,
        Uniform,
        Storage,
        Staging
    };

    enum class TextureFormat : std::uint8_t
    {
        R8_UNorm,
        RG8_UNorm,
        RGBA8_UNorm,
        BGRA8_UNorm
    };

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

}
