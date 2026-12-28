#pragma once
#include "view.h"
#include "xx_bmtext.h"
#include "xx_gamebase.h"
#include <filesystem>
#include <optional>
#include <string>

namespace terraex2 {

struct Game final : xx::GameBase {
    static constexpr double minScale = 3.5e-7;
    static constexpr double maxScale = 64.0;

    std::filesystem::path capturePath;
    double runSeconds{}, started{};
    double initialScale{};
    bool fitMap{}, failed{};
    bool showHud{true};
    xx::BMText hudText;
    xx::Shader_QuadData hudBg{};
    std::string hudLastStr;

    Terrain world;
    View view;
    double camX{}, camY{}, scale{8.0};
    int brushLevel{3}; // 0 = single point, 1..8 = screen-adaptive circular brush
    bool leftDown{}, rightDown{}, middleDown{}, panning{};
    xx::XY previousMouse{};
    std::optional<std::pair<double, double>> lastDigPos;
    bool showBrush{};
    xx::XY brushCenter{};
    float brushScreenRadius{}, brushInner{};

    void Init() override;
    void GfxInit() override;
    void Update() override;
    void Draw() override;
    void OnResize(bool) override;
    void OnMouseDown(int button, int mods) override;
    void OnMouseUp(int button) override;
    void OnMouseCancel() override;
    void OnMouseWheel(double x, double y) override;

private:
    double BrushWorldRadius() const;
    double FitScale() const;
    void ClampCamera();
    void ZoomTo(double targetScale, xx::XY anchor);
    void Home();
    void FitWholeMap();
    void SetScalePreset(int slot); // 1: maxScale, 5: fitScale, 2..4: log-interpolated (cursor-anchored)
    void UpdateCursor();
    void PrepareFrame();
    std::pair<double, double> ScreenToWorld(xx::XY p) const;
};

} // namespace terraex2
