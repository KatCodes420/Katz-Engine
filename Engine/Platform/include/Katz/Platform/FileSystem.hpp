#pragma once

#include <filesystem>
#include <cstdint>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <cstddef>

namespace Katz::Platform
{
    struct FileOperationResult final
    {
        bool success{false};
        std::string error;
    };

    struct TextFileResult final
    {
        bool success{false};
        std::string content;
        std::string error;
    };

    struct BinaryFileResult final
    {
        bool success{false};
        std::vector<std::byte> data;
        std::string error;
    };

    struct FileMetadata final
    {
        std::uint64_t sizeBytes{0};
        std::filesystem::file_time_type lastWriteTime{};
    };

    struct ResolvedVirtualPath final
    {
        std::filesystem::path physicalPath;
        std::string virtualPath;
    };

    class FileSystem final
    {
    public:
        [[nodiscard]] bool Mount(
            std::string_view mountName,
            const std::filesystem::path& root,
            std::string& error
        );

        [[nodiscard]] bool Unmount(std::string_view mountName);

        [[nodiscard]] std::optional<ResolvedVirtualPath> Resolve(
            std::string_view virtualPath,
            std::string& error
        ) const;

        [[nodiscard]] FileOperationResult CreateDirectories(
            std::string_view virtualPath
        ) const;

        [[nodiscard]] FileOperationResult WriteTextFile(
            std::string_view virtualPath,
            std::string_view content
        ) const;

        [[nodiscard]] TextFileResult ReadTextFile(
            std::string_view virtualPath
        ) const;

        [[nodiscard]] BinaryFileResult ReadBinaryFile(
            std::string_view virtualPath
        ) const;

        [[nodiscard]] std::optional<FileMetadata> GetMetadata(
            std::string_view virtualPath,
            std::string& error
        ) const;

        [[nodiscard]] bool Exists(
            std::string_view virtualPath,
            std::string& error
        ) const;

    private:
        mutable std::shared_mutex m_mountMutex;

        std::unordered_map<
            std::string,
            std::filesystem::path
        > m_mounts;
    };
}
