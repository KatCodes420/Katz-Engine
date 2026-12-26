#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace Katz::Render
{
    inline constexpr std::size_t ShadowQualityPointLightCount = 4U;
    inline constexpr std::size_t ShadowQualitySpotLightCount = 4U;
    inline constexpr std::uint32_t MinimumShadowMapResolution = 64U;

    enum class ShadowQualityPreset : std::uint8_t
    {
        Low,
        Medium,
        High,
        Ultra
    };

    struct ShadowQualityOptions final
    {
        ShadowQualityPreset preset{ShadowQualityPreset::Medium};
        std::uint32_t directionalResolutionOverride{0U};
        std::array<std::uint32_t, ShadowQualityPointLightCount>
            pointLightResolutionOverrides{};
        std::array<std::uint32_t, ShadowQualitySpotLightCount>
            spotLightResolutionOverrides{};
    };

    struct ResolvedShadowQuality final
    {
        std::uint32_t directionalCascadeResolution{0U};
        std::array<std::uint32_t, ShadowQualityPointLightCount>
            pointLightResolutions{};
        std::array<std::uint32_t, ShadowQualitySpotLightCount>
            spotLightResolutions{};
    };

    // Parses the shadow-related command-line options. Other application
    // arguments are ignored so that future runtime options remain possible.
    [[nodiscard]] bool ParseShadowQualityArguments(
        int argc,
        char* const argv[],
        ShadowQualityOptions& output,
        std::string& error
    );

    // A zero per-light override inherits the selected preset.
    // maxSupportedResolution should account for both image and framebuffer
    // limits reported by the active graphics device.
    [[nodiscard]] bool ResolveShadowQuality(
        const ShadowQualityOptions& options,
        std::uint32_t maxSupportedResolution,
        ResolvedShadowQuality& output,
        std::string& error
    );
}
