#pragma once
#include "camera_shake.h"
#include "settings.h"
#include "view.h"
#include "xx_bmtext.h"
#include "xx_gamebase.h"
#include "xx_ui_checkbox.h"
#include "xx_ui_dropdownlist.h"
#include "xx_ui_label.h"
#include "xx_ui_labelbutton.h"
#include "xx_ui_slider.h"
#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace terraex2 {

struct Game final : xx::GameBase {
    static constexpr double minScale = 3.5e-7;
    static constexpr double maxScale = 256.0;

    std::filesystem::path capturePath;
    std::filesystem::path configPath;
    bool noLoadConfig{};
    bool noSaveConfig{};
    bool saveConfigOnStart{};
    double runSeconds{}, started{};
    double initialScale{};
    std::optional<double> rockPreviewOffsetX;
    std::optional<double> rockPreviewOffsetY;
    std::optional<double> cliShipScale;
    std::optional<double> cliShipSpeed;
    std::optional<Ship::VfxStyle> cliVfxStyle;
    std::optional<Ship::ParticleMode> cliParticleMode;
    std::optional<bool> cliLighting;
    std::optional<bool> cliWeathering;
    std::optional<int> cliLightRange;
    std::optional<bool> cliShowOverlay;
    std::optional<bool> cliOpenVfxPanel;
    bool demoMode{};
    bool shakeTest{};
    bool rockPreview{};
    bool openVfxMenuOnStart{};
    bool showOverlay{};
    bool cameraStabilize{true};
    bool screenShake{true};
    double screenShakeSpeed{CameraShake::DefaultSpeedPxPerSecond};
    double screenShakeDuration{0.25};
    bool vfxPanelOpen{};
    bool fitMap{}, failed{};
    bool showHud{true};
    bool settingsDirty{};
    bool syncingUi{};
    std::string vfxStatusStr;
    xx::BMText hudText;
    xx::Shader_QuadData hudBg{};
    std::string hudLastStr;

    xx::Shared<xx::Node> ui;
    xx::Weak<xx::MouseEventHandlerNode> uiPanel;
    xx::Weak<xx::CheckBox> lightCheck;
    xx::Weak<xx::Label> lightStateLabel;
    xx::Weak<xx::CheckBox> weatherCheck;
    xx::Weak<xx::Label> weatherStateLabel;
    xx::Weak<xx::CheckBox> skyNebulaCheck;
    xx::Weak<xx::Label> skyNebulaStateLabel;
    xx::Weak<xx::CheckBox> skyFarCheck;
    xx::Weak<xx::Label> skyFarStateLabel;
    xx::Weak<xx::CheckBox> skyNearCheck;
    xx::Weak<xx::Label> skyNearStateLabel;
    xx::Weak<xx::CheckBox> skyLegacyCheck;
    xx::Weak<xx::Label> skyLegacyStateLabel;
    xx::Weak<xx::CheckBox> overlayCheck;
    xx::Weak<xx::Label> overlayStateLabel;
    xx::Weak<xx::CheckBox> camStableCheck;
    xx::Weak<xx::Label> camStableStateLabel;
    xx::Weak<xx::CheckBox> camShakeCheck;
    xx::Weak<xx::Label> camShakeStateLabel;
    xx::Weak<xx::Label> camShakeSpeedLabel;
    xx::Weak<xx::Slider> camShakeSpeedSlider;
    xx::Weak<xx::Label> camShakeDurationLabel;
    xx::Weak<xx::Slider> camShakeDurationSlider;
    xx::Weak<xx::Label> camShakeRadiusLabel;
    xx::Weak<xx::Slider> camShakeRadiusSlider;
    xx::Weak<xx::Label> lightRangeLabel;
    xx::Weak<xx::Slider> lightRangeSlider;
    xx::Weak<xx::Label> shipSizeLabel;
    xx::Weak<xx::Slider> shipSizeSlider;
    xx::Weak<xx::Label> shipSpeedLabel;
    xx::Weak<xx::Slider> shipSpeedSlider;
    xx::Weak<xx::Label> shipTurnMinLabel;
    xx::Weak<xx::Slider> shipTurnMinSlider;
    xx::Weak<xx::Label> shipTurnMaxLabel;
    xx::Weak<xx::Slider> shipTurnMaxSlider;
    xx::Weak<xx::Label> drillRateLabel;
    xx::Weak<xx::Slider> drillRateSlider;
    xx::Weak<xx::Label> drillStrengthLabel;
    xx::Weak<xx::Slider> drillStrengthSlider;
    xx::Weak<xx::Label> drillRecoilLabel;
    xx::Weak<xx::Slider> drillRecoilSlider;
    xx::Weak<xx::Label> tileHpLabel;
    xx::Weak<xx::Slider> tileHpSlider;
    xx::Weak<xx::Label> crackFadeLabel;
    xx::Weak<xx::Slider> crackFadeSlider;
    xx::Weak<xx::Label> fractureSpeedLabel;
    xx::Weak<xx::Slider> fractureSpeedSlider;
    xx::Weak<xx::Label> fractureShardLabel;
    xx::Weak<xx::Slider> fractureShardSlider;
    xx::Weak<xx::Label> fractureMaxTilesLabel;
    xx::Weak<xx::Slider> fractureMaxTilesSlider;
    xx::Weak<xx::Label> fractureFrontLabel;
    xx::Weak<xx::Slider> fractureFrontSlider;
    xx::Weak<xx::Label> fractureShardLifeLabel;
    xx::Weak<xx::Slider> fractureShardLifeSlider;
    xx::Weak<xx::Label> fractureShardOpacityLabel;
    xx::Weak<xx::Slider> fractureShardOpacitySlider;
    xx::Weak<xx::Label> fractureShardDragLabel;
    xx::Weak<xx::Slider> fractureShardDragSlider;
    xx::Weak<xx::CheckBox> shockRingCheck;
    xx::Weak<xx::Label> shockRingStateLabel;
    xx::Weak<xx::Label> vfxStyleLabel;
    xx::Weak<xx::DropDownList> vfxStyleList;
    xx::Weak<xx::Label> particleModeLabel;
    xx::Weak<xx::DropDownList> particleModeList;
    xx::Weak<xx::LabelButton> vfxPanelToggleBtn;
    xx::Weak<xx::LabelButton> quickSaveBtn;

    // Secondary per-VFX parameter tuning panel (docked left of uiPanel).
    xx::Weak<xx::MouseEventHandlerNode> vfxPanel;
    xx::Weak<xx::Label> vfxPanelTitle;
    xx::Weak<xx::LabelButton> vfxCloseBtn;
    std::array<xx::Weak<xx::Label>, kVfxParamDescs.size()> vfxParamLabels{};
    std::array<xx::Weak<xx::Slider>, kVfxParamDescs.size()> vfxParamSliders{};
    xx::Weak<xx::LabelButton> vfxResetBtn;
    xx::Weak<xx::LabelButton> vfxReloadBtn;
    xx::Weak<xx::Label> vfxStatusLabel;

    Terrain world;
    Ship ship;
    Ship::ParticleMode particleMode{Ship::ParticleMode::GpuQuarterRt};
    uint32_t pendingSimSteps{};
    SimulationClock simClock;
    View view;
    double camX{}, camY{}, scale{8.0};
    double lastViewUiScale{1.0};
    Vec2d camOffset{};
    bool followShip{true};
    bool camStableInit{};
    double prevTargetX{}, prevTargetY{};
    double camVelX{}, camVelY{};
    double camStableVelX{}, camStableVelY{};
    CameraShake cameraShake;
    double lastFrameTime{};
    double lastFrameDt{};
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
    AppSettings SnapshotSettings() const;
    void ApplySettings(AppSettings const& s, bool adjustCamera);
    void MarkSettingsDirty();
    void SyncSaveButtonText();
    bool SaveSettingsNow(bool updateStatus);
    void SetVfxStatus(std::string msg, xx::RGBA8 color);
    void SetVfxPanelOpen(bool open, bool markDirty);
    void SetParticleMode(Ship::ParticleMode mode, bool markDirty);
    void InitLightUI();
    void SyncLightLabels();
    void SyncVfxPanelLayout();
    void SyncVfxParamControls();
    void SyncAllControlsFromState();
    double MinZoom() const;
    double MaxZoom() const;
    void ClampCamera();
    void ResetCameraStabilizer();
    void ZoomTo(double targetScale, xx::XY anchor);
    void Home();
    void FitWholeMap();
    void SetScalePreset(int slot); // 1: maxScale, 5: fitScale, 2..4: log-interpolated (cursor-anchored)
    void UpdateCursor();
    void PrepareFrame();
    std::pair<double, double> ScreenToWorld(xx::XY p) const;
};

} // namespace terraex2
