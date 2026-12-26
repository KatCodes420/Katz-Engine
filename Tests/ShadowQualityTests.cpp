#include <Katz/Render/ShadowQuality.hpp>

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

    bool Parse(
        int argc,
        char* argv[],
        Katz::Render::ShadowQualityOptions& options,
        std::string& error
    )
    {
        return Katz::Render::ParseShadowQualityArguments(
            argc,
            argv,
            options,
            error
        );
    }
}

int main()
{
    using namespace Katz::Render;

    std::string error;
    ShadowQualityOptions options{};

    char appName[] = "katz_engine";
    char* defaultArgs[]{appName};

    if (!Check(
        Parse(1, defaultArgs, options, error),
        "Default shadow quality arguments should parse."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    ResolvedShadowQuality resolved{};

    if (!Check(
        ResolveShadowQuality(options, 4096U, resolved, error),
        "The default Medium profile should resolve on a 4096-capable device."
    ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        resolved.directionalCascadeResolution == 1024U &&
        resolved.pointLightResolutions[0] == 512U &&
        resolved.spotLightResolutions[0] == 1024U,
        "Medium quality should preserve the original runtime resolutions."
    ))
    {
        return EXIT_FAILURE;
    }

    // Exercise every preset.
    struct PresetCase final
    {
        const char* name;
        ShadowQualityPreset preset;
        std::uint32_t directional;
        std::uint32_t point;
        std::uint32_t spot;
    };

    const PresetCase presets[]{
        {"low", ShadowQualityPreset::Low, 512U, 256U, 512U},
        {"medium", ShadowQualityPreset::Medium, 1024U, 512U, 1024U},
        {"high", ShadowQualityPreset::High, 2048U, 1024U, 2048U},
        {"ultra", ShadowQualityPreset::Ultra, 4096U, 2048U, 2048U}
    };

    for (const PresetCase& preset : presets)
    {
        char qualityOption[] = "--shadow-quality";
        char qualityName[16]{};

        std::size_t index = 0U;
        while (preset.name[index] != '\0' &&
               index + 1U < sizeof(qualityName))
        {
            qualityName[index] = preset.name[index];
            ++index;
        }

        char* args[]{appName, qualityOption, qualityName};

        if (!Check(
            Parse(3, args, options, error),
            "A supported quality preset should parse."
        ) ||
            !Check(
                ResolveShadowQuality(options, 4096U, resolved, error),
                "A supported quality preset should resolve."
            ))
        {
            std::cerr << error << '\n';
            return EXIT_FAILURE;
        }

        if (!Check(
            resolved.directionalCascadeResolution == preset.directional &&
            resolved.pointLightResolutions[0] == preset.point &&
            resolved.spotLightResolutions[0] == preset.spot,
            "Preset resolutions should match the quality profile."
        ))
        {
            return EXIT_FAILURE;
        }
    }

    // Directional and per-light overrides.
    char highOption[] = "--shadow-quality";
    char highValue[] = "high";
    char directionalOption[] = "--shadow-directional";
    char directionalValue[] = "3072";
    char pointOption[] = "--shadow-point-light";
    char pointValue[] = "0=1536";
    char spotOption[] = "--shadow-spot-light";
    char spotValue[] = "2=512";
    char* overrideArgs[]{
        appName,
        highOption, highValue,
        directionalOption, directionalValue,
        pointOption, pointValue,
        spotOption, spotValue
    };

    if (!Check(
        Parse(9, overrideArgs, options, error),
        "Per-light and directional resolution overrides should parse."
    ) ||
        !Check(
            ResolveShadowQuality(options, 4096U, resolved, error),
            "Valid resolution overrides should resolve."
        ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    if (!Check(
        resolved.directionalCascadeResolution == 3072U &&
        resolved.pointLightResolutions[0] == 1536U &&
        resolved.pointLightResolutions[1] == 1024U &&
        resolved.spotLightResolutions[2] == 512U &&
        resolved.spotLightResolutions[0] == 2048U,
        "Overrides should affect only the selected light or shadow type."
    ))
    {
        return EXIT_FAILURE;
    }

    // GPU image/framebuffer limit validation.
    if (!Check(
        !ResolveShadowQuality(options, 2048U, resolved, error),
        "A resolution above the GPU limit should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    // Invalid settings and command-line input.
    char badQualityOption[] = "--shadow-quality";
    char badQualityValue[] = "cinematic";
    char* badQualityArgs[]{appName, badQualityOption, badQualityValue};

    if (!Check(
        !Parse(3, badQualityArgs, options, error),
        "Unknown quality presets should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    char badPointOption[] = "--shadow-point-light";
    char badPointValue[] = "4=1024";
    char* badPointArgs[]{appName, badPointOption, badPointValue};

    if (!Check(
        !Parse(3, badPointArgs, options, error),
        "Out-of-range point-light indices should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    char missingOption[] = "--shadow-quality";
    char* missingValueArgs[]{appName, missingOption};

    if (!Check(
        !Parse(2, missingValueArgs, options, error),
        "Missing option values should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    char badResolutionOption[] = "--shadow-directional";
    char badResolutionValue[] = "not-a-number";
    char* badResolutionArgs[]{
        appName,
        badResolutionOption,
        badResolutionValue
    };

    if (!Check(
        !Parse(3, badResolutionArgs, options, error),
        "Non-numeric resolution overrides should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    char zeroResolutionOption[] = "--shadow-directional";
    char zeroResolutionValue[] = "0";
    char* zeroResolutionArgs[]{
        appName,
        zeroResolutionOption,
        zeroResolutionValue
    };

    if (!Check(
        Parse(3, zeroResolutionArgs, options, error),
        "Zero override should parse as inherit-preset."
    ) ||
        !Check(
            ResolveShadowQuality(options, 4096U, resolved, error),
            "Zero override should resolve using the preset."
        ) ||
        !Check(
            resolved.directionalCascadeResolution == 1024U,
            "Zero directional override should inherit Medium quality."
        ))
    {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Shadow quality configuration regression tests.\n";
    return EXIT_SUCCESS;
}
