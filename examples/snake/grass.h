#pragma once
#include "game.h"
#include "simulation.h"

namespace snake {

struct Grass {
    void Init(uint32_t seed);
    void Prepare(int percent, uint64_t clock);
    void Draw();
    xx::Texture color, depth;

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
        float light;
    };
    struct Blade {
        xx::XY center, span;
        uint32_t tile;
        float root, light, hue;
    };
    static_assert(sizeof(Blade) == 32);
    std::vector<Plant> plants;
    std::vector<Blade> blades;
    std::vector<Animation> animations;
    xx::Shared<xx::Texture> atlas;
    xx::DXPipeline foliage, roots;
    xx::DX12Buffer instances;
    int lastPercent{-1};
    uint64_t lastClock{};
    void Bake();
    void Layout(int percent);
};

} // namespace snake
