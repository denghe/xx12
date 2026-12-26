#pragma once
#include "game.h"
#include "view.h"
#include "xx_bmtext.h"
#include <optional>

namespace terraex {

struct SceneMining final : xx::SceneBase {
    void Init();
    void Update() override;
    void Draw() override;
    void OnResize(bool) override;
    void OnMouseWheel(double x, double y) override;

private:
    Game& game = static_cast<Game&>(*xx::GameBase::instance);
    Terrain world;
    Ship ship;
    View view;
    xx::Camera camera;
    SimulationClock clock;
    double lastUpdate{};
    xx::XY previousMouse{}, offset{};
    float zoom{1};
    std::optional<xx::XYi> brushStart;
    int radius{};
    bool pan{}, follow{true}, brush{};
    xx::BMText status, info, hints;
    xx::XY ringCenter{}, statusSize{}, infoSize{}, hintSize{}, hintPos{}, infoPos{}, statusPos{};
    float ringRadius{}, ringInner{}, unit{};
    std::string lastInfo;
    int shownMined{-1};

    void Home();
    void SetView(xx::XY center);
    void PrepareFrame();
    void UpdateLabels(xx::XYi cell);
};

} // namespace terraex
