#include <Katz/Render/ShadowUpdateScheduler.hpp>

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
