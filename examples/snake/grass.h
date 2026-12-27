#pragma once
#include "game.h"
#include "simulation.h"

namespace snake {

struct Grass {
    void Init(uint32_t seed);
    void Prepare(int percent, uint64_t clock, xx::XY origin, float scale);
    void Draw(int row, xx::Shader_QuadExtra const* exposure) const;

private:
    static constexpr int sampleRate = 60, tile = 80, fit = 60, species = 6;
    struct Rig {
        float x, y, w, h, duration, root;
        xx::XY center;
        std::vector<xx::Frame> frames;
    } rigs[species]{};
    struct Animation {
        float phase, rate;
        int layer;
    };
    struct Plant {
        xx::XY base;
        float size, flip;
        Animation animation;
        xx::RGBA8 tint;
    };
    struct Bucket {
        std::vector<xx::Shader_QuadData> quads;
        std::vector<Animation> animations;
    };
    std::vector<Plant> plants;
    xx::Shared<xx::Texture> atlas;
    std::array<Bucket,rows+1> buckets;
    int lastPercent{-1};
    uint64_t lastClock{};
    xx::XY lastOrigin{};
    float lastScale{};
    void Bake();
    void Layout(int percent, xx::XY origin, float scale);
};

} // namespace snake
