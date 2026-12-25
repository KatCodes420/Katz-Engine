#include <Katz/Platform/FileSystem.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <mutex>
#include <system_error>

namespace Katz::Platform
{
    namespace
    {
        struct ParsedVirtualPath final
        {
            std::string mountName;
            std::string normalizedVirtualPath;
            std::filesystem::path relativePath;
        };

        bool NormalizeMountName(
            std::string_view input,
            std::string& output,
            std::string& error
        )
        {
            if (input.empty())
            {
                error = "Mount name cannot be empty.";
                return false;
            }

            output.clear();
            output.reserve(input.size());

            for (const char character : input)
            {
                const auto value =
                    static_cast<unsigned char>(character);

                if (std::isalnum(value) == 0 &&
                    character != '_' &&
                    character != '-')
                {
                    error = "Mount name contains an invalid character.";
                    return false;
                }

                output.push_back(
                    static_cast<char>(std::tolower(value))
                );
            }

            return true;
        }

        bool ParseVirtualPath(
            std::string_view input,
            ParsedVirtualPath& output,
            std::string& error
        )
        {
            if (input.find('\0') != std::string_view::npos)
            {
                error = "Virtual path contains a null character.";
                return false;
            }

            const auto delimiter = input.find("://");

            if (delimiter == std::string_view::npos)
            {
                error = "Virtual path must use mount://path syntax.";
                return false;
            }

            if (!NormalizeMountName(
                input.substr(0, delimiter),
                output.mountName,
                error
            ))
            {
                return false;
            }

            const std::string_view relative =
                input.substr(delimiter + 3U);

            if (!relative.empty() &&
                (relative.front() == '/' ||
                 relative.front() == '\\'))
            {
                error = "Virtual paths must be relative to their mount.";
                return false;
            }

            output.relativePath.clear();
            std::string normalizedRelative;

            std::size_t start = 0;

            while (start < relative.size())
            {
                const std::size_t end = relative.find_first_of(
                    "/\\",
                    start
                );

                const std::size_t length =
                    (end == std::string_view::npos)
                        ? relative.size() - start
                        : end - start;

                const std::string_view component =
                    relative.substr(start, length);

                if (!component.empty() && component != ".")
                {
                    if (component == "..")
                    {
                        error = "Parent-directory traversal is not allowed.";
                        return false;
                    }

                    if (component.find(':') != std::string_view::npos)
                    {
                        error = "Colon characters are not allowed in path components.";
                        return false;
                    }

                    const std::string part(component);

                    output.relativePath /= part;

                    if (!normalizedRelative.empty())
                    {
                        normalizedRelative += '/';
                    }

                    normalizedRelative += part;
                }

                if (end == std::string_view::npos)
                {
                    break;
                }

                start = end + 1U;
            }

            output.normalizedVirtualPath =
                output.mountName + "://" + normalizedRelative;

            return true;
        }

        bool IsWithinRoot(
            const std::filesystem::path& root,
            const std::filesystem::path& candidate
        )
        {
            auto rootIterator = root.begin();
            auto candidateIterator = candidate.begin();

            for (; rootIterator != root.end();
                 ++rootIterator, ++candidateIterator)
            {
                if (candidateIterator == candidate.end() ||
                    *rootIterator != *candidateIterator)
                {
                    return false;
                }
            }

            return true;
        }

        std::string ErrorMessage(
            std::string_view operation,
            const std::error_code& error
        )
        {
            return std::string(operation) + ": " + error.message();
        }
    }

    bool FileSystem::Mount(
        std::string_view mountName,
        const std::filesystem::path& root,
        std::string& error
    )
    {
        error.clear();

        std::string normalizedName;

        if (!NormalizeMountName(mountName, normalizedName, error))
        {
            return false;
        }

        if (root.empty())
        {
            error = "Mount root cannot be empty.";
            return false;
        }

        std::error_code ec;

        const auto absoluteRoot =
            std::filesystem::absolute(root, ec);

        if (ec)
        {
            error = ErrorMessage("Unable to resolve mount root", ec);
            return false;
        }

        const auto canonicalRoot =
            std::filesystem::weakly_canonical(absoluteRoot, ec);

        if (ec)
        {
            error = ErrorMessage("Unable to canonicalize mount root", ec);
            return false;
        }

        if (!std::filesystem::is_directory(canonicalRoot, ec) || ec)
        {
            error = ec
                ? ErrorMessage("Unable to inspect mount root", ec)
                : "Mount root must be an existing directory.";

            return false;
        }

        const std::unique_lock lock(m_mountMutex);

        if (m_mounts.contains(normalizedName))
        {
            error = "Mount name is already in use.";
            return false;
        }

        m_mounts.emplace(normalizedName, canonicalRoot);
        return true;
    }

    bool FileSystem::Unmount(std::string_view mountName)
    {
        std::string normalizedName;
        std::string error;

        if (!NormalizeMountName(mountName, normalizedName, error))
        {
            return false;
        }

        const std::unique_lock lock(m_mountMutex);
        return m_mounts.erase(normalizedName) > 0U;
    }

    std::optional<ResolvedVirtualPath> FileSystem::Resolve(
        std::string_view virtualPath,
        std::string& error
    ) const
    {
        error.clear();

        ParsedVirtualPath parsed;

        if (!ParseVirtualPath(virtualPath, parsed, error))
        {
            return std::nullopt;
        }

        std::filesystem::path root;

        {
            const std::shared_lock lock(m_mountMutex);

            const auto iterator = m_mounts.find(parsed.mountName);

            if (iterator == m_mounts.end())
            {
                error = "Virtual filesystem mount does not exist: "
                    + parsed.mountName;

                return std::nullopt;
            }

            root = iterator->second;
        }

        std::error_code ec;

        const auto candidate = std::filesystem::weakly_canonical(
            root / parsed.relativePath,
            ec
        );

        if (ec)
        {
            error = ErrorMessage("Unable to resolve virtual path", ec);
            return std::nullopt;
        }

        if (!IsWithinRoot(root, candidate))
        {
            error = "Resolved path escapes its mounted directory.";
            return std::nullopt;
        }

        return ResolvedVirtualPath{
            candidate,
            parsed.normalizedVirtualPath
        };
    }

    FileOperationResult FileSystem::CreateDirectories(
        std::string_view virtualPath
    ) const
    {
        std::string error;
        const auto resolved = Resolve(virtualPath, error);

        if (!resolved)
        {
            return {false, std::move(error)};
        }

        std::error_code ec;

        std::filesystem::create_directories(
            resolved->physicalPath,
            ec
        );

        if (ec)
        {
            return {
                false,
                ErrorMessage("Unable to create directories", ec)
            };
        }

        return {true, {}};
    }

    FileOperationResult FileSystem::WriteTextFile(
        std::string_view virtualPath,
        std::string_view content
    ) const
    {
        std::string error;
        const auto resolved = Resolve(virtualPath, error);

        if (!resolved)
        {
            return {false, std::move(error)};
        }

        if (content.size() >
            static_cast<std::size_t>(
                std::numeric_limits<std::streamsize>::max()
            ))
        {
            return {false, "Text file is too large to write."};
        }

        std::error_code ec;

        std::filesystem::create_directories(
            resolved->physicalPath.parent_path(),
            ec
        );

        if (ec)
        {
            return {
                false,
                ErrorMessage("Unable to create parent directory", ec)
            };
        }

        std::ofstream output(
            resolved->physicalPath,
            std::ios::binary | std::ios::trunc
        );

        if (!output)
        {
            return {false, "Unable to open file for writing."};
        }

        output.write(
            content.data(),
            static_cast<std::streamsize>(content.size())
        );

        output.flush();

        if (!output)
        {
            return {false, "Failed while writing file."};
        }

        return {true, {}};
    }

    TextFileResult FileSystem::ReadTextFile(
        std::string_view virtualPath
    ) const
    {
        std::string error;
        const auto resolved = Resolve(virtualPath, error);

        if (!resolved)
        {
            return {false, {}, std::move(error)};
        }

        std::ifstream input(
            resolved->physicalPath,
            std::ios::binary
        );

        if (!input)
        {
            return {false, {}, "Unable to open file for reading."};
        }

        std::string content;
        content.assign(
            std::istreambuf_iterator<char>(input),
            std::istreambuf_iterator<char>()
        );

        if (input.bad())
        {
            return {false, {}, "Failed while reading text file."};
        }

        return {true, std::move(content), {}};
    }

    BinaryFileResult FileSystem::ReadBinaryFile(
        std::string_view virtualPath
    ) const
    {
        std::string error;
        const auto resolved = Resolve(virtualPath, error);

        if (!resolved)
        {
            return {false, {}, std::move(error)};
        }

        std::ifstream input(
            resolved->physicalPath,
            std::ios::binary | std::ios::ate
        );

        if (!input)
        {
            return {false, {}, "Unable to open binary file for reading."};
        }

        const auto endPosition = input.tellg();

        if (endPosition < 0)
        {
            return {false, {}, "Unable to determine binary file size."};
        }

        const auto unsignedSize =
            static_cast<std::uintmax_t>(endPosition);

        const std::vector<std::byte> emptyVector;

        if (unsignedSize >
                static_cast<std::uintmax_t>(emptyVector.max_size()) ||
            unsignedSize >
                static_cast<std::uintmax_t>(
                    std::numeric_limits<std::streamsize>::max()
                ))
        {
            return {false, {}, "Binary file is too large to load."};
        }

        std::vector<std::byte> data(
            static_cast<std::size_t>(unsignedSize)
        );

        input.seekg(0, std::ios::beg);

        if (!data.empty())
        {
            input.read(
                reinterpret_cast<char*>(data.data()),
                static_cast<std::streamsize>(data.size())
            );

            if (input.gcount() !=
                static_cast<std::streamsize>(data.size()))
            {
                return {false, {}, "Incomplete binary file read."};
            }
        }

        if (input.bad())
        {
            return {false, {}, "Failed while reading binary file."};
        }

        return {true, std::move(data), {}};
    }

    std::optional<FileMetadata> FileSystem::GetMetadata(
        std::string_view virtualPath,
        std::string& error
    ) const
    {
        error.clear();

        const auto resolved = Resolve(virtualPath, error);

        if (!resolved)
        {
            return std::nullopt;
        }

        std::error_code ec;

        const bool regularFile = std::filesystem::is_regular_file(
            resolved->physicalPath,
            ec
        );

        if (ec)
        {
            error = ErrorMessage("Unable to inspect file", ec);
            return std::nullopt;
        }

        if (!regularFile)
        {
            error = "Path does not refer to a regular file.";
            return std::nullopt;
        }

        const auto fileSize = std::filesystem::file_size(
            resolved->physicalPath,
            ec
        );

        if (ec)
        {
            error = ErrorMessage("Unable to get file size", ec);
            return std::nullopt;
        }

        const auto modified = std::filesystem::last_write_time(
            resolved->physicalPath,
            ec
        );

        if (ec)
        {
            error = ErrorMessage("Unable to get file modification time", ec);
            return std::nullopt;
        }

        if (fileSize >
            static_cast<std::uintmax_t>(
                std::numeric_limits<std::uint64_t>::max()
            ))
        {
            error = "File size exceeds the supported metadata range.";
            return std::nullopt;
        }

        return FileMetadata{
            static_cast<std::uint64_t>(fileSize),
            modified
        };
    }

    bool FileSystem::Exists(
        std::string_view virtualPath,
        std::string& error
    ) const
    {
        error.clear();

        const auto resolved = Resolve(virtualPath, error);

        if (!resolved)
        {
            return false;
        }

        std::error_code ec;

        const bool exists = std::filesystem::exists(
            resolved->physicalPath,
            ec
        );

        if (ec)
        {
            error = ErrorMessage("Unable to check file existence", ec);
            return false;
        }

        return exists;
    }
}
