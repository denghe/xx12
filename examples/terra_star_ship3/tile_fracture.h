#pragma once
#include "settings.h"
#include "xx_math.h"
#include <array>
#include <vector>

namespace terra_star {

// One complete crack polyline. The full network is generated deterministically
// per tile; health only controls which lines are visible at each stage.
struct TileCrackLine {
    std::vector<xx::XY> points;
    float stage{}; // damage threshold in [0, 1)
    float width{1.f};
};

struct TileShard {
    std::vector<std::array<xx::XY, 3>> triangles;
};

struct TileFracture {
    std::vector<TileCrackLine> cracks;
    std::vector<TileShard> shards;
};

TileFracture MakeTileFracture(int x, int y, FractureSettings const& cfg = {});

} // namespace terra_star
