#include <Katz/Assets/AssetStreamer.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>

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

    using Katz::Assets::AssetPriority;
    using Katz::Assets::AssetRequest;
    using Katz::Assets::AssetStatus;
    using Katz::Assets::AssetStreamer;

    const auto timestamp =
        std::chrono::steady_clock::now()
            .time_since_epoch()
            .count();

    const fs::path testRoot =
        fs::temp_directory_path() /
        ("katz-asset-tests-" + std::to_string(timestamp));

    std::error_code ec;

    fs::create_directories(testRoot, ec);

    if (!Check(!ec, "Test directory should be created."))
        return EXIT_FAILURE;

    Katz::Platform::FileSystem fileSystem;

    std::string error;

    if (!Check(
        fileSystem.Mount("project", testRoot, error),
        "Project mount should succeed."
    ))
        return EXIT_FAILURE;

    const std::string baseText = "Base asset.";
    const std::string childText = "Dependent asset.";
    const std::string backgroundText = "Background asset.";

    if (!Check(
        fileSystem.WriteTextFile(
            "project://Assets/base.txt",
            baseText
        ).success,
        "Base asset should be written."
    ))
        return EXIT_FAILURE;

    if (!Check(
        fileSystem.WriteTextFile(
            "project://Assets/child.txt",
            childText
        ).success,
        "Child asset should be written."
    ))
        return EXIT_FAILURE;

    if (!Check(
        fileSystem.WriteTextFile(
            "project://Assets/background.txt",
            backgroundText
        ).success,
        "Background asset should be written."
    ))
        return EXIT_FAILURE;

    Katz::Resources::ResourceManager resources(fileSystem);

    Katz::Jobs::JobSystem jobs(2);

    AssetStreamer streamer(resources, jobs);

    // Batch loading and dependency ordering.
    std::vector<AssetRequest> requests;

    requests.push_back({
        "project://Assets/base.txt",
        AssetPriority::Normal,
        {}
    });

    requests.push_back({
        "project://Assets/child.txt",
        AssetPriority::High,
        {0U}
    });

    requests.push_back({
        "project://Assets/background.txt",
        AssetPriority::Background,
        {}
    });

    auto batch = streamer.LoadBatch(std::move(requests));

    if (!Check(
        batch.IsValid() && batch.Size() == 3U,
        "Asset batch should contain three requests."
    ))
        return EXIT_FAILURE;

    batch.Wait();

    const auto progress = batch.GetProgress();

    if (!Check(
        progress.total == 3U &&
        progress.pending == 0U &&
        progress.loading == 0U &&
        progress.succeeded == 3U &&
        progress.failed == 0U &&
        progress.cancelled == 0U,
        "All three batch assets should load successfully."
    ))
        return EXIT_FAILURE;

    if (!Check(
        progress.IsComplete(),
        "Completed batch should report complete."
    ))
        return EXIT_FAILURE;

    const auto baseResult = batch.GetResult(0U);
    const auto childResult = batch.GetResult(1U);
    const auto backgroundResult = batch.GetResult(2U);

    if (!Check(
        baseResult && baseResult->Succeeded(),
        "Base asset should load successfully."
    ))
        return EXIT_FAILURE;

    if (!Check(
        childResult && childResult->Succeeded(),
        "Dependent asset should load successfully."
    ))
        return EXIT_FAILURE;

    if (!Check(
        backgroundResult && backgroundResult->Succeeded(),
        "Background asset should load successfully."
    ))
        return EXIT_FAILURE;

    const std::uint64_t expectedBytes =
        static_cast<std::uint64_t>(
            baseText.size() +
            childText.size() +
            backgroundText.size()
        );

    if (!Check(
        progress.bytesLoaded == expectedBytes,
        "Progress should report the correct number of loaded bytes."
    ))
        return EXIT_FAILURE;

    // Dependency failure must prevent dependent loading.
    std::vector<AssetRequest> failedRequests;

    failedRequests.push_back({
        "project://Assets/missing.txt",
        AssetPriority::Critical,
        {}
    });

    failedRequests.push_back({
        "project://Assets/child.txt",
        AssetPriority::High,
        {0U}
    });

    failedRequests.push_back({
        "project://Assets/background.txt",
        AssetPriority::Normal,
        {}
    });

    auto failedBatch =
        streamer.LoadBatch(std::move(failedRequests));

    failedBatch.Wait();

    const auto failedProgress = failedBatch.GetProgress();

    if (!Check(
        failedProgress.succeeded == 1U &&
        failedProgress.failed == 2U,
        "A failed dependency should prevent its dependent from loading."
    ))
        return EXIT_FAILURE;

    const auto dependencyFailure = failedBatch.GetResult(1U);

    if (!Check(
        dependencyFailure &&
        dependencyFailure->status == AssetStatus::Failed,
        "Dependent request should report a failure."
    ))
        return EXIT_FAILURE;

    // Cycles must be rejected before scheduling.
    bool cycleRejected = false;

    try
    {
        std::vector<AssetRequest> cyclicRequests;

        cyclicRequests.push_back({
            "project://Assets/base.txt",
            AssetPriority::Normal,
            {1U}
        });

        cyclicRequests.push_back({
            "project://Assets/child.txt",
            AssetPriority::Normal,
            {0U}
        });

        auto cyclicBatch =
            streamer.LoadBatch(std::move(cyclicRequests));

        static_cast<void>(cyclicBatch);
    }
    catch (const std::invalid_argument&)
    {
        cycleRejected = true;
    }

    if (!Check(
        cycleRejected,
        "Cyclic asset dependencies must be rejected."
    ))
        return EXIT_FAILURE;

    // Invalid dependency indices must be rejected.
    bool invalidIndexRejected = false;

    try
    {
        std::vector<AssetRequest> invalidRequests;

        invalidRequests.push_back({
            "project://Assets/base.txt",
            AssetPriority::Normal,
            {5U}
        });

        auto invalidBatch =
            streamer.LoadBatch(std::move(invalidRequests));

        static_cast<void>(invalidBatch);
    }
    catch (const std::invalid_argument&)
    {
        invalidIndexRejected = true;
    }

    if (!Check(
        invalidIndexRejected,
        "Invalid dependency indices must be rejected."
    ))
        return EXIT_FAILURE;

    jobs.WaitIdle();

    // Deterministic cancellation test.
    // Occupy the only worker before submitting the asset batch.
    Katz::Jobs::JobSystem cancelJobs(1);

    std::promise<void> releaseWorker;
    const auto releaseFuture =
        releaseWorker.get_future().share();

    auto gateJob = cancelJobs.Submit(
        [releaseFuture]
        {
            releaseFuture.wait();
        }
    );

    AssetStreamer cancelStreamer(resources, cancelJobs);

    std::vector<AssetRequest> cancellationRequests;

    cancellationRequests.push_back({
        "project://Assets/base.txt",
        AssetPriority::Critical,
        {}
    });

    cancellationRequests.push_back({
        "project://Assets/child.txt",
        AssetPriority::Normal,
        {}
    });

    cancellationRequests.push_back({
        "project://Assets/background.txt",
        AssetPriority::Background,
        {}
    });

    auto cancellationBatch =
        cancelStreamer.LoadBatch(std::move(cancellationRequests));

    if (!Check(
        cancellationBatch.Cancel(1U),
        "A pending asset request should be cancellable."
    ))
        return EXIT_FAILURE;

    // The only worker can now process the remaining queued requests.
    releaseWorker.set_value();

    gateJob.Get();

    cancellationBatch.Wait();

    const auto cancellationResult =
        cancellationBatch.GetResult(1U);

    if (!Check(
        cancellationResult &&
        cancellationResult->status == AssetStatus::Cancelled,
        "Cancelled asset should retain its cancelled status."
    ))
        return EXIT_FAILURE;

    const auto cancellationProgress =
        cancellationBatch.GetProgress();

    if (!Check(
        cancellationProgress.cancelled == 1U &&
        cancellationProgress.succeeded == 2U,
        "Cancellation progress should be reported correctly."
    ))
        return EXIT_FAILURE;

    if (!Check(
        !cancellationBatch.Cancel(0U),
        "A completed or running asset must not be cancelled as pending."
    ))
        return EXIT_FAILURE;

    cancelJobs.WaitIdle();
    cancelJobs.Shutdown();

    jobs.Shutdown();

    fs::remove_all(testRoot, ec);

    std::cout
        << "[PASS] Katz Engine asset batches, priorities, dependencies, "
        << "progress, failures and cancellation tests passed.\n";

    return EXIT_SUCCESS;
}
