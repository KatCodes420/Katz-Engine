#pragma once

#include <filesystem>
#include <string_view>

namespace Katz::Platform
{
    struct PlatformDirectories final
    {
        std::filesystem::path home;
        std::filesystem::path config;
        std::filesystem::path data;
        std::filesystem::path cache;
    };

    [[nodiscard]] PlatformDirectories GetPlatformDirectories(
        std::string_view applicationName
    );
}
