#pragma once
#include "game.h"
#include "simulation.h"

namespace snake {

struct Grass {
    void Init(uint32_t seed);
    void Prepare(int percent, uint64_t clock, xx::XY origin, float scale);
    void Draw(int row, xx::Shader_QuadExtra const* exposure);

private:
    static constexpr int phases = 48, tile = 80, fit = 60, species = 6;
    struct Rig {
        float x, y, w, h, duration;
        xx::XY center;
        float root[phases];
    } rigs[species]{};
    struct Plant {
        xx::XY base;
        float size, flip, phase, rate;
        int layer;
        xx::RGBA8 tint;
    };
    std::vector<Plant> plants;
    xx::Shared<xx::Texture> frames;
    std::array<std::vector<xx::Shader_QuadData>,rows+1> buckets;
    int lastPercent{-1};
    uint64_t lastClock{};
    xx::XY lastOrigin{};
    float lastScale{};
    void Bake(int layer);
};

} // namespace snake
