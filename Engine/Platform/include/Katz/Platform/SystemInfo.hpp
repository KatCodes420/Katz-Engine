#pragma once

#include <cstddef>

namespace Katz::Platform
{
    enum class OperatingSystem
    {
        Windows,
        Linux,
        MacOS,
        Unknown
    };

    enum class Architecture
    {
        X86,
        X86_64,
        ARM32,
        ARM64,
        Unknown
    };

    enum class Endianness
    {
        Little,
        Big,
        Mixed,
        Unknown
    };

    struct SystemInfo final
    {
        OperatingSystem operatingSystem{OperatingSystem::Unknown};
        Architecture architecture{Architecture::Unknown};
        Endianness endianness{Endianness::Unknown};

        unsigned int logicalCpuCount{1};
        std::size_t pointerSizeBytes{sizeof(void*)};
    };

    [[nodiscard]] SystemInfo GetSystemInfo() noexcept;

    [[nodiscard]] const char* GetOperatingSystemName(
        OperatingSystem os
    ) noexcept;

    [[nodiscard]] const char* GetArchitectureName(
        Architecture architecture
    ) noexcept;

    [[nodiscard]] const char* GetEndiannessName(
        Endianness endianness
    ) noexcept;
}
