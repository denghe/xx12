#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <limits>

namespace xx {

// Accumulates render-frame time and reports complete fixed-rate updates.
// `fraction` is the part of the next update that is available for interpolation.
template<int Hz = 120, std::floating_point Real = double>
struct FixedClock {
    static_assert(Hz > 0);
    static constexpr int hz = Hz;
    static constexpr Real step = Real(1) / Hz;

    Real fraction{};

    constexpr void Reset() noexcept { fraction = 0; }

    // A caller may provide a catch-up limit for applications that should forget
    // elapsed time after being suspended. The default retains all finite time.
    [[nodiscard]] int Advance(Real seconds,
                              Real maxCatchUp = (std::numeric_limits<Real>::infinity)()) noexcept {
        if (!(seconds > 0) || !std::isfinite(seconds)) return 0;
        if (maxCatchUp > 0 && std::isfinite(maxCatchUp)) seconds = (std::min)(seconds, maxCatchUp);
        else if (!(maxCatchUp > 0)) seconds = 0;

        constexpr Real maxTicks = Real((std::numeric_limits<int>::max)());
        Real total = fraction + seconds * Hz;
        if (total >= maxTicks) {
            fraction = 0;
            return (std::numeric_limits<int>::max)();
        }

        // Allow for rounding when a tick spans many short frames.
        constexpr Real tolerance = std::same_as<Real, float> ? Real(1e-5f) : Real(1e-10);
        int ticks = int(total + tolerance);
        fraction = (std::max)(Real(0), total - ticks);
        return ticks;
    }
};

} // namespace xx
