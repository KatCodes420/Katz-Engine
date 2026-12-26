#include <Katz/Render/ShadowDebugController.hpp>

#include <cstddef>
#include <cstdlib>
#include <iostream>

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

#define REQUIRE(condition, message) \
    do \
    { \
        if (!Check((condition), (message))) \
            return EXIT_FAILURE; \
    } while (false)

int main()
{
    using Katz::Render::ShadowDebugController;
    using Katz::Render::ShadowDebugMode;

    ShadowDebugController controller;

    REQUIRE(
        controller.GetMode() == ShadowDebugMode::Disabled,
        "Debug mode should initially be disabled."
    );
    REQUIRE(
        controller.GetSelectedMapIndex() == 0U,
        "First shadow map should initially be selected."
    );

    auto update = controller.Update(true, false, false);

    REQUIRE(update.modeChanged, "First Tab press should change the mode.");
    REQUIRE(
        controller.GetMode() == ShadowDebugMode::ShadowMap,
        "First Tab press should enable shadow-map preview."
    );

    update = controller.Update(true, false, false);

    REQUIRE(!update.modeChanged, "Holding Tab must not repeat the transition.");
    REQUIRE(
        controller.GetMode() == ShadowDebugMode::ShadowMap,
        "Holding Tab should leave the mode unchanged."
    );

    static_cast<void>(controller.Update(false, false, false));
    update = controller.Update(true, false, false);

    REQUIRE(update.modeChanged, "Second Tab press should change the mode.");
    REQUIRE(
        controller.GetMode() == ShadowDebugMode::Cascades,
        "Second Tab press should enable cascade visualization."
    );

    static_cast<void>(controller.Update(false, false, false));
    update = controller.Update(true, false, false);

    REQUIRE(update.modeChanged, "Third Tab press should change the mode.");
    REQUIRE(
        controller.GetMode() == ShadowDebugMode::Disabled,
        "Third Tab press should restore normal rendering."
    );

    // A held PageUp advances only once.
    update = controller.Update(false, true, false);

    REQUIRE(update.mapChanged, "PageUp should report a map change.");
    REQUIRE(
        controller.GetSelectedMapIndex() == 1U,
        "PageUp should select the next map."
    );

    update = controller.Update(false, true, false);

    REQUIRE(!update.mapChanged, "Holding PageUp must not repeat selection.");
    REQUIRE(
        controller.GetSelectedMapIndex() == 1U,
        "Holding PageUp should leave the selected map unchanged."
    );

    // Verify the upper wraparound: nine more steps from index one.
    static_cast<void>(controller.Update(false, false, false));

    for (std::size_t step = 0U; step < 9U; ++step)
    {
        update = controller.Update(false, true, false);
        REQUIRE(update.mapChanged, "Each new PageUp press should change the map.");
        static_cast<void>(controller.Update(false, false, false));
    }

    REQUIRE(
        controller.GetSelectedMapIndex() == 0U,
        "PageUp should wrap from map nine to map zero."
    );

    // Verify the lower wraparound.
    update = controller.Update(false, false, true);

    REQUIRE(update.mapChanged, "PageDown should report a map change.");
    REQUIRE(
        controller.GetSelectedMapIndex() == 9U,
        "PageDown should wrap from map zero to map nine."
    );

    // Holding PageDown must also be edge-triggered.
    update = controller.Update(false, false, true);

    REQUIRE(!update.mapChanged, "Holding PageDown must not repeat selection.");
    REQUIRE(
        controller.GetSelectedMapIndex() == 9U,
        "Holding PageDown should preserve map nine."
    );

    static_cast<void>(controller.Update(false, false, false));

    // Every possible single-key selection remains in range.
    for (std::size_t step = 0U;
         step < ShadowDebugController::ShadowMapCount * 3U;
         ++step)
    {
        static_cast<void>(controller.Update(false, true, false));
        static_cast<void>(controller.Update(false, false, false));

        REQUIRE(
            controller.GetSelectedMapIndex() <
                ShadowDebugController::ShadowMapCount,
            "Selected map index must always be valid."
        );
    }

    std::cout << "[PASS] Tab cycles all three debug modes.\n";
    std::cout << "[PASS] Key holds do not repeat transitions.\n";
    std::cout << "[PASS] PageUp and PageDown wrap across ten maps.\n";
    std::cout << "[PASS] Selected map index always remains valid.\n";
    std::cout << "Katz.Render.ShadowDebugController: PASS\n";

    return EXIT_SUCCESS;
}
