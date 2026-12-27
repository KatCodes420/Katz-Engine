#include <Katz/Render/ShadowUpdateScheduler.hpp>
#include <Katz/Render/ShadowUpdateInputs.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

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
    using Katz::Render::ShadowUpdateScheduler;

    constexpr double interval = 1.0 / 30.0;
    ShadowUpdateScheduler scheduler{interval};

    if (!Check(
        scheduler.IsValid(),
        "The default shadow refresh interval should be valid."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        scheduler.IsDirty() &&
        scheduler.ShouldUpdate(0.0),
        "A new shadow map should be dirty and immediately eligible."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        scheduler.MarkUpdated(0.0) &&
        scheduler.GetUpdateCount() == 1U &&
        !scheduler.IsDirty(),
        "A successful update should clear dirty state and increment its count."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !scheduler.ShouldUpdate(0.01) &&
        !scheduler.ShouldUpdate(0.02),
        "A clean shadow map should not need another update."
    ))
    {
        return EXIT_FAILURE;
    }

    scheduler.MarkDirty();

    if (!Check(
        scheduler.IsDirty() &&
        !scheduler.ShouldUpdate(0.02),
        "A dirty shadow map should respect its minimum update interval."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        scheduler.ShouldUpdate(interval),
        "A dirty shadow map should become eligible after its interval."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        scheduler.MarkUpdated(interval) &&
        scheduler.GetUpdateCount() == 2U &&
        !scheduler.IsDirty(),
        "The second update should be recorded successfully."
    ))
    {
        return EXIT_FAILURE;
    }

    // Repeated changes must keep the map dirty, but must not bypass the cap.
    scheduler.MarkDirty();
    scheduler.MarkDirty();
    scheduler.MarkDirty();

    if (!Check(
        !scheduler.ShouldUpdate(interval + 0.02),
        "Repeated dirty notifications should not bypass the refresh interval."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        scheduler.ShouldUpdate(interval * 2.0),
        "A continuously dirty map should refresh when the next interval elapses."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        scheduler.MarkUpdated(interval * 2.0) &&
        scheduler.GetUpdateCount() == 3U,
        "A continuously moving shadow caster should keep updating at the capped rate."
    ))
    {
        return EXIT_FAILURE;
    }

    scheduler.MarkDirty();

    if (!Check(
        !scheduler.ShouldUpdate(interval),
        "A backwards timestamp should not trigger a shadow update."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !scheduler.ShouldUpdate(-1.0) &&
        !scheduler.ShouldUpdate(std::numeric_limits<double>::quiet_NaN()) &&
        !scheduler.ShouldUpdate(std::numeric_limits<double>::infinity()),
        "Invalid timestamps should never trigger an update."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !scheduler.MarkUpdated(std::numeric_limits<double>::quiet_NaN()),
        "An invalid timestamp must not be recorded as an update."
    ))
    {
        return EXIT_FAILURE;
    }

    // Mirror the runtime's ten independent shadow-map schedulers:
    // point faces 0-5, directional cascades 6-8, and spotlight 9.
    constexpr std::size_t runtimeShadowMapCount = 10U;
    constexpr std::size_t pointPositiveYSlot = 2U;
    constexpr std::size_t directionalCascade0Slot = 6U;
    constexpr std::size_t directionalCascade1Slot = 7U;
    constexpr std::size_t directionalCascade2Slot = 8U;
    constexpr std::size_t spotlightSlot = 9U;

    std::array<ShadowUpdateScheduler, runtimeShadowMapCount>
        mapSchedulers{};

    bool allMapsInitialized = true;

    for (ShadowUpdateScheduler& mapScheduler : mapSchedulers)
    {
        allMapsInitialized =
            allMapsInitialized &&
            mapScheduler.IsValid() &&
            mapScheduler.IsDirty() &&
            mapScheduler.ShouldUpdate(0.0) &&
            mapScheduler.MarkUpdated(0.0) &&
            !mapScheduler.IsDirty() &&
            mapScheduler.GetUpdateCount() == 1U;
    }

    if (!Check(
        allMapsInitialized,
        "All ten independent shadow maps should initialize and refresh independently."
    ))
    {
        return EXIT_FAILURE;
    }

    const auto dirtyStatesMatch = [&](
        const std::array<bool, runtimeShadowMapCount>& expected
    )
    {
        for (std::size_t index = 0U;
             index < runtimeShadowMapCount;
             ++index)
        {
            if (mapSchedulers[index].IsDirty() != expected[index])
            {
                std::cerr
                    << "[FAIL] Shadow-map slot " << index
                    << " has an unexpected dirty state.\\n";
                return false;
            }
        }

        return true;
    };

    constexpr std::array<bool, runtimeShadowMapCount> initiallyDirty{{
        false, false, true, false, false,
        false, true, true, true, true
    }};

    // Dirty one point face, all three cascades, and the spotlight.
    mapSchedulers[pointPositiveYSlot].MarkDirty();
    mapSchedulers[directionalCascade0Slot].MarkDirty();
    mapSchedulers[directionalCascade1Slot].MarkDirty();
    mapSchedulers[directionalCascade2Slot].MarkDirty();
    mapSchedulers[spotlightSlot].MarkDirty();

    // Repeated changes to one cascade should coalesce into one pending update.
    mapSchedulers[directionalCascade0Slot].MarkDirty();
    mapSchedulers[directionalCascade0Slot].MarkDirty();
    mapSchedulers[directionalCascade0Slot].MarkDirty();

    if (!Check(
        dirtyStatesMatch(initiallyDirty),
        "Dirtying selected point, cascade, and spotlight maps must not dirty unrelated maps."
    ))
    {
        return EXIT_FAILURE;
    }

    const double justBeforeInterval = interval - 1.0e-6;

    bool noEarlyUpdates = true;
    for (const ShadowUpdateScheduler& mapScheduler : mapSchedulers)
    {
        noEarlyUpdates =
            noEarlyUpdates && !mapScheduler.ShouldUpdate(justBeforeInterval);
    }

    if (!Check(
        noEarlyUpdates,
        "No dirty shadow map should bypass its own 30 Hz refresh interval."
    ))
    {
        return EXIT_FAILURE;
    }

    // At 1/30 second, update only the selected point face and cascade zero.
    if (!Check(
        mapSchedulers[pointPositiveYSlot].MarkUpdated(interval) &&
        mapSchedulers[directionalCascade0Slot].MarkUpdated(interval),
        "Eligible point and cascade maps should update independently."
    ))
    {
        return EXIT_FAILURE;
    }

    constexpr double quarterInterval = interval * 0.25;
    const double secondUpdateTime = interval + quarterInterval;

    // Cascade zero is dirtied again immediately after its update. The other
    // cascades and spotlight retain their original independent timestamps.
    mapSchedulers[directionalCascade0Slot].MarkDirty();
    mapSchedulers[directionalCascade0Slot].MarkDirty();

    if (!Check(
        !mapSchedulers[directionalCascade0Slot].ShouldUpdate(secondUpdateTime) &&
        mapSchedulers[directionalCascade1Slot].ShouldUpdate(secondUpdateTime) &&
        mapSchedulers[directionalCascade2Slot].ShouldUpdate(secondUpdateTime) &&
        mapSchedulers[spotlightSlot].ShouldUpdate(secondUpdateTime),
        "Refreshing cascade zero must not reset the other maps' refresh timers."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        mapSchedulers[directionalCascade1Slot].MarkUpdated(secondUpdateTime) &&
        mapSchedulers[spotlightSlot].MarkUpdated(secondUpdateTime),
        "Middle cascade and spotlight should refresh at their own eligible time."
    ))
    {
        return EXIT_FAILURE;
    }

    const double thirdUpdateTime = interval * 2.0;

    // Re-dirty the middle cascade and spotlight. They must wait for their own
    // next intervals even though cascade zero and cascade two are eligible.
    mapSchedulers[directionalCascade1Slot].MarkDirty();
    mapSchedulers[spotlightSlot].MarkDirty();

    if (!Check(
        mapSchedulers[directionalCascade0Slot].ShouldUpdate(thirdUpdateTime) &&
        mapSchedulers[directionalCascade2Slot].ShouldUpdate(thirdUpdateTime) &&
        !mapSchedulers[directionalCascade1Slot].ShouldUpdate(thirdUpdateTime) &&
        !mapSchedulers[spotlightSlot].ShouldUpdate(thirdUpdateTime),
        "Each map should retain its own last-update timestamp and refresh eligibility."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        mapSchedulers[directionalCascade0Slot].MarkUpdated(thirdUpdateTime) &&
        mapSchedulers[directionalCascade2Slot].MarkUpdated(thirdUpdateTime),
        "Near and far cascades should update without affecting the middle cascade or spotlight."
    ))
    {
        return EXIT_FAILURE;
    }

    // The middle cascade and spotlight become eligible one full interval
    // after their own previous updates, independent of the other maps.
    const double fourthUpdateTime =
        secondUpdateTime + interval + 1.0e-6;

    if (!Check(
        mapSchedulers[directionalCascade1Slot].ShouldUpdate(fourthUpdateTime) &&
        mapSchedulers[spotlightSlot].ShouldUpdate(fourthUpdateTime) &&
        !mapSchedulers[directionalCascade0Slot].ShouldUpdate(fourthUpdateTime) &&
        !mapSchedulers[directionalCascade2Slot].ShouldUpdate(fourthUpdateTime),
        "Middle cascade and spotlight should reach eligibility on their own schedules."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        mapSchedulers[directionalCascade1Slot].MarkUpdated(fourthUpdateTime) &&
        mapSchedulers[spotlightSlot].MarkUpdated(fourthUpdateTime),
        "Independently eligible maps should update successfully."
    ))
    {
        return EXIT_FAILURE;
    }

    constexpr std::array<std::uint64_t, runtimeShadowMapCount>
        expectedMapUpdateCounts{{
            1U, 1U, 2U, 1U, 1U,
            1U, 3U, 3U, 2U, 3U
        }};

    bool finalMapStateValid = true;

    for (std::size_t index = 0U;
         index < runtimeShadowMapCount;
         ++index)
    {
        finalMapStateValid =
            finalMapStateValid &&
            !mapSchedulers[index].IsDirty() &&
            mapSchedulers[index].GetUpdateCount() ==
                expectedMapUpdateCounts[index];
    }

    if (!Check(
        finalMapStateValid,
        "All ten maps should finish clean with independent, correctly counted updates."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Ten independent shadow-map schedulers preserve separate dirty states and refresh timestamps.\\n";

    std::cout
        << "[PASS] Point faces, three directional cascades, and spotlight obey independent 30 Hz update limits.\\n";

    // Test the same matrix-change detection used by the runtime.
    using Katz::Render::ShadowMatrixData;
    using Katz::Render::ShadowMatricesDiffer;
    using Katz::Render::ShadowCasterMatricesDiffer;
    using Katz::Render::ShadowUpdateInputsChanged;

    ShadowMatrixData baselineMatrix{};
    baselineMatrix[0] = 1.0F;
    baselineMatrix[5] = 1.0F;
    baselineMatrix[10] = 1.0F;
    baselineMatrix[15] = 1.0F;

    if (!Check(
        !ShadowMatricesDiffer(baselineMatrix, baselineMatrix),
        "Identical finite shadow matrices should be considered unchanged."
    ))
    {
        return EXIT_FAILURE;
    }

    ShadowMatrixData subToleranceMatrix = baselineMatrix;
    subToleranceMatrix[12] =
        Katz::Render::ShadowMatrixChangeTolerance * 0.5F;

    if (!Check(
        !ShadowMatricesDiffer(subToleranceMatrix, baselineMatrix),
        "Matrix noise below the configured tolerance should not dirty a shadow map."
    ))
    {
        return EXIT_FAILURE;
    }

    ShadowMatrixData changedMatrix = baselineMatrix;
    changedMatrix[12] =
        Katz::Render::ShadowMatrixChangeTolerance * 2.0F;

    if (!Check(
        ShadowMatricesDiffer(changedMatrix, baselineMatrix),
        "A matrix change above the configured tolerance should be detected."
    ))
    {
        return EXIT_FAILURE;
    }

    ShadowMatrixData nanMatrix = baselineMatrix;
    nanMatrix[7] = std::numeric_limits<float>::quiet_NaN();

    ShadowMatrixData infiniteMatrix = baselineMatrix;
    infiniteMatrix[9] = std::numeric_limits<float>::infinity();

    if (!Check(
        ShadowMatricesDiffer(nanMatrix, baselineMatrix) &&
        ShadowMatricesDiffer(baselineMatrix, infiniteMatrix),
        "Non-finite current or previously rendered matrices should trigger a refresh."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        ShadowUpdateInputsChanged(
            false,
            baselineMatrix,
            baselineMatrix,
            baselineMatrix,
            baselineMatrix
        ),
        "A shadow map that has never rendered should be considered dirty."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !ShadowUpdateInputsChanged(
            true,
            baselineMatrix,
            baselineMatrix,
            baselineMatrix,
            baselineMatrix
        ),
        "Unchanged camera and caster matrices should not trigger another update."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        ShadowUpdateInputsChanged(
            true,
            changedMatrix,
            baselineMatrix,
            baselineMatrix,
            baselineMatrix
        ),
        "A changed shadow camera matrix should trigger a refresh."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        ShadowUpdateInputsChanged(
            true,
            baselineMatrix,
            baselineMatrix,
            changedMatrix,
            baselineMatrix
        ),
        "A moved shadow caster should trigger a refresh."
    ))
    {
        return EXIT_FAILURE;
    }

    if (!Check(
        !ShadowUpdateInputsChanged(
            true,
            subToleranceMatrix,
            baselineMatrix,
            subToleranceMatrix,
            baselineMatrix
        ),
        "Sub-tolerance camera and caster noise should not trigger a refresh."
    ))
    {
        return EXIT_FAILURE;
    }

    // Runtime shadow scenes contain a cube and an environment caster.
    using ShadowCasterMatrixSet = std::array<ShadowMatrixData, 2U>;

    const ShadowCasterMatrixSet baselineCasterSet{
        baselineMatrix,
        baselineMatrix
    };

    ShadowCasterMatrixSet changedCubeCasterSet = baselineCasterSet;
    changedCubeCasterSet[0] = changedMatrix;

    ShadowCasterMatrixSet changedEnvironmentCasterSet = baselineCasterSet;
    changedEnvironmentCasterSet[1] = changedMatrix;

    if (!Check(
        ShadowCasterMatricesDiffer(
            changedCubeCasterSet,
            baselineCasterSet
        ) &&
        ShadowCasterMatricesDiffer(
            changedEnvironmentCasterSet,
            baselineCasterSet
        ) &&
        !ShadowCasterMatricesDiffer(
            baselineCasterSet,
            baselineCasterSet
        ),
        "The multi-caster detector should independently detect either caster changing."
    ))
    {
        return EXIT_FAILURE;
    }

    // Each map keeps its own camera and caster snapshots.
    std::array<ShadowMatrixData, runtimeShadowMapCount>
        previousShadowMatrices{};
    std::array<ShadowMatrixData, runtimeShadowMapCount>
        currentShadowMatrices{};
    std::array<ShadowCasterMatrixSet, runtimeShadowMapCount>
        previousCasterSets{};
    std::array<ShadowCasterMatrixSet, runtimeShadowMapCount>
        currentCasterSets{};

    previousShadowMatrices.fill(baselineMatrix);
    currentShadowMatrices.fill(baselineMatrix);
    previousCasterSets.fill(baselineCasterSet);
    currentCasterSets.fill(baselineCasterSet);

    // A camera change should dirty only its own map.
    currentShadowMatrices[directionalCascade1Slot] = changedMatrix;

    bool onlyOneCameraMapDirty = true;

    for (std::size_t index = 0U;
         index < runtimeShadowMapCount;
         ++index)
    {
        const bool mapChanged = ShadowUpdateInputsChanged(
            true,
            currentShadowMatrices[index],
            previousShadowMatrices[index],
            currentCasterSets[index],
            previousCasterSets[index]
        );

        onlyOneCameraMapDirty =
            onlyOneCameraMapDirty &&
            (mapChanged == (index == directionalCascade1Slot));
    }

    if (!Check(
        onlyOneCameraMapDirty,
        "Changing one cascade camera should dirty only that cascade."
    ))
    {
        return EXIT_FAILURE;
    }

    // Moving the environment caster in one map must not dirty unrelated maps.
    currentShadowMatrices.fill(baselineMatrix);
    currentCasterSets[pointPositiveYSlot][1] = changedMatrix;

    bool onlyOneEnvironmentCasterMapDirty = true;

    for (std::size_t index = 0U;
         index < runtimeShadowMapCount;
         ++index)
    {
        const bool mapChanged = ShadowUpdateInputsChanged(
            true,
            currentShadowMatrices[index],
            previousShadowMatrices[index],
            currentCasterSets[index],
            previousCasterSets[index]
        );

        onlyOneEnvironmentCasterMapDirty =
            onlyOneEnvironmentCasterMapDirty &&
            (mapChanged == (index == pointPositiveYSlot));
    }

    if (!Check(
        onlyOneEnvironmentCasterMapDirty,
        "Changing one map's environment caster should dirty only that map."
    ))
    {
        return EXIT_FAILURE;
    }

    // The animated cube is shared by all ten shadow scenes, so its movement
    // should invalidate every map that contains it.
    currentCasterSets.fill(baselineCasterSet);

    for (std::size_t index = 0U;
         index < runtimeShadowMapCount;
         ++index)
    {
        currentCasterSets[index][0] = changedMatrix;
    }

    bool sharedCubeDirtiesEveryMap = true;

    for (std::size_t index = 0U;
         index < runtimeShadowMapCount;
         ++index)
    {
        sharedCubeDirtiesEveryMap =
            sharedCubeDirtiesEveryMap &&
            ShadowUpdateInputsChanged(
                true,
                baselineMatrix,
                previousShadowMatrices[index],
                currentCasterSets[index],
                previousCasterSets[index]
            );
    }

    if (!Check(
        sharedCubeDirtiesEveryMap,
        "A shared moving cube should dirty all ten maps containing it."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout
        << "[PASS] Runtime shadow-input detection handles initial, camera, caster, and unchanged states.\n";

    std::cout
        << "[PASS] Shadow matrix tolerance rejects small noise and detects non-finite values.\n";

    std::cout
        << "[PASS] Cube and environment caster matrices are tracked independently per map.\n";

    const ShadowUpdateScheduler zeroInterval{0.0};

    if (!Check(
        !zeroInterval.IsValid() &&
        !zeroInterval.ShouldUpdate(0.0),
        "A zero refresh interval should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    const ShadowUpdateScheduler negativeInterval{-0.1};

    if (!Check(
        !negativeInterval.IsValid(),
        "A negative refresh interval should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    const ShadowUpdateScheduler infiniteInterval{
        std::numeric_limits<double>::infinity()
    };

    if (!Check(
        !infiniteInterval.IsValid(),
        "An infinite refresh interval should be rejected."
    ))
    {
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Shadow update scheduler regression tests.\n";
    return EXIT_SUCCESS;
}
