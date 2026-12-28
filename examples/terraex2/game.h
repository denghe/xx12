#pragma once
#include "view.h"
#include "xx_bmtext.h"
#include "xx_gamebase.h"
#include "xx_ui_checkbox.h"
#include "xx_ui_label.h"
#include "xx_ui_slider.h"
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
    double initialShipScale{1.0};
    bool initialLighting{true};
    bool initialWeathering{true};
    int initialLightRange{20};
    bool demoMode{};
    bool showOverlay{};
    bool fitMap{}, failed{};
    bool showHud{true};
    xx::BMText hudText;
    xx::Shader_QuadData hudBg{};
    std::string hudLastStr;

    xx::Shared<xx::Node> ui;
    xx::Weak<xx::MouseEventHandlerNode> uiPanel;
    xx::Weak<xx::CheckBox> lightCheck;
    xx::Weak<xx::Label> lightStateLabel;
    xx::Weak<xx::CheckBox> weatherCheck;
    xx::Weak<xx::Label> weatherStateLabel;
    xx::Weak<xx::CheckBox> overlayCheck;
    xx::Weak<xx::Label> overlayStateLabel;
    xx::Weak<xx::Label> lightRangeLabel;
    xx::Weak<xx::Slider> lightRangeSlider;
    xx::Weak<xx::Label> shipSizeLabel;
    xx::Weak<xx::Slider> shipSizeSlider;

    Terrain world;
    Ship ship;
    SimulationClock simClock;
    View view;
    double camX{}, camY{}, scale{8.0};
    Vec2d camOffset{};
    bool followShip{true};
    double lastFrameTime{};
    double smoothFps{60.0};
    double smoothSimMs{};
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
    void OnExit() override;
    void OnMouseDown(int button, int mods) override;
    void OnMouseUp(int button) override;
    void OnMouseCancel() override;
    void OnMouseWheel(double x, double y) override;

private:
    double BrushWorldRadius() const;
    double FitScale() const;
    bool PointerOverUI() const;
    void InitLightUI();
    void SyncLightLabels();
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
