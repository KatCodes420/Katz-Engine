#include <Katz/Platform/SystemInfo.hpp>

#include <bit>
#include <thread>

namespace Katz::Platform
{
    SystemInfo GetSystemInfo() noexcept
    {
        SystemInfo info;

#if defined(_WIN32)
        info.operatingSystem = OperatingSystem::Windows;
#elif defined(__APPLE__)
        info.operatingSystem = OperatingSystem::MacOS;
#elif defined(__linux__)
        info.operatingSystem = OperatingSystem::Linux;
#else
        info.operatingSystem = OperatingSystem::Unknown;
#endif

#if defined(_M_X64) || defined(__x86_64__)
        info.architecture = Architecture::X86_64;
#elif defined(_M_IX86) || defined(__i386__)
        info.architecture = Architecture::X86;
#elif defined(_M_ARM64) || defined(__aarch64__)
        info.architecture = Architecture::ARM64;
#elif defined(_M_ARM) || defined(__arm__)
        info.architecture = Architecture::ARM32;
#else
        info.architecture = Architecture::Unknown;
#endif

        const unsigned int detectedCpuCount =
            std::thread::hardware_concurrency();

        info.logicalCpuCount =
            detectedCpuCount > 0U ? detectedCpuCount : 1U;

        info.pointerSizeBytes = sizeof(void*);

        if constexpr (std::endian::native == std::endian::little)
        {
            info.endianness = Endianness::Little;
        }
        else if constexpr (std::endian::native == std::endian::big)
        {
            info.endianness = Endianness::Big;
        }
        else
        {
            info.endianness = Endianness::Mixed;
        }

        return info;
    }

    const char* GetOperatingSystemName(OperatingSystem os) noexcept
    {
        switch (os)
        {
        case OperatingSystem::Windows: return "Windows";
        case OperatingSystem::Linux:   return "Linux";
        case OperatingSystem::MacOS:   return "macOS";
        case OperatingSystem::Unknown: return "Unknown";
        }

        return "Unknown";
    }

    const char* GetArchitectureName(Architecture architecture) noexcept
    {
        switch (architecture)
        {
        case Architecture::X86:     return "x86";
        case Architecture::X86_64:  return "x86_64";
        case Architecture::ARM32:   return "ARM32";
        case Architecture::ARM64:   return "ARM64";
        case Architecture::Unknown: return "Unknown";
        }

        return "Unknown";
    }

    const char* GetEndiannessName(Endianness endianness) noexcept
    {
        switch (endianness)
        {
        case Endianness::Little:  return "Little";
        case Endianness::Big:     return "Big";
        case Endianness::Mixed:   return "Mixed";
        case Endianness::Unknown: return "Unknown";
        }

        return "Unknown";
    }
}
