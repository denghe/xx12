#pragma once
#include <algorithm>

namespace terra_star {

struct SimulationClock {
    static constexpr int hz = 120;
    static constexpr double step = 1. / hz;
    double fraction{}; // remaining part of a tick, for render interpolation

    int Advance(double seconds) {
        // Bound catch-up after a debugger stop or a minimized window.
        fraction += std::clamp(seconds, 0., .25) * hz;
        int ticks = int(fraction + 1e-9);
        fraction = std::max(0., fraction - ticks);
        return ticks;
    }
};

} // namespace terra_star
