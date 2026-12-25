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

    const auto fileMetadata =
        fileSystem.GetMetadata("project://Assets/hello.txt", error);

    if (!Check(
        fileMetadata.has_value(),
        "File metadata should be available."
    ))
        return EXIT_FAILURE;

    if (!Check(
        fileMetadata->sizeBytes == expectedText.size(),
        "Filesystem metadata should report the correct size."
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

    if (!Check(
        resource->metadata.type ==
            Katz::Resources::ResourceType::Text,
        "Text files should be identified as Text resources."
    ))
        return EXIT_FAILURE;

    if (!Check(
        resource->metadata.sizeBytes == expectedText.size(),
        "Resource metadata should contain the correct size."
    ))
        return EXIT_FAILURE;

    if (!Check(
        resourceManager.GetReferenceCount(loaded.handle) == 1U,
        "Resource manager should track external references."
    ))
        return EXIT_FAILURE;

    if (!Check(
        resourceManager.CachedBytes() == expectedText.size(),
        "Resource manager should account for cached bytes."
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

    // Resource type identification, memory budget, and LRU eviction.
    const std::string smallText = "x";

    const auto smallWrite = fileSystem.WriteTextFile(
        "project://Assets/small.bin",
        smallText
    );

    if (!Check(
        smallWrite.success,
        "Small test resource should be written."
    ))
        return EXIT_FAILURE;

    Katz::Resources::ResourceManager lruManager(
        fileSystem,
        static_cast<std::uint64_t>(expectedText.size())
    );

    const auto largeResource =
        lruManager.Load("project://Assets/hello.txt");

    if (!Check(
        largeResource.Succeeded(),
        "Resource within the memory budget should load."
    ))
        return EXIT_FAILURE;

    const auto smallResource =
        lruManager.Load("project://Assets/small.bin");

    if (!Check(
        smallResource.Succeeded(),
        "A new resource should load after LRU eviction."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !lruManager.IsLoaded(largeResource.handle),
        "The least recently used unreferenced resource should be evicted."
    ))
        return EXIT_FAILURE;

    if (!Check(
        lruManager.IsLoaded(smallResource.handle) &&
        lruManager.CachedBytes() == smallText.size(),
        "Cache accounting should reflect the remaining resource."
    ))
        return EXIT_FAILURE;

    const auto smallResourceData =
        lruManager.Get(smallResource.handle);

    if (!Check(
        smallResourceData != nullptr &&
        smallResourceData->metadata.type ==
            Katz::Resources::ResourceType::Binary,
        "Binary resources should be identified correctly."
    ))
        return EXIT_FAILURE;

    // A referenced resource cannot be evicted to satisfy a smaller budget.
    Katz::Resources::ResourceManager pinnedManager(
        fileSystem,
        static_cast<std::uint64_t>(expectedText.size())
    );

    const auto pinnedLoad =
        pinnedManager.Load("project://Assets/hello.txt");

    if (!Check(
        pinnedLoad.Succeeded(),
        "Pinned-manager test resource should load."
    ))
        return EXIT_FAILURE;

    auto pinnedResource = pinnedManager.Get(pinnedLoad.handle);

    if (!Check(
        pinnedResource != nullptr,
        "Pinned resource should be available."
    ))
        return EXIT_FAILURE;

    if (!Check(
        pinnedManager.GetReferenceCount(pinnedLoad.handle) == 1U,
        "Pinned resource should have one external reference."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !pinnedManager.SetMemoryBudget(1U),
        "A lower budget should fail when a resource is pinned."
    ))
        return EXIT_FAILURE;

    if (!Check(
        pinnedManager.CachedBytes() == expectedText.size(),
        "Pinned resource data should not be evicted."
    ))
        return EXIT_FAILURE;

    pinnedResource.reset();

    if (!Check(
        pinnedManager.EvictUnused() == 1U,
        "Unreferenced resources should be evictable."
    ))
        return EXIT_FAILURE;

    if (!Check(
        pinnedManager.CachedBytes() == 0U,
        "Eviction should update cache memory accounting."
    ))
        return EXIT_FAILURE;

    const auto oversizedLoad =
        pinnedManager.Load("project://Assets/hello.txt");

    if (!Check(
        !oversizedLoad.Succeeded(),
        "A resource larger than the configured budget must be rejected."
    ))
        return EXIT_FAILURE;

    if (!Check(
        pinnedManager.SetMemoryBudget(0U),
        "A zero memory budget should restore unlimited caching."
    ))
        return EXIT_FAILURE;

    // Manual resource reload after the source file changes.
    const std::string originalReloadText = "resource version one";
    const std::string updatedReloadText =
        "resource version two with additional data";

    const auto initialReloadWrite = fileSystem.WriteTextFile(
        "project://Assets/reload.txt",
        originalReloadText
    );

    if (!Check(
        initialReloadWrite.success,
        "Reload test file should be created."
    ))
        return EXIT_FAILURE;

    Katz::Resources::ResourceManager reloadManager(fileSystem);

    const auto reloadLoad =
        reloadManager.Load("project://Assets/reload.txt");

    if (!Check(
        reloadLoad.Succeeded(),
        "Reload test resource should load."
    ))
        return EXIT_FAILURE;

    auto reloadPin = reloadManager.Get(reloadLoad.handle);

    if (!Check(
        reloadPin != nullptr,
        "Reload resource should be accessible."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !reloadManager.Reload(reloadLoad.handle).success,
        "Reload should be rejected while external references exist."
    ))
        return EXIT_FAILURE;

    reloadPin.reset();

    const auto updatedReloadWrite = fileSystem.WriteTextFile(
        "project://Assets/reload.txt",
        updatedReloadText
    );

    if (!Check(
        updatedReloadWrite.success,
        "Updated resource file should be written."
    ))
        return EXIT_FAILURE;

    const auto reloadResult =
        reloadManager.ReloadIfChanged(reloadLoad.handle);

    if (!Check(
        reloadResult.success && reloadResult.reloaded,
        "Modified resources should reload successfully."
    ))
        return EXIT_FAILURE;

    if (!Check(
        reloadManager.IsLoaded(reloadLoad.handle),
        "Reload should preserve the existing resource handle."
    ))
        return EXIT_FAILURE;

    const auto updatedResource =
        reloadManager.Get(reloadLoad.handle);

    if (!Check(
        updatedResource != nullptr &&
        updatedResource->data.size() == updatedReloadText.size(),
        "Reload should replace the resource data."
    ))
        return EXIT_FAILURE;

    updatedResource.reset();

    const auto unchangedReload =
        reloadManager.ReloadIfChanged(reloadLoad.handle);

    if (!Check(
        unchangedReload.success && !unchangedReload.reloaded,
        "Unchanged resources should not reload unnecessarily."
    ))
        return EXIT_FAILURE;

    reloadManager.Clear();
    lruManager.Clear();
    pinnedManager.Clear();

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
