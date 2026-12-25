#include <Katz/Jobs/JobSystem.hpp>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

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
    using Katz::Jobs::JobSystem;

    JobSystem jobs(2);

    if (!Check(
        jobs.WorkerCount() == 2U,
        "Job system should create the requested worker count."
    ))
        return EXIT_FAILURE;

    // A normal job returning a value.
    auto numberJob = jobs.Submit(
        []
        {
            return 42;
        }
    );

    if (!Check(
        numberJob.Get() == 42,
        "A job should return its result."
    ))
        return EXIT_FAILURE;

    if (!Check(
        numberJob.IsReady(),
        "A completed job should report ready."
    ))
        return EXIT_FAILURE;

    // Void-returning jobs.
    std::atomic<int> completedJobs{0};

    std::vector<Katz::Jobs::Job<void>> manyJobs;
    manyJobs.reserve(100);

    for (int index = 0; index < 100; ++index)
    {
        manyJobs.emplace_back(
            jobs.Submit(
                [&completedJobs]
                {
                    completedJobs.fetch_add(
                        1,
                        std::memory_order_relaxed
                    );
                }
            )
        );
    }

    for (auto& job : manyJobs)
    {
        job.Get();
    }

    if (!Check(
        completedJobs.load(std::memory_order_relaxed) == 100,
        "All submitted worker jobs should execute."
    ))
        return EXIT_FAILURE;

    // Dependency ordering.
    std::atomic<int> sequence{0};

    auto first = jobs.Submit(
        [&sequence]
        {
            sequence.store(1, std::memory_order_release);
        }
    );

    auto second = jobs.SubmitAfter(
        {first.Handle()},
        [&sequence]
        {
            if (sequence.load(std::memory_order_acquire) != 1)
            {
                throw std::runtime_error(
                    "First dependency did not complete."
                );
            }

            sequence.store(2, std::memory_order_release);
            return 200;
        }
    );

    auto third = jobs.SubmitAfter(
        {first.Handle(), second.Handle()},
        [&sequence]
        {
            if (sequence.load(std::memory_order_acquire) != 2)
            {
                throw std::runtime_error(
                    "Second dependency did not complete."
                );
            }

            sequence.store(3, std::memory_order_release);
        }
    );

    third.Get();
    const int secondResult = second.Get();
    first.Get();

    if (!Check(
        sequence.load(std::memory_order_acquire) == 3,
        "Dependent jobs should execute in the required order."
    ))
        return EXIT_FAILURE;

    if (!Check(
        secondResult == 200,
        "Dependent jobs should preserve their return values."
    ))
        return EXIT_FAILURE;

    // Duplicate dependencies must be rejected.
    auto duplicateParent = jobs.Submit([] {});
    bool duplicateDependencyRejected = false;

    try
    {
        auto invalidDuplicate = jobs.SubmitAfter(
            {duplicateParent.Handle(), duplicateParent.Handle()},
            [] {}
        );

        static_cast<void>(invalidDuplicate);
    }
    catch (const std::invalid_argument&)
    {
        duplicateDependencyRejected = true;
    }

    duplicateParent.Get();

    if (!Check(
        duplicateDependencyRejected,
        "Duplicate dependencies must be rejected."
    ))
        return EXIT_FAILURE;

    // Exception propagation through the future.
    auto failingJob = jobs.Submit(
        []
        {
            throw std::runtime_error("Intentional job failure.");
            return 0;
        }
    );

    bool futureExceptionCaught = false;

    try
    {
        static_cast<void>(failingJob.Get());
    }
    catch (const std::runtime_error&)
    {
        futureExceptionCaught = true;
    }

    if (!Check(
        futureExceptionCaught,
        "Exceptions should be propagated through the job result."
    ))
        return EXIT_FAILURE;

    // Exceptions are also available through JobHandle.
    bool handleExceptionCaught = false;

    try
    {
        failingJob.Handle().RethrowIfFailed();
    }
    catch (const std::runtime_error&)
    {
        handleExceptionCaught = true;
    }

    if (!Check(
        handleExceptionCaught,
        "Job handles should expose task exceptions."
    ))
        return EXIT_FAILURE;

    // A failed dependency still completes its dependency relationship.
    std::atomic<bool> dependentExecuted{false};

    auto failedParent = jobs.Submit(
        []
        {
            throw std::runtime_error("Parent failed.");
        }
    );

    auto dependent = jobs.SubmitAfter(
        {failedParent.Handle()},
        [&dependentExecuted]
        {
            dependentExecuted.store(true, std::memory_order_release);
        }
    );

    dependent.Get();

    if (!Check(
        dependentExecuted.load(std::memory_order_acquire),
        "A dependent job should run after a failed prerequisite completes."
    ))
        return EXIT_FAILURE;

    bool parentFailureCaught = false;

    try
    {
        failedParent.Handle().RethrowIfFailed();
    }
    catch (const std::runtime_error&)
    {
        parentFailureCaught = true;
    }

    if (!Check(
        parentFailureCaught,
        "A failed dependency should retain its exception."
    ))
        return EXIT_FAILURE;

    // Cross-system dependencies must be rejected.
    JobSystem otherJobs(1);

    auto foreignJob = otherJobs.Submit(
        []
        {
            return 7;
        }
    );

    bool foreignDependencyRejected = false;

    try
    {
        auto invalidJob = jobs.SubmitAfter(
            {foreignJob.Handle()},
            []
            {
                return 1;
            }
        );

        static_cast<void>(invalidJob);
    }
    catch (const std::invalid_argument&)
    {
        foreignDependencyRejected = true;
    }

    foreignJob.Get();

    otherJobs.Shutdown();

    if (!Check(
        foreignDependencyRejected,
        "Dependencies from another job system must be rejected."
    ))
        return EXIT_FAILURE;

    // Repeatedly verify that JobHandle::Wait wakes correctly.
    for (int index = 0; index < 500; ++index)
    {
        auto waitJob = jobs.Submit([] { return 123; });

        waitJob.Handle().Wait();

        if (!Check(
            waitJob.IsReady(),
            "JobHandle::Wait should return after task completion."
        ))
            return EXIT_FAILURE;

        if (!Check(
            waitJob.Get() == 123,
            "A waited job should preserve its result."
        ))
            return EXIT_FAILURE;
    }

    // WaitIdle should include all accepted dependent jobs.
    jobs.WaitIdle();

    if (!Check(
        jobs.WorkerCount() == 2U,
        "Worker threads should remain available before shutdown."
    ))
        return EXIT_FAILURE;

    // Shutdown drains already accepted work.
    std::atomic<bool> shutdownJobExecuted{false};

    auto shutdownJob = jobs.Submit(
        [&shutdownJobExecuted]
        {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(10)
            );

            shutdownJobExecuted.store(
                true,
                std::memory_order_release
            );
        }
    );

    jobs.Shutdown();
    shutdownJob.Get();

    if (!Check(
        shutdownJobExecuted.load(std::memory_order_acquire),
        "Shutdown should allow accepted work to finish."
    ))
        return EXIT_FAILURE;

    if (!Check(
        jobs.WorkerCount() == 0U,
        "Shutdown should join all worker threads."
    ))
        return EXIT_FAILURE;

    // New submissions must be rejected after shutdown.
    bool submissionRejected = false;

    try
    {
        auto rejectedJob = jobs.Submit(
            []
            {
                return 1;
            }
        );

        static_cast<void>(rejectedJob);
    }
    catch (const std::logic_error&)
    {
        submissionRejected = true;
    }

    if (!Check(
        submissionRejected,
        "New jobs must be rejected after shutdown."
    ))
        return EXIT_FAILURE;

    std::cout
        << "[PASS] Katz Engine job workers, results, dependencies, "
        << "exceptions, and shutdown tests passed.\n";

    return EXIT_SUCCESS;
}
