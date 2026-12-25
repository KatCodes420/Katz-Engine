#pragma once

namespace Katz::Core
{
    struct Version final
    {
        unsigned int major;
        unsigned int minor;
        unsigned int patch;
    };

    inline constexpr Version kEngineVersion{0, 1, 0};
}
