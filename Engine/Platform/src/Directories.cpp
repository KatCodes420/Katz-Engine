#include <Katz/Platform/Directories.hpp>

#include <cctype>
#include <cstdlib>
#include <string>
#include <system_error>

namespace Katz::Platform
{
    namespace
    {
        std::filesystem::path GetEnvironmentPath(const char* name)
        {
            const char* value = std::getenv(name);

            if (value == nullptr || value[0] == '\0')
            {
                return {};
            }

            return std::filesystem::path(value);
        }

        std::filesystem::path GetAbsoluteEnvironmentPath(
            const char* name
        )
        {
            const auto candidate = GetEnvironmentPath(name);

            if (!candidate.empty() && candidate.is_absolute())
            {
                return candidate;
            }

            return {};
        }

        std::filesystem::path GetHomePath()
        {
#ifdef _WIN32
            auto home = GetEnvironmentPath("USERPROFILE");

            if (!home.empty())
            {
                return home;
            }

            const auto drive = GetEnvironmentPath("HOMEDRIVE");
            const auto homePath = GetEnvironmentPath("HOMEPATH");

            if (!drive.empty() && !homePath.empty())
            {
                return std::filesystem::path(
                    drive.string() + homePath.string()
                );
            }
#else
            auto home = GetEnvironmentPath("HOME");

            if (!home.empty())
            {
                return home;
            }
#endif

            std::error_code error;
            const auto current = std::filesystem::current_path(error);

            if (!error)
            {
                return current;
            }

            return {};
        }

        std::string MakeSafeDirectoryName(std::string_view name)
        {
            std::string result;
            result.reserve(name.size());

            for (const char character : name)
            {
                const auto value =
                    static_cast<unsigned char>(character);

                if (std::isalnum(value) != 0 ||
                    character == ' ' ||
                    character == '-' ||
                    character == '_')
                {
                    result.push_back(character);
                }
                else
                {
                    result.push_back('_');
                }
            }

            if (result.empty())
            {
                result = "KatzEngine";
            }

            return result;
        }
    }

    PlatformDirectories GetPlatformDirectories(
        std::string_view applicationName
    )
    {
        PlatformDirectories directories;

        directories.home = GetHomePath();

        const std::string safeName =
            MakeSafeDirectoryName(applicationName);

#ifdef _WIN32
        auto configRoot = GetAbsoluteEnvironmentPath("APPDATA");
        auto dataRoot = GetAbsoluteEnvironmentPath("LOCALAPPDATA");

        if (configRoot.empty())
        {
            configRoot = directories.home / "AppData" / "Roaming";
        }

        if (dataRoot.empty())
        {
            dataRoot = directories.home / "AppData" / "Local";
        }

        directories.config = configRoot / safeName;
        directories.data = dataRoot / safeName;
        directories.cache = dataRoot / safeName / "Cache";

#elif defined(__APPLE__)
        const auto supportRoot =
            directories.home / "Library" / "Application Support";

        directories.config = supportRoot / safeName;
        directories.data = supportRoot / safeName;
        directories.cache =
            directories.home / "Library" / "Caches" / safeName;

#else
        auto configRoot = GetAbsoluteEnvironmentPath("XDG_CONFIG_HOME");
        auto dataRoot = GetAbsoluteEnvironmentPath("XDG_DATA_HOME");
        auto cacheRoot = GetAbsoluteEnvironmentPath("XDG_CACHE_HOME");

        if (configRoot.empty())
        {
            configRoot = directories.home / ".config";
        }

        if (dataRoot.empty())
        {
            dataRoot = directories.home / ".local" / "share";
        }

        if (cacheRoot.empty())
        {
            cacheRoot = directories.home / ".cache";
        }

        directories.config = configRoot / safeName;
        directories.data = dataRoot / safeName;
        directories.cache = cacheRoot / safeName;
#endif

        return directories;
    }
}
