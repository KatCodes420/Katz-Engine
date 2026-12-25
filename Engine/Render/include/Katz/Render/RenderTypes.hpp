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

    struct BufferDesc final
    {
        std::uint64_t sizeBytes{0};
        BufferUsage usage{BufferUsage::Vertex};
        bool dynamic{false};
    };

    struct RenderDeviceDesc final
    {
        std::string applicationName{"Katz Engine"};

        // Zero means no additional device-level buffer limit.
        std::uint64_t maximumBufferBytes{
            256ULL * 1024ULL * 1024ULL
        };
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
}
