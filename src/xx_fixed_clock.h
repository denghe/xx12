#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace xx {

// Accumulates render-frame time and reports complete fixed-rate updates.
// `fraction` is the part of the next update that is available for interpolation.
template<int Hz = 120>
struct FixedClock {
    static_assert(Hz > 0);
    static constexpr int hz = Hz;
    static constexpr double step = 1. / Hz;

    double fraction{};

    constexpr void Reset() noexcept { fraction = 0; }

    // A caller may provide a catch-up limit for applications that should forget
    // elapsed time after being suspended. The default retains all finite time.
    [[nodiscard]] int Advance(double seconds,
                              double maxCatchUp = (std::numeric_limits<double>::infinity)()) noexcept {
        if (!(seconds > 0) || !std::isfinite(seconds)) return 0;
        if (maxCatchUp > 0 && std::isfinite(maxCatchUp)) seconds = (std::min)(seconds, maxCatchUp);
        else if (!(maxCatchUp > 0)) seconds = 0;

        constexpr double maxTicks = double((std::numeric_limits<int>::max)());
        double total = fraction + seconds * Hz;
        if (total >= maxTicks) {
            fraction = 0;
            return (std::numeric_limits<int>::max)();
        }

        // The epsilon keeps an exact tick boundary from being postponed by a
        // single floating-point rounding error.
        int ticks = int(total + 1e-10);
        fraction = (std::max)(0., total - ticks);
        return ticks;
    }
};

} // namespace xx
