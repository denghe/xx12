#pragma once
#include "game.h"
#include "ui_slider_row.h"

namespace terra_star {

struct SceneShipLab final : GameScene {
    void Init();
    void OnEscape() override;
    bool BeginFrame() override;
    void Layout() override;
    void Tick() override { ship.TickRotation(); }
    void PrepareFrame(double fraction) override;
    void DrawContent() override;

private:
    bool fromMining{};
    Ship ship;
    int displayedDamage{}, displayedRate{};
    float previewSpeed = 100;
    xx::XY previewCenter, previewArea;
    std::array<SliderRow, std::size(settings)> rows;
    SliderRow speedRow;
    xx::Shared<xx::Node> preview;
    xx::Shared<xx::Label> status, dps;
    std::array<xx::Shared<xx::Label>,5> times;

    void BuildPanel();
    void BuildPreview();
    void Sync(std::string_view message);
    void Save();
};

} // namespace terra_star
