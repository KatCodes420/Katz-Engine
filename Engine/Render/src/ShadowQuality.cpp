#include <Katz/Render/ShadowQuality.hpp>

#include <array>
#include <charconv>
#include <string_view>
#include <system_error>

namespace Katz::Render
{
    namespace
    {
        struct PresetValues final
        {
            std::uint32_t directional{0U};
            std::uint32_t point{0U};
            std::uint32_t spot{0U};
        };

        bool ParseUnsigned(
            std::string_view value,
            std::uint32_t& output
        )
        {
            if (value.empty())
            {
                return false;
            }

            std::uint32_t candidate = 0U;
            const auto result = std::from_chars(
                value.data(),
                value.data() + value.size(),
                candidate
            );

            if (result.ec != std::errc{} ||
                result.ptr != value.data() + value.size())
            {
                return false;
            }

            output = candidate;
            return true;
        }

        bool ParsePreset(
            std::string_view value,
            ShadowQualityPreset& output
        )
        {
            if (value == "low")
            {
                output = ShadowQualityPreset::Low;
                return true;
            }

            if (value == "medium")
            {
                output = ShadowQualityPreset::Medium;
                return true;
            }

            if (value == "high")
            {
                output = ShadowQualityPreset::High;
                return true;
            }

            if (value == "ultra")
            {
                output = ShadowQualityPreset::Ultra;
                return true;
            }

            return false;
        }

        bool ParseLightOverride(
            std::string_view value,
            std::size_t lightCount,
            std::size_t& lightIndex,
            std::uint32_t& resolution
        )
        {
            const std::size_t separator = value.find('=');

            if (separator == std::string_view::npos)
            {
                return false;
            }

            std::uint32_t parsedIndex = 0U;
            std::uint32_t parsedResolution = 0U;

            if (!ParseUnsigned(value.substr(0U, separator), parsedIndex) ||
                !ParseUnsigned(value.substr(separator + 1U), parsedResolution) ||
                parsedIndex >= lightCount)
            {
                return false;
            }

            lightIndex = static_cast<std::size_t>(parsedIndex);
            resolution = parsedResolution;
            return true;
        }

        bool IsResolutionSupported(
            std::uint32_t resolution,
            std::uint32_t maximum
        )
        {
            return
                resolution >= MinimumShadowMapResolution &&
                resolution <= maximum;
        }

        bool GetPresetValues(
            ShadowQualityPreset preset,
            PresetValues& output
        )
        {
            switch (preset)
            {
            case ShadowQualityPreset::Low:
                output = {512U, 256U, 512U};
                return true;

            case ShadowQualityPreset::Medium:
                // Matches the original runtime allocations.
                output = {1024U, 512U, 1024U};
                return true;

            case ShadowQualityPreset::High:
                output = {2048U, 1024U, 2048U};
                return true;

            case ShadowQualityPreset::Ultra:
                output = {4096U, 2048U, 2048U};
                return true;
            }

            return false;
        }
    }

    bool ParseShadowQualityArguments(
        int argc,
        char* const argv[],
        ShadowQualityOptions& output,
        std::string& error
    )
    {
        error.clear();
        output = {};

        if (argc < 0 || (argc > 0 && argv == nullptr))
        {
            error = "Invalid command-line argument array.";
            return false;
        }

        for (int argument = 1; argument < argc; ++argument)
        {
            if (argv[argument] == nullptr)
            {
                error = "A command-line argument is null.";
                return false;
            }

            const std::string_view option{argv[argument]};

            const auto readNextValue = [&](
                std::string_view optionName,
                std::string_view& value
            ) -> bool
            {
                if (argument + 1 >= argc || argv[argument + 1] == nullptr)
                {
                    error = "Missing value after " + std::string(optionName) + ".";
                    return false;
                }

                ++argument;
                value = argv[argument];
                return true;
            };

            if (option == "--shadow-quality")
            {
                std::string_view value;

                if (!readNextValue(option, value))
                {
                    return false;
                }

                if (!ParsePreset(value, output.preset))
                {
                    error = "Shadow quality must be low, medium, high, or ultra.";
                    return false;
                }
            }
            else if (option == "--shadow-directional")
            {
                std::string_view value;

                if (!readNextValue(option, value))
                {
                    return false;
                }

                if (!ParseUnsigned(value, output.directionalResolutionOverride))
                {
                    error = "Directional shadow resolution must be an unsigned integer.";
                    return false;
                }
            }
            else if (option == "--shadow-point-light" ||
                     option == "--shadow-spot-light")
            {
                std::string_view value;

                if (!readNextValue(option, value))
                {
                    return false;
                }

                std::size_t lightIndex = 0U;
                std::uint32_t resolution = 0U;

                if (option == "--shadow-point-light")
                {
                    if (!ParseLightOverride(
                        value,
                        ShadowQualityPointLightCount,
                        lightIndex,
                        resolution
                    ))
                    {
                        error = "Point-light override must use INDEX=RESOLUTION, "
                                "with an index from 0 to 3.";
                        return false;
                    }

                    output.pointLightResolutionOverrides[lightIndex] = resolution;
                }
                else
                {
                    if (!ParseLightOverride(
                        value,
                        ShadowQualitySpotLightCount,
                        lightIndex,
                        resolution
                    ))
                    {
                        error = "Spotlight override must use INDEX=RESOLUTION, "
                                "with an index from 0 to 3.";
                        return false;
                    }

                    output.spotLightResolutionOverrides[lightIndex] = resolution;
                }
            }
            else if (option.starts_with("--shadow-"))
            {
                error = "Unknown shadow option: " + std::string(option);
                return false;
            }
        }

        return true;
    }

    bool ResolveShadowQuality(
        const ShadowQualityOptions& options,
        std::uint32_t maxSupportedResolution,
        ResolvedShadowQuality& output,
        std::string& error
    )
    {
        output = {};
        error.clear();

        if (maxSupportedResolution < MinimumShadowMapResolution)
        {
            error = "Graphics device shadow-map limit is below the minimum supported resolution.";
            return false;
        }

        PresetValues preset{};

        if (!GetPresetValues(options.preset, preset))
        {
            error = "Invalid shadow quality preset.";
            return false;
        }

        const std::uint32_t directional =
            options.directionalResolutionOverride == 0U
                ? preset.directional
                : options.directionalResolutionOverride;

        if (!IsResolutionSupported(directional, maxSupportedResolution))
        {
            error = "Directional shadow resolution must be at least " +
                std::to_string(MinimumShadowMapResolution) +
                " and no greater than the device limit of " +
                std::to_string(maxSupportedResolution) + ".";
            return false;
        }

        ResolvedShadowQuality candidate{};
        candidate.directionalCascadeResolution = directional;

        for (std::size_t index = 0U;
             index < candidate.pointLightResolutions.size();
             ++index)
        {
            const std::uint32_t resolution =
                options.pointLightResolutionOverrides[index] == 0U
                    ? preset.point
                    : options.pointLightResolutionOverrides[index];

            if (!IsResolutionSupported(resolution, maxSupportedResolution))
            {
                error = "Point-light shadow resolution for light " +
                    std::to_string(index) +
                    " is outside the supported device range.";
                return false;
            }

            candidate.pointLightResolutions[index] = resolution;
        }

        for (std::size_t index = 0U;
             index < candidate.spotLightResolutions.size();
             ++index)
        {
            const std::uint32_t resolution =
                options.spotLightResolutionOverrides[index] == 0U
                    ? preset.spot
                    : options.spotLightResolutionOverrides[index];

            if (!IsResolutionSupported(resolution, maxSupportedResolution))
            {
                error = "Spotlight shadow resolution for light " +
                    std::to_string(index) +
                    " is outside the supported device range.";
                return false;
            }

            candidate.spotLightResolutions[index] = resolution;
        }

        output = candidate;
        return true;
    }
}
