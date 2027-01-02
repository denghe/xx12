#pragma once
#include "game.h"

namespace terra_star {

struct SceneMenu final : GameScene {
    void Init();
    void OnEscape() override { game.running = false; }
    void Tick() override { ship.TickRotation(); }
    void PrepareFrame(double fraction) override;
    void Layout() override;
    void DrawContent() override;

private:
    Ship ship;
    xx::XY shipCenter{}, previewArea{};
    xx::Shared<xx::Label> exitHint;
};

} // namespace terra_star
