#pragma once
#include "xx_gamebase.h"
#include "xx_scenebase.h"
#include "tiles.h"

namespace terraex {

struct Game final : xx::GameBaseEx {
    static constexpr int viewCols = 23, viewRows = 14, designPixelScale = 2; // 2 screen px per 48px atlas texel
    std::filesystem::path capturePath;
    double runSeconds{}, started{};
    bool demo{}, failed{};
    bool earsPreview{};
    bool grid{}, raw{}, hud{true}, fitMap{};
    Overlay overlay{};
    bool leftDown{}, rightDown{};

    void Init() override;
    void GfxInit() override;
    void Update() override;
    void Draw() override;
    void OnMouseDown(int button, int) override;
    void OnMouseUp(int button) override;
    void OnMouseCancel() override { leftDown = rightDown = false; }
    void OnMouseWheel(double x, double y) override;
    void OnExit() override;
};

} // namespace terraex
