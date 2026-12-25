#include <Katz/Platform/FileSystem.hpp>
#include <Katz/Jobs/JobSystem.hpp>
#include <Katz/Resources/ResourceManager.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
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
}

int main()
{
    namespace fs = std::filesystem;

    using Katz::Platform::FileSystem;
    using Katz::Resources::ResourceManager;

    // Create an isolated temporary directory for the tests.
    const auto timestamp =
        std::chrono::steady_clock::now()
            .time_since_epoch()
            .count();

    const fs::path testRoot =
        fs::temp_directory_path() /
        ("katz-engine-tests-" + std::to_string(timestamp));

    std::error_code filesystemError;

    fs::remove_all(testRoot, filesystemError);
    filesystemError.clear();

    fs::create_directories(testRoot, filesystemError);

    if (!Check(
        !filesystemError,
        "Temporary test directory should be created."
    ))
        return EXIT_FAILURE;

    FileSystem fileSystem;
    std::string error;

    // Mount
    if (!Check(
        fileSystem.Mount("project", testRoot, error),
        "Project mount should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !fileSystem.Mount("PROJECT", testRoot, error),
        "Duplicate mount names should be rejected."
    ))
        return EXIT_FAILURE;

    // Create a virtual directory.
    const auto directoryResult =
        fileSystem.CreateDirectories("project://Assets");

    if (!Check(
        directoryResult.success,
        "Creating a virtual directory should succeed."
    ))
        return EXIT_FAILURE;

    // Write a text file.
    const std::string expectedText =
        "Katz Engine resource test\n";

    const auto writeResult =
        fileSystem.WriteTextFile(
            "project://Assets/hello.txt",
            expectedText
        );

    if (!Check(
        writeResult.success,
        "Writing a text file should succeed."
    ))
        return EXIT_FAILURE;

    // Read the text file.
    const auto textResult =
        fileSystem.ReadTextFile(
            "project://Assets/hello.txt"
        );

    if (!Check(
        textResult.success,
        "Reading a text file should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        textResult.content == expectedText,
        "Text file contents should match."
    ))
        return EXIT_FAILURE;

    // Read the file as binary data.
    const auto binaryResult =
        fileSystem.ReadBinaryFile(
            "project://Assets/hello.txt"
        );

    if (!Check(
        binaryResult.success,
        "Reading a binary file should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        binaryResult.data.size() == expectedText.size(),
        "Binary file size should match the written content."
    ))
        return EXIT_FAILURE;

    // Existence checks.
    if (!Check(
        fileSystem.Exists(
            "project://Assets/hello.txt",
            error
        ),
        "Existing virtual files should be found."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !fileSystem.Exists(
            "project://Assets/missing.txt",
            error
        ),
        "Missing virtual files should not be found."
    ))
        return EXIT_FAILURE;

    // Virtual path normalization.
    const auto normalizedPath =
        fileSystem.Resolve(
            "PROJECT://Assets\\hello.txt",
            error
        );

    if (!Check(
        normalizedPath.has_value(),
        "Mount names and separators should be normalized."
    ))
        return EXIT_FAILURE;

    if (!Check(
        normalizedPath->virtualPath ==
            "project://Assets/hello.txt",
        "Normalized virtual path should be consistent."
    ))
        return EXIT_FAILURE;

    // Path traversal protection.
    const auto unsafePath =
        fileSystem.Resolve(
            "project://../outside.txt",
            error
        );

    if (!Check(
        !unsafePath.has_value(),
        "Parent-directory traversal must be rejected."
    ))
        return EXIT_FAILURE;

    // Resource manager.
    ResourceManager resourceManager(fileSystem);

    // Asynchronous resource loading.
    // Declare the manager before the job system so the job system
    // shuts down first if an earlier test assertion fails.
    ResourceManager asyncResourceManager(fileSystem);
    Katz::Jobs::JobSystem asyncJobs(2);

    auto asyncFirstJob = asyncResourceManager.LoadAsync(
        asyncJobs,
        "project://Assets/hello.txt"
    );

    auto asyncSecondJob = asyncResourceManager.LoadAsync(
        asyncJobs,
        "PROJECT://Assets/hello.txt"
    );

    const auto asyncFirstResult = asyncFirstJob.Get();
    const auto asyncSecondResult = asyncSecondJob.Get();

    if (!Check(
        asyncFirstResult.Succeeded() &&
        asyncSecondResult.Succeeded(),
        "Asynchronous resource loading should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        asyncFirstResult.handle == asyncSecondResult.handle,
        "Concurrent loads of the same asset should share a handle."
    ))
        return EXIT_FAILURE;

    if (!Check(
        asyncResourceManager.LoadedCount() == 1U,
        "Concurrent requests should not duplicate cached resources."
    ))
        return EXIT_FAILURE;

    auto asyncMissingJob = asyncResourceManager.LoadAsync(
        asyncJobs,
        "project://Assets/does-not-exist.bin"
    );

    const auto asyncMissingResult = asyncMissingJob.Get();

    if (!Check(
        !asyncMissingResult.Succeeded() &&
        !asyncMissingResult.error.empty(),
        "Failed asynchronous loads should return an error."
    ))
        return EXIT_FAILURE;

    asyncJobs.WaitIdle();
    asyncJobs.Shutdown();
    asyncResourceManager.Clear();


    const auto loaded =
        resourceManager.Load("project://Assets/hello.txt");

    if (!Check(
        loaded.Succeeded(),
        "A valid resource should load."
    ))
        return EXIT_FAILURE;

    if (!Check(
        resourceManager.IsLoaded(loaded.handle),
        "Loaded resource handle should be valid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        resourceManager.LoadedCount() == 1U,
        "Resource manager should contain one loaded resource."
    ))
        return EXIT_FAILURE;

    const auto resource = resourceManager.Get(loaded.handle);

    if (!Check(
        resource != nullptr,
        "Resource data should be accessible."
    ))
        return EXIT_FAILURE;

    if (!Check(
        resource->data.size() == expectedText.size(),
        "Resource data size should match the original file."
    ))
        return EXIT_FAILURE;

    // Loading the same path should reuse the cached handle.
    const auto cached =
        resourceManager.Load("PROJECT://Assets/hello.txt");

    if (!Check(
        cached.Succeeded() && cached.handle == loaded.handle,
        "Repeated loads should reuse the existing resource handle."
    ))
        return EXIT_FAILURE;

    if (!Check(
        resourceManager.LoadedCount() == 1U,
        "Repeated loads must not duplicate cached resources."
    ))
        return EXIT_FAILURE;

    // Unloading should invalidate the old handle.
    if (!Check(
        resourceManager.Unload(loaded.handle),
        "Unloading a valid resource should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !resourceManager.IsLoaded(loaded.handle),
        "An unloaded handle must be invalid."
    ))
        return EXIT_FAILURE;

    if (!Check(
        resourceManager.Get(loaded.handle) == nullptr,
        "An unloaded resource should not be returned."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !resourceManager.Unload(loaded.handle),
        "Unloading a stale handle should fail."
    ))
        return EXIT_FAILURE;

    // An already acquired shared pointer keeps its data alive.
    if (!Check(
        resource != nullptr &&
        resource->data.size() == expectedText.size(),
        "Previously acquired resource data should remain alive."
    ))
        return EXIT_FAILURE;

    // Reusing a slot must produce a different generation.
    const auto reloaded =
        resourceManager.Load("project://Assets/hello.txt");

    if (!Check(
        reloaded.Succeeded(),
        "Resource should load again after unloading."
    ))
        return EXIT_FAILURE;

    if (!Check(
        reloaded.handle != loaded.handle,
        "Reused resource slots must have a new generation."
    ))
        return EXIT_FAILURE;

    // Clear all managed resources.
    resourceManager.Clear();

    if (!Check(
        resourceManager.LoadedCount() == 0U,
        "Clear should remove all managed resources."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !resourceManager.IsLoaded(reloaded.handle),
        "Clear should invalidate previously loaded handles."
    ))
        return EXIT_FAILURE;

    const auto missingResource =
        resourceManager.Load("project://Assets/not-found.bin");

    if (!Check(
        !missingResource.Succeeded(),
        "Loading a missing resource should fail."
    ))
        return EXIT_FAILURE;

    if (!Check(
        fileSystem.Unmount("project"),
        "Unmounting the project directory should succeed."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !fileSystem.Resolve("project://Assets/hello.txt", error),
        "Paths should stop resolving after their mount is removed."
    ))
        return EXIT_FAILURE;

    fs::remove_all(testRoot, filesystemError);

    std::cout
        << "[PASS] Katz Engine filesystem, virtual paths, "
        << "resource cache, and handle tests passed.\n";

    return EXIT_SUCCESS;
}
