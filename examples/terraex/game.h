#pragma once
#include "xx_gamebase.h"
#include "xx_scenebase.h"

namespace terraex {

struct Game final : xx::GameBaseEx {
    static constexpr int viewCols = 23, viewRows = 14, pixelScale = 12;
    std::filesystem::path capturePath;
    double runSeconds{}, started{};
    bool demo{}, failed{};
    bool grid{}, raw{}, hud{true};

    void Init() override;
    void GfxInit() override;
    void Update() override;
    void Draw() override;
    void OnMouseWheel(double x, double y) override;
    void OnExit() override;
};

} // namespace terraex
