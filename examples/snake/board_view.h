#pragma once
#include "grass.h"
#include "visuals.h"
#include "xx_stbimage.h"

namespace snake {

// Only rendering data crosses this boundary. The CPU board remains authoritative.
struct BoardView {
    void Init(uint32_t seed, VisualSettings settings, xx::STBImage const& background,
              xx::STBImage const& sprites, xx::STBImage const& mask);
    void Layout(Game const& game, xx::XY origin);
    void Prepare(Simulation const& sim, int grassPercent, int brightness, BoardFrame const& frame);
    void Draw();

private:
    // Match board.hlsl. Each row of Params occupies one constant register.
    struct Params {
        xx::XY clipOrigin, clipSize;
        float exposure, phase, pulse, redPulse;
        float radiusScale, power, aura, width;
        float glow, wave, evolution, sceneScale;
        uint32_t foodReach, liveReach, stage, length;
        uint32_t sparkCell, sparkFrame;
        float skinScale, padding;
    } params{};
    struct Paint {
        uint32_t kind, value, row, frame;
        uint32_t turn, field, broken, skinId;
        xx::XY offset;
        float pivot;
        uint32_t edible;
        float delta[4];
    };
    static_assert(sizeof(Params) == 96 && sizeof(Paint) == 64);
    std::array<Paint,cellCount> paint{};
    xx::DX12Buffer cells, lights;
    xx::DX12Compute binLights;
    xx::DXPipeline board;
    xx::Texture canvas, sprites, materials, fields;
    Grass grass;
};

} // namespace snake
