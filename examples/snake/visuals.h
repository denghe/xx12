#pragma once
#include "simulation.h"
#include <algorithm>

namespace snake {

struct VisualSettings {
    int radius{71}, power{17}, aura{100}, flow{200};
};

// Wall time drives sprites and pulses; the spectrum follows the capped input
// clock. Neither clock advances while looking at a frozen board or its menu.
struct AnimationClock {
    static constexpr uint32_t period = 10'000'000;
    uint64_t ms{};
    uint32_t flow{};

    void Advance(int elapsed, int percent, Board const& b) {
        ms += elapsed;
        int steps = 10 + (b.stage == endlessStage ? std::min(b.sheds,50) : 0);
        flow = (flow + std::min(maxFrameMs,elapsed)*percent*steps) % period;
    }
    float Phase() const { return float(flow)/period; }
};

struct BoardFrame {
    AnimationClock time;
    int mealCell{cellCount}, mealAge{720}, shedAge{800}, lossAge{};
    bool dimmed{};
};

} // namespace snake
