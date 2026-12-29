#include "game.h"
#include "xx_capture.h"
#include "xx_console.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <format>
#include <string_view>
#include <vector>

namespace terraex2 {
using namespace xx::literals;

namespace {

struct LightPanel final : xx::MouseEventHandlerNode {
    static constexpr uint32_t cTypeId{0x00009011};
    xx::S9 bg;

    LightPanel& Init(int64_t z_, xx::XY pos_, xx::XY anchor_, xx::XY size_, xx::S9Cfg const& cfg) {
        typeId = cTypeId;
        z = z_;
        position = pos_;
        anchor = anchor_;
        size = size_;
        bg.Set(cfg.frame, cfg.center, cfg.textureScale, cfg.color, 1.f);
        bg.anchor = 0;
        FillTrans();
        return *this;
    }

    int32_t OnMouseDown(int32_t) override { return 1; }
    int32_t OnMouseUp(int32_t) override { return 1; }

    void TransUpdate() override {
        MouseEventHandlerNode::TransUpdate();
        bg.SyncNode(worldMinXY, size, worldScale, alpha);
    }

    void Draw() override {
        bg.Draw();
    }
};

xx::Frame MakeCheckBoxIcon(bool checked) {
    constexpr int sz = 24;
    constexpr float radius = 5.f;
    constexpr float border = 1.5f;
    std::vector<xx::RGBA8> px(size_t(sz) * sz);
    float half = sz * 0.5f;
    float innerHalf = half - radius;
    xx::RGBA8 fill = checked ? xx::RGBA8{64, 138, 232, 255} : xx::RGBA8{20, 28, 42, 240};
    xx::RGBA8 stroke = checked ? xx::RGBA8{146, 202, 255, 255} : xx::RGBA8{96, 122, 158, 255};

    auto lerpU8 = [](uint8_t a, uint8_t b, float t) -> uint8_t {
        return uint8_t(std::clamp(a + (b - a) * t + 0.5f, 0.f, 255.f));
    };
    auto distSeg = [](float x, float y, float ax, float ay, float bx, float by) {
        float abx = bx - ax, aby = by - ay;
        float t = std::clamp(((x - ax) * abx + (y - ay) * aby) / (abx * abx + aby * aby), 0.f, 1.f);
        float dx = x - (ax + abx * t), dy = y - (ay + aby * t);
        return std::sqrt(dx * dx + dy * dy);
    };

    for (int y = 0; y < sz; ++y) {
        for (int x = 0; x < sz; ++x) {
            float fx = x + 0.5f, fy = y + 0.5f;
            float qx = std::abs(fx - half) - innerHalf;
            float qy = std::abs(fy - half) - innerHalf;
            float d = std::sqrt(std::max(qx, 0.f) * std::max(qx, 0.f) + std::max(qy, 0.f) * std::max(qy, 0.f))
                + std::min(std::max(qx, qy), 0.f) - radius;
            float outerA = std::clamp(0.5f - d, 0.f, 1.f);
            float borderT = std::clamp(d + border + 0.5f, 0.f, 1.f);
            float r = lerpU8(fill.r, stroke.r, borderT);
            float g = lerpU8(fill.g, stroke.g, borderT);
            float b = lerpU8(fill.b, stroke.b, borderT);
            float a = lerpU8(fill.a, stroke.a, borderT) * outerA;

            if (checked) {
                float d1 = distSeg(fx, fy, 5.8f, 12.2f, 10.2f, 16.8f);
                float d2 = distSeg(fx, fy, 10.2f, 16.8f, 18.4f, 7.6f);
                float mark = std::clamp(1.75f - std::min(d1, d2), 0.f, 1.f);
                r = r + (255.f - r) * mark;
                g = g + (255.f - g) * mark;
                b = b + (255.f - b) * mark;
            }
            float af = a / 255.f;
            px[size_t(y) * sz + x] = {
                uint8_t(std::clamp(r * af + 0.5f, 0.f, 255.f)),
                uint8_t(std::clamp(g * af + 0.5f, 0.f, 255.f)),
                uint8_t(std::clamp(b * af + 0.5f, 0.f, 255.f)),
                uint8_t(std::clamp(a + 0.5f, 0.f, 255.f))
            };
        }
    }
    xx::Frame f;
    f = xx::MakeShared<xx::Texture>(xx::LoadTexture(px.data(), sz, sz, xx::TextureFormat::RGBA8));
    f.tex->SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
    return f;
}

double LightRangeToSlider(int range) {
    return double(range - View::MinLightRange) / double(View::MaxLightRange - View::MinLightRange);
}

int SliderToLightRange(double v) {
    double r = double(View::MinLightRange) + std::clamp(v, 0.0, 1.0) * double(View::MaxLightRange - View::MinLightRange);
    return std::clamp(int(std::lround(r)), View::MinLightRange, View::MaxLightRange);
}

double ShipScaleToSlider(double s) {
    double clamped = std::clamp(s, Ship::MinSizeScale, Ship::MaxSizeScale);
    return std::log(clamped / Ship::MinSizeScale) / std::log(Ship::MaxSizeScale / Ship::MinSizeScale);
}

double SliderToShipScale(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = Ship::MinSizeScale * std::pow(Ship::MaxSizeScale / Ship::MinSizeScale, t);
    if (s < 10.0) s = std::round(s * 10.0) * 0.1;
    else s = std::round(s);
    return std::clamp(s, Ship::MinSizeScale, Ship::MaxSizeScale);
}

double ShipSpeedToSlider(double s) {
    double clamped = std::clamp(s, Ship::MinSpeedScale, Ship::MaxSpeedScale);
    return std::log(clamped / Ship::MinSpeedScale) / std::log(Ship::MaxSpeedScale / Ship::MinSpeedScale);
}

double SliderToShipSpeed(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = Ship::MinSpeedScale * std::pow(Ship::MaxSpeedScale / Ship::MinSpeedScale, t);
    if (s < 2.0) s = std::round(s * 20.0) * 0.05;
    else s = std::round(s * 10.0) * 0.1;
    return std::clamp(s, Ship::MinSpeedScale, Ship::MaxSpeedScale);
}

constexpr double kMaxShakeStrength = 24.0;
constexpr double kMinShakeDuration = 0.05;
constexpr double kMaxShakeDuration = 1.50;

double ShakeStrengthToSlider(double s) {
    return std::clamp(s / kMaxShakeStrength, 0.0, 1.0);
}

double SliderToShakeStrength(double v) {
    return std::clamp(std::round(std::clamp(v, 0.0, 1.0) * kMaxShakeStrength * 2.0) * 0.5, 0.0, kMaxShakeStrength);
}

double ShakeDurationToSlider(double d) {
    return std::clamp((d - kMinShakeDuration) / (kMaxShakeDuration - kMinShakeDuration), 0.0, 1.0);
}

double SliderToShakeDuration(double v) {
    double raw = kMinShakeDuration + std::clamp(v, 0.0, 1.0) * (kMaxShakeDuration - kMinShakeDuration);
    return std::clamp(std::round(raw * 20.0) * 0.05, kMinShakeDuration, kMaxShakeDuration);
}

std::string_view VfxStyleShortName(Ship::VfxStyle style) {
    switch (style) {
    case Ship::VfxStyle::Sandstorm: return "沙暴漫天";
    case Ship::VfxStyle::Molten:    return "熔岩爆裂";
    case Ship::VfxStyle::Crystal:   return "晶石迸溅";
    case Ship::VfxStyle::Classic:   return "经典碎石";
    case Ship::VfxStyle::Minimal:   return "极简轻量";
    default:                        return "沙暴漫天";
    }
}

std::string FormatParamLabel(VfxParamDesc const& d, float value) {
    if (d.isPercent) {
        return std::format("{}: {:.2f} ({:.0f}%)", d.label, value, value * 100.f);
    }
    return std::format("{}: {:.2f}x", d.label, value);
}

std::string FileNameUtf8(std::filesystem::path const& p) {
    auto u8 = p.filename().u8string();
    return std::string(u8.begin(), u8.end());
}

void ApplyRockPreviewCarves(Terrain& world) {
    struct Stroke { double ax, ay, bx, by, radius; };
    // Keep the original connected passages, then apply a deterministic
    // low-resolution clearing mask around the preview camera. The mask only
    // chooses where terrain is removed; bevels, stars and material remain on
    // the normal Terrain/View paths.
    constexpr double centerX = 580.0;
    constexpr double centerY = 0.0;
    constexpr int firstX = -57;
    constexpr int firstY = -32;
    constexpr std::string_view layout[]{
        ".......###################################............................................",
        ".......######################################.........................................",
        ".......######################################.#.......................................",
        ".......###################...##################...#...................................",
        "......###################....###################..#...................................",
        "......################.........###################....................................",
        "......###############............###################....#.............................",
        "......##############.....###.......####################.#...#.........................",
        ".....##############......######......####################...#.........................",
        ".....#############......#########......#####################..........................",
        ".....############.....############.......######################.......................",
        "....############.....###############......#####################...#...................",
        "....###########.....##################......####################..#...................",
        "...###########.....####################.......###################.....................",
        "...##########.....#####################..........#.##############.....................",
        "...#########.....###########################.........############.....................",
        "...########.....##############################........###########.....................",
        "..#######......#################################.......##########.....................",
        "..######......#################....################......########.....................",
        "..#####......#################.......##############......########.#...................",
        ".######.....################...........#############.#....#######.#...................",
        "#####......################.....##.....#############.#....#######.....................",
        "#.##.....#################.....###......###########......########.....................",
        "........#################.....######....##########.......########...#.................",
        "......##################.....########...########.......##########...#.................",
        "....###################.....#########.....##.#.......############....................",
        "######################.....###########.............###############....................",
        "#####################.....#############.........###################...................",
        "###################......##############......######################...................",
        "##################......#################...###########...#########...................",
        "#################......################################...#########...................",
        "#################.....#############################.....###########.#.................",
        "################.....##########################.........#.#########.#.................",
        "###############.....###################..##.............###########...................",
        "#...##########.....####################.............##############....................",
        "#.#.#########.....############..................###################...................",
        "..##########.....############...............#####################.#...................",
        "...########.....############............#########################.....................",
        "#..########....###########.....####..##########################.#.....................",
        "#..######.....###########.....################################..#.....................",
        "...#######....##########.....################################.........................",
        "#.########....#########.....##############################............................",
        "##########.................##############################.............................",
        "############.............##########################..##...#...........................",
        "#############...........######################....#.......#...........................",
        "#############....#..#####################..#..........................................",
        "#######################################.#.......#...#................................",
        "##################################.###..#...#...#.....................................",
        "#################################...#.......#.........................................",
        "#################################.....................................................",
        "#################################.....................................................",
        "###############################...#...................................................",
        ".########################.#.......#...................................................",
        "....#################.................................................................",
        "....##################..#.............................................................",
        "......#################.#...#.........................................................",
        "........################....#.........................................................",
        ".........#.###############............................................................",
        "............###############...#.......................................................",
    };
    std::vector<Stroke> clearing;
    for (int row = 0; row < int(sizeof(layout) / sizeof(layout[0])); ++row) {
        auto line = layout[row];
        int x = 0;
        while (x < int(line.size())) {
            while (x < int(line.size()) && line[size_t(x)] == '#') ++x;
            if (x >= int(line.size())) break;
            int begin = x++;
            while (x < int(line.size()) && line[size_t(x)] == '.') ++x;
            int end = x - 1;
            clearing.push_back({
                double(firstX + begin) + 0.5 + centerX,
                double(firstY + row) + 0.5 + centerY,
                double(firstX + end) + 0.5 + centerX,
                double(firstY + row) + 0.5 + centerY,
                0.85
            });
        }
    }
    for (auto const& s : clearing) {
        world.EraseStroke(world.homeX + s.ax, world.homeY + s.ay,
                          world.homeX + s.bx, world.homeY + s.by, s.radius);
    }
}

} // namespace

void Game::Init() {
    title = rockPreview
        ? "TerraEx2 Rock Preview"
        : "TerraEx2 (1073741824x1073741824 星空)  |  WASD/方向键/左键驾驶  空格钻进  Shift+左键笔刷  右键拖动  滚轮缩放  1-5 档位  V 切特效  P 参数面板  L 光照  E 风化  C 轮廓  R 重置  Home 聚焦  F 全图  H 界面";
    auto monitor = xx::SystemWindow::PrimaryMonitorSize();
    int w = std::min(1600, std::max(960, monitor.width - 128));
    int h = std::min(960, std::max(600, monitor.height - 160));
    designSize = {float(w), float(h)};
    windowSize = capturePath.empty() ? designSize : xx::XY{1920.f, 1080.f};
    minSize = {720, 480};
    clearColor = 0x040710_rgb;
    outputConfig.vsync = false;
    outputConfig.mode = capturePath.empty() ? xx::DX12OutputMode::Auto : xx::DX12OutputMode::SDR;
    autoLoadSysFont = false;
}

void Game::ClampCamera() {
    scale = std::clamp(scale, minScale, maxScale);
    camX = std::clamp(camX, 0.0, double(Terrain::MapSize));
    camY = std::clamp(camY, 0.0, double(Terrain::MapSize));
}

void Game::ResetCameraStabilizer() {
    camStableInit = false;
    prevTargetX = camX;
    prevTargetY = camY;
    camVelX = camVelY = 0.0;
    camStableVelX = camStableVelY = 0.0;
}

void Game::ZoomTo(double targetScale, xx::XY anchor) {
    auto [wx, wy] = ScreenToWorld(anchor);
    scale = std::clamp(targetScale, minScale, maxScale);
    camX = wx - (double(anchor.x) - double(windowSize.x) * 0.5) / scale;
    camY = wy - (double(anchor.y) - double(windowSize.y) * 0.5) / scale;
    lastDigPos.reset();
    ClampCamera();
    if (followShip) {
        camOffset = {camX - ship.pose.position.x, camY - ship.pose.position.y};
        prevTargetX = camX;
        prevTargetY = camY;
    }
}

void Game::Home() {
    followShip = true;
    camOffset = {};
    camX = ship.pose.position.x;
    camY = ship.pose.position.y;
    scale = std::clamp(double(windowSize.y) / (ship.LengthCells() * 12.0), minScale, maxScale);
    lastDigPos.reset();
    ClampCamera();
    ResetCameraStabilizer();
}

double Game::FitScale() const {
    double margin = std::max(32.0, std::min(double(windowSize.x), double(windowSize.y)) * 0.06);
    return std::clamp((std::min(double(windowSize.x), double(windowSize.y)) - margin) / double(Terrain::MapSize), minScale, maxScale);
}

void Game::FitWholeMap() {
    followShip = false;
    camX = double(Terrain::MapSize) * 0.5;
    camY = double(Terrain::MapSize) * 0.5;
    scale = FitScale();
    lastDigPos.reset();
    ClampCamera();
    ResetCameraStabilizer();
}

void Game::SetScalePreset(int slot) {
    double t = std::clamp(double(slot - 1) / 4.0, 0.0, 1.0);
    double fit = FitScale();
    double targetScale = (slot <= 1) ? maxScale : (slot >= 5 ? fit : maxScale * std::pow(fit / maxScale, t));
    xx::XY anchor = mousePos.IsOutOfEdge(windowSize) ? windowSize * 0.5f : mousePos;
    ZoomTo(targetScale, anchor);
}

std::pair<double, double> Game::ScreenToWorld(xx::XY p) const {
    return {
        camX + (double(p.x) - double(windowSize.x) * 0.5) / scale,
        camY + (double(p.y) - double(windowSize.y) * 0.5) / scale
    };
}

double Game::BrushWorldRadius() const {
    if (brushLevel == 0) return std::max(0.5, 0.5 / std::min(scale, 1.0));
    double px = 12.0 * std::pow(1.45, double(brushLevel - 1));
    return std::max(0.5, px / scale);
}

bool Game::PointerOverUI() const {
    auto vfx = vfxStyleList.Lock();
    if (vfx && vfx->IsOpen()) return true;
    auto pm = particleModeList.Lock();
    if (pm && pm->IsOpen()) return true;
    auto panel = uiPanel.Lock();
    if (panel && panel->IsShown() && panel->PosInArea(mousePos)) return true;
    auto vp = vfxPanel.Lock();
    if (vp && vp->IsShown() && vp->PosInArea(mousePos)) return true;
    return false;
}

AppSettings Game::SnapshotSettings() const {
    AppSettings s{};
    s.lighting = view.lightingEnabled;
    s.lightRange = view.lightRange;
    s.weathering = view.weatheringEnabled;
    s.showOverlay = showOverlay;
    s.cameraStabilize = cameraStabilize;
    s.screenShake = screenShake;
    s.screenShakeStrength = screenShakeStrength;
    s.screenShakeDuration = screenShakeDuration;
    s.shipScale = ship.sizeScale;
    s.shipSpeed = ship.speedScale;
    s.vfxStyle = ship.vfxStyle;
    s.particleMode = particleMode;
    s.vfxPanelOpen = vfxPanelOpen;
    s.vfxParams = ship.vfxParams;
    s.Clamp();
    return s;
}

void Game::ApplySettings(AppSettings const& s, bool adjustCamera) {
    AppSettings clean = s;
    clean.Clamp();
    view.SetLighting(clean.lighting, clean.lightRange);
    view.SetWeathering(clean.weathering);
    showOverlay = clean.showOverlay;
    cameraStabilize = clean.cameraStabilize;
    screenShake = clean.screenShake;
    screenShakeStrength = clean.screenShakeStrength;
    screenShakeDuration = clean.screenShakeDuration;
    camShakeTrauma = 0.f;
    ResetCameraStabilizer();
    double oldScale = ship.sizeScale;
    if (adjustCamera) {
        ship.SetSizeScale(world, clean.shipScale);
        if (followShip && std::abs(ship.sizeScale - oldScale) > 1e-6) {
            scale = std::clamp(scale * (oldScale / ship.sizeScale), minScale, maxScale);
            camOffset *= (ship.sizeScale / oldScale);
            ClampCamera();
        }
    } else {
        ship.sizeScale = clean.shipScale;
    }
    ship.SetSpeedScale(clean.shipSpeed);
    ship.vfxParams = clean.vfxParams;
    if (adjustCamera) ship.SetVfxStyle(clean.vfxStyle);
    else ship.vfxStyle = clean.vfxStyle;
    particleMode = clean.particleMode;
    ship.SetUseGpuParticles(particleMode == Ship::ParticleMode::GpuQuarterRt);
    vfxPanelOpen = clean.vfxPanelOpen;
}

void Game::SetVfxStatus(std::string msg, xx::RGBA8 color) {
    vfxStatusStr = std::move(msg);
    if (auto l = vfxStatusLabel.Lock()) {
        l->SetText(vfxStatusStr);
        l->SetColor(color);
    }
}

void Game::SyncSaveButtonText() {
    if (auto btn = quickSaveBtn.Lock()) {
        btn->SetTextFTR(settingsDirty ? "存盘 *" : "存盘");
    }
}

void Game::MarkSettingsDirty() {
    if (syncingUi) return;
    settingsDirty = true;
    SyncSaveButtonText();
    SetVfxStatus("有未保存修改 (点击存盘保存)", {246, 214, 138, 255});
}

bool Game::SaveSettingsNow(bool updateStatus) {
    if (noSaveConfig || configPath.empty()) {
        settingsDirty = false;
        SyncSaveButtonText();
        return false;
    }
    bool ok = SnapshotSettings().Save(configPath);
    if (ok) {
        settingsDirty = false;
        SyncSaveButtonText();
        if (updateStatus) {
            SetVfxStatus(std::format("已存盘: {}", FileNameUtf8(configPath)), {146, 232, 186, 255});
        }
    } else if (updateStatus) {
        SetVfxStatus("存盘失败!", {255, 138, 132, 255});
    }
    return ok;
}

void Game::SetVfxPanelOpen(bool open, bool markDirty) {
    vfxPanelOpen = open;
    if (auto vp = vfxPanel.Lock()) {
        vp->SetVisibleRecursive(showHud && vfxPanelOpen);
    }
    if (auto btn = vfxPanelToggleBtn.Lock()) {
        btn->SetTextFTR(vfxPanelOpen ? "收起参数 >>" : "参数调节 <<");
    }
    if (markDirty) MarkSettingsDirty();
}

void Game::SetParticleMode(Ship::ParticleMode mode, bool markDirty) {
    if (uint8_t(mode) >= uint8_t(Ship::ParticleMode::Count)) mode = Ship::ParticleMode::GpuQuarterRt;
    if (particleMode == mode) return;
    particleMode = mode;
    ship.SetUseGpuParticles(mode == Ship::ParticleMode::GpuQuarterRt);
    if (auto dd = particleModeList.Lock()) {
        if (dd->selectedIndex != int32_t(mode)) dd->SetSelectedIndex(int32_t(mode));
    }
    if (markDirty) MarkSettingsDirty();
}

void Game::SyncVfxParamControls() {
    bool prevSync = syncingUi;
    syncingUi = true;
    auto const& vp = ship.ActiveVfxParams();
    if (auto t = vfxPanelTitle.Lock()) {
        t->SetText(std::format("参数调节 - {}", VfxStyleShortName(ship.vfxStyle)));
    }
    for (size_t i = 0; i < kVfxParamDescs.size(); ++i) {
        auto const& d = kVfxParamDescs[i];
        float val = d.constAccessor(vp);
        if (auto lbl = vfxParamLabels[i].Lock()) {
            lbl->SetText(FormatParamLabel(d, val));
        }
        if (auto sl = vfxParamSliders[i].Lock()) {
            sl->SetValue(d.ToSlider(val));
            sl->FillTrans();
        }
    }
    syncingUi = prevSync;
}

void Game::SyncAllControlsFromState() {
    bool prevSync = syncingUi;
    syncingUi = true;
    if (auto cb = lightCheck.Lock()) {
        cb->SetValue(view.lightingEnabled);
        cb->FillTransRecursive();
    }
    if (auto cb = weatherCheck.Lock()) {
        cb->SetValue(view.weatheringEnabled);
        cb->FillTransRecursive();
    }
    if (auto cb = overlayCheck.Lock()) {
        cb->SetValue(showOverlay);
        cb->FillTransRecursive();
    }
    if (auto cb = camStableCheck.Lock()) {
        cb->SetValue(cameraStabilize);
        cb->FillTransRecursive();
    }
    if (auto cb = camShakeCheck.Lock()) {
        cb->SetValue(screenShake);
        cb->FillTransRecursive();
    }
    if (auto sl = camShakeStrengthSlider.Lock()) {
        sl->SetValue(ShakeStrengthToSlider(screenShakeStrength));
        sl->FillTrans();
    }
    if (auto sl = camShakeDurationSlider.Lock()) {
        sl->SetValue(ShakeDurationToSlider(screenShakeDuration));
        sl->FillTrans();
    }
    if (auto sl = lightRangeSlider.Lock()) {
        sl->SetValue(LightRangeToSlider(view.lightRange));
        sl->FillTrans();
    }
    if (auto sl = shipSizeSlider.Lock()) {
        sl->SetValue(ShipScaleToSlider(ship.sizeScale));
        sl->FillTrans();
    }
    if (auto sl = shipSpeedSlider.Lock()) {
        sl->SetValue(ShipSpeedToSlider(ship.speedScale));
        sl->FillTrans();
    }
    if (auto dd = vfxStyleList.Lock()) {
        dd->SetSelectedIndex(int32_t(ship.vfxStyle));
    }
    if (auto dd = particleModeList.Lock()) {
        dd->SetSelectedIndex(int32_t(particleMode));
    }
    SyncLightLabels();
    SyncVfxParamControls();
    SetVfxPanelOpen(vfxPanelOpen, false);
    syncingUi = prevSync;
}

void Game::SyncLightLabels() {
    if (auto l = lightStateLabel.Lock()) {
        l->SetText(view.lightingEnabled ? "光照效果: 开" : "光照效果: 关");
        l->SetColor(view.lightingEnabled ? xx::RGBA8{230, 240, 255, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = weatherStateLabel.Lock()) {
        l->SetText(view.weatheringEnabled ? "岩石风化: 开" : "岩石风化: 关");
        l->SetColor(view.weatheringEnabled ? xx::RGBA8{230, 240, 255, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = overlayStateLabel.Lock()) {
        l->SetText(showOverlay ? "物理碰撞环: 开" : "物理碰撞环: 关");
        l->SetColor(showOverlay ? xx::RGBA8{230, 240, 255, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = camStableStateLabel.Lock()) {
        l->SetText(cameraStabilize ? "屏幕防抖: 开" : "屏幕防抖: 关");
        l->SetColor(cameraStabilize ? xx::RGBA8{158, 232, 204, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = camShakeStateLabel.Lock()) {
        l->SetText(screenShake ? "镜头震动: 开" : "镜头震动: 关");
        l->SetColor(screenShake ? xx::RGBA8{255, 198, 134, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = camShakeStrengthLabel.Lock()) {
        l->SetText(std::format("震动强度: {:.1f} px", screenShakeStrength));
        l->SetColor(screenShake ? xx::RGBA8{248, 178, 128, 255} : xx::RGBA8{120, 134, 156, 255});
    }
    if (auto s = camShakeStrengthSlider.Lock()) {
        s->enabled = screenShake;
        s->FillTrans();
    }
    if (auto l = camShakeDurationLabel.Lock()) {
        l->SetText(std::format("震动时长: {:.2f} 秒", screenShakeDuration));
        l->SetColor(screenShake ? xx::RGBA8{248, 178, 128, 255} : xx::RGBA8{120, 134, 156, 255});
    }
    if (auto s = camShakeDurationSlider.Lock()) {
        s->enabled = screenShake;
        s->FillTrans();
    }
    if (auto l = lightRangeLabel.Lock()) {
        l->SetText(std::format("光照距离: {} 格", view.lightRange));
        l->SetColor(view.lightingEnabled ? xx::RGBA8{182, 206, 236, 255} : xx::RGBA8{120, 134, 156, 255});
    }
    if (auto s = lightRangeSlider.Lock()) {
        s->enabled = view.lightingEnabled;
        s->FillTrans();
    }
    if (auto l = shipSizeLabel.Lock()) {
        int w = int(std::lround(ship.WidthCells()));
        int len = int(std::lround(ship.LengthCells()));
        if (ship.sizeScale < 10.0)
            l->SetText(std::format("飞船尺寸: {}x{} 格 ({:.1f}x)", w, len, ship.sizeScale));
        else
            l->SetText(std::format("飞船尺寸: {}x{} 格 ({:.0f}x)", w, len, ship.sizeScale));
    }
    if (auto l = shipSpeedLabel.Lock()) {
        double maxCellsPerSec = Ship::BaseMaxForwardSpeed * ship.sizeScale * ship.speedScale;
        l->SetText(std::format("飞船移速: {:.2f}x ({:.0f} 格/秒)", ship.speedScale, maxCellsPerSec));
    }
    if (auto l = vfxStyleLabel.Lock()) {
        l->SetText("碎裂特效:");
    }
    if (auto l = particleModeLabel.Lock()) {
        l->SetText("粒子渲染 (G切换):");
    }
}

void Game::InitLightUI() {
#ifdef _WIN32
    constexpr std::u32string_view kUiChars =
        U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:.,()/-+=%_<>!* ，"
        U"光照效果距离开关格岩石风化飞船尺寸物理碰撞环移速秒碎裂特效沙暴漫天浓雾熔爆火花余烬晶迸溅青蓝屑经典均衡极简轻量低销"
        U"展开参数收起存盘已调节密度持续时间范围透明前景强震屏冲击保重置当前新读档默认载入修改自动中失败未找到文件并从恢复有点"
        U"粒子渲染模拟瓦片早退直画原版基准切换幕防抖镜头长";
    xx::Shared<xx::BMFont> uiFont;
    uiFont.Emplace()->FillSystemFont(32, kUiChars, L"Microsoft YaHei");
#else
    auto uiFont = uiDefaults.font;
#endif
    auto trackBg = xx::MakeRoundedS9(24, 5.f, 1.f, {16, 22, 34, 245}, {68, 88, 118, 255});
    auto panelBg = xx::MakeRoundedS9(32, 8.f, 1.f, {10, 15, 26, 212}, {74, 98, 132, 224});
    auto subPanelBg = xx::MakeRoundedS9(32, 8.f, 1.f, {10, 15, 26, 224}, {96, 128, 172, 234});
    auto bar = xx::MakeRoundedS9(16, 3.f, 0.f, {92, 166, 255, 255}, {92, 166, 255, 255});
    auto fogBar = xx::MakeRoundedS9(16, 3.f, 0.f, {236, 184, 96, 255}, {236, 184, 96, 255});
    auto sparkBar = xx::MakeRoundedS9(16, 3.f, 0.f, {248, 132, 88, 255}, {248, 132, 88, 255});
    auto thumb = xx::MakeRoundedS9(24, 7.f, 1.f, {226, 238, 255, 255}, {114, 154, 204, 255});
    auto ddBg = xx::MakeRoundedS9(24, 5.f, 1.f, {15, 24, 38, 245}, {76, 102, 138, 255});
    auto ddPopupBg = xx::MakeRoundedS9(24, 6.f, 1.f, {11, 18, 30, 248}, {86, 116, 156, 255});
    auto btnBg = xx::MakeRoundedS9(24, 5.f, 1.f, {22, 34, 54, 242}, {88, 124, 172, 255});
    auto accentBtnBg = xx::MakeRoundedS9(24, 5.f, 1.f, {30, 62, 102, 246}, {118, 176, 244, 255});
    auto cb0 = MakeCheckBoxIcon(false);
    auto cb1 = MakeCheckBoxIcon(true);

    uiDefaults.font = uiFont;
    uiDefaults.checkBox.icon0 = cb0;
    uiDefaults.checkBox.icon1 = cb1;
    uiDefaults.checkBox.colorMult = 1.f;
    uiDefaults.checkBox.onStateChanged = [](xx::CheckBox& c, xx::UIState s) {
        c.SetColorMult(s == xx::UIState::Disabled ? 0.5f : s == xx::UIState::Highlight ? 1.2f : 1.f);
    };
    uiDefaults.slider.background = trackBg;
    uiDefaults.slider.bar = bar;
    uiDefaults.slider.block = thumb;
    uiDefaults.slider.paddings = xx::Paddings{3, 10, 3, 10};
    uiDefaults.slider.colorMult = 1.f;
    uiDefaults.slider.onStateChanged = [](xx::Slider& c, xx::UIState s) {
        c.SetColorMult(s == xx::UIState::Disabled ? 0.5f : s == xx::UIState::Highlight ? 1.2f : 1.f);
    };
    uiDefaults.dropDownList.background = ddBg;
    uiDefaults.dropDownList.popup = ddPopupBg;
    uiDefaults.dropDownList.paddings = xx::Paddings{5, 10, 5, 10};
    uiDefaults.dropDownList.font = uiFont;
    uiDefaults.dropDownList.textColor = {224, 240, 255, 255};
    uiDefaults.dropDownList.icon = xx::MakeChevronDownFrame();
    uiDefaults.dropDownList.colorMult = 1.f;
    uiDefaults.dropDownList.onStateChanged = [](xx::DropDownList& list, xx::UIState s) {
        list.SetColorMult(s == xx::UIState::Disabled ? 0.5f : s == xx::UIState::Highlight ? 1.25f : 1.f);
    };
    uiDefaults.dropDownListItem.paddings = xx::Paddings{6, 10, 6, 10};
    uiDefaults.dropDownListItem.font = uiFont;
    uiDefaults.dropDownListItem.icon = whiteTex;
    uiDefaults.dropDownListItem.textColor = {220, 236, 255, 255};
    uiDefaults.dropDownListItem.markerColor = {0, 0, 0, 0};
    uiDefaults.dropDownListItem.selectedMarkerColor = {255, 196, 98, 255};
    uiDefaults.dropDownListItem.colorMult = 1.f;
    uiDefaults.dropDownListItem.hoverBackgroundBrightness = 0.14f;
    uiDefaults.labelButton.background = btnBg;
    uiDefaults.labelButton.paddings = xx::Paddings{4, 10, 4, 10};
    uiDefaults.labelButton.font = uiFont;
    uiDefaults.labelButton.textColor = {226, 240, 255, 255};
    uiDefaults.labelButton.colorMult = 1.f;
    uiDefaults.labelButton.onStateChanged = [](xx::LabelButton& b, xx::UIState s) {
        b.SetColorMult(s == xx::UIState::Disabled ? 0.5f : s == xx::UIState::Highlight ? 1.25f : 1.f);
    };

    auto accentBtnCfg = uiDefaults.labelButton;
    accentBtnCfg.background = accentBtnBg;
    accentBtnCfg.textColor = {244, 250, 255, 255};

    ui.Emplace()->InitRoot();
    auto panel = ui->Make<LightPanel>();
    panel->screenAnchor = xx::ScreenAnchor::TopRight;
    panel->Init(10, {-16.f, 16.f}, {1.f, 0.f}, {284.f, 656.f}, panelBg);
    uiPanel = panel;

    auto cb = panel->Make<xx::CheckBox>();
    cb->Init(12, {14.f, 14.f}, {0.f, 0.f}, {24.f, 24.f}, view.lightingEnabled);
    cb->onValueChanged = [this](bool on) {
        view.SetLighting(on, view.lightRange);
        SyncLightLabels();
        MarkSettingsDirty();
    };
    lightCheck = cb;

    auto stateLbl = panel->Make<xx::Label>();
    stateLbl->Init(11, {48.f, 26.f}, {0.f, 0.5f}, 18.f, {230, 240, 255, 255});
    lightStateLabel = stateLbl;

    auto wcb = panel->Make<xx::CheckBox>();
    wcb->Init(12, {14.f, 48.f}, {0.f, 0.f}, {24.f, 24.f}, view.weatheringEnabled);
    wcb->onValueChanged = [this](bool on) {
        view.SetWeathering(on);
        SyncLightLabels();
        MarkSettingsDirty();
    };
    weatherCheck = wcb;

    auto weatherLbl = panel->Make<xx::Label>();
    weatherLbl->Init(11, {48.f, 60.f}, {0.f, 0.5f}, 18.f, {230, 240, 255, 255});
    weatherStateLabel = weatherLbl;

    auto ocb = panel->Make<xx::CheckBox>();
    ocb->Init(12, {14.f, 82.f}, {0.f, 0.f}, {24.f, 24.f}, showOverlay);
    ocb->onValueChanged = [this](bool on) {
        showOverlay = on;
        SyncLightLabels();
        MarkSettingsDirty();
    };
    overlayCheck = ocb;

    auto overlayLbl = panel->Make<xx::Label>();
    overlayLbl->Init(11, {48.f, 94.f}, {0.f, 0.5f}, 18.f, {230, 240, 255, 255});
    overlayStateLabel = overlayLbl;

    auto scb = panel->Make<xx::CheckBox>();
    scb->Init(12, {14.f, 116.f}, {0.f, 0.f}, {24.f, 24.f}, cameraStabilize);
    scb->onValueChanged = [this](bool on) {
        cameraStabilize = on;
        ResetCameraStabilizer();
        SyncLightLabels();
        MarkSettingsDirty();
    };
    camStableCheck = scb;

    auto stableLbl = panel->Make<xx::Label>();
    stableLbl->Init(11, {48.f, 128.f}, {0.f, 0.5f}, 18.f, {230, 240, 255, 255});
    camStableStateLabel = stableLbl;

    auto shcb = panel->Make<xx::CheckBox>();
    shcb->Init(12, {14.f, 150.f}, {0.f, 0.f}, {24.f, 24.f}, screenShake);
    shcb->onValueChanged = [this](bool on) {
        screenShake = on;
        if (!on) camShakeTrauma = 0.f;
        SyncLightLabels();
        MarkSettingsDirty();
    };
    camShakeCheck = shcb;

    auto shakeLbl = panel->Make<xx::Label>();
    shakeLbl->Init(11, {48.f, 162.f}, {0.f, 0.5f}, 18.f, {230, 240, 255, 255});
    camShakeStateLabel = shakeLbl;

    auto shakeSliderCfg = uiDefaults.slider;
    shakeSliderCfg.bar = sparkBar;

    auto shStrLbl = panel->Make<xx::Label>();
    shStrLbl->Init(11, {14.f, 192.f}, {0.f, 0.5f}, 16.f, {248, 178, 128, 255});
    camShakeStrengthLabel = shStrLbl;

    auto shStrSl = panel->Make<xx::Slider>();
    shStrSl->Init(12, {14.f, 208.f}, {0.f, 0.f}, {256.f, 28.f}, ShakeStrengthToSlider(screenShakeStrength), shakeSliderCfg);
    shStrSl->insetLeft = shStrSl->insetRight = 10.f;
    shStrSl->FillTrans();
    shStrSl->callbackWhenBlockMoving = true;
    shStrSl->onChanged = [this](double v) {
        double next = SliderToShakeStrength(v);
        if (std::abs(next - screenShakeStrength) > 1e-6) {
            screenShakeStrength = next;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    camShakeStrengthSlider = shStrSl;

    auto shDurLbl = panel->Make<xx::Label>();
    shDurLbl->Init(11, {14.f, 250.f}, {0.f, 0.5f}, 16.f, {248, 178, 128, 255});
    camShakeDurationLabel = shDurLbl;

    auto shDurSl = panel->Make<xx::Slider>();
    shDurSl->Init(12, {14.f, 266.f}, {0.f, 0.f}, {256.f, 28.f}, ShakeDurationToSlider(screenShakeDuration), shakeSliderCfg);
    shDurSl->insetLeft = shDurSl->insetRight = 10.f;
    shDurSl->FillTrans();
    shDurSl->callbackWhenBlockMoving = true;
    shDurSl->onChanged = [this](double v) {
        double next = SliderToShakeDuration(v);
        if (std::abs(next - screenShakeDuration) > 1e-6) {
            screenShakeDuration = next;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    camShakeDurationSlider = shDurSl;

    auto rangeLbl = panel->Make<xx::Label>();
    rangeLbl->Init(11, {14.f, 308.f}, {0.f, 0.5f}, 16.f, {182, 206, 236, 255});
    lightRangeLabel = rangeLbl;

    auto slider = panel->Make<xx::Slider>();
    slider->Init(12, {14.f, 324.f}, {0.f, 0.f}, {256.f, 28.f}, LightRangeToSlider(view.lightRange));
    slider->insetLeft = slider->insetRight = 10.f;
    slider->FillTrans();
    slider->callbackWhenBlockMoving = true;
    slider->onChanged = [this](double v) {
        int range = SliderToLightRange(v);
        if (range != view.lightRange) {
            view.SetLighting(view.lightingEnabled, range);
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    lightRangeSlider = slider;

    auto shipLbl = panel->Make<xx::Label>();
    shipLbl->Init(11, {14.f, 366.f}, {0.f, 0.5f}, 16.f, {250, 214, 152, 255});
    shipSizeLabel = shipLbl;

    auto shipSl = panel->Make<xx::Slider>();
    shipSl->Init(12, {14.f, 382.f}, {0.f, 0.f}, {256.f, 28.f}, ShipScaleToSlider(ship.sizeScale));
    shipSl->insetLeft = shipSl->insetRight = 10.f;
    shipSl->FillTrans();
    shipSl->callbackWhenBlockMoving = true;
    shipSl->onChanged = [this](double v) {
        double nextScale = SliderToShipScale(v);
        if (std::abs(nextScale - ship.sizeScale) > 1e-6) {
            double oldScale = ship.sizeScale;
            ship.SetSizeScale(world, nextScale);
            if (followShip) {
                scale = std::clamp(scale * (oldScale / ship.sizeScale), minScale, maxScale);
                camOffset *= (ship.sizeScale / oldScale);
                ClampCamera();
                ResetCameraStabilizer();
            }
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    shipSizeSlider = shipSl;

    auto spdLbl = panel->Make<xx::Label>();
    spdLbl->Init(11, {14.f, 424.f}, {0.f, 0.5f}, 16.f, {158, 232, 204, 255});
    shipSpeedLabel = spdLbl;

    auto spdSl = panel->Make<xx::Slider>();
    spdSl->Init(12, {14.f, 440.f}, {0.f, 0.f}, {256.f, 28.f}, ShipSpeedToSlider(ship.speedScale));
    spdSl->insetLeft = spdSl->insetRight = 10.f;
    spdSl->FillTrans();
    spdSl->callbackWhenBlockMoving = true;
    spdSl->onChanged = [this](double v) {
        double nextSpd = SliderToShipSpeed(v);
        if (std::abs(nextSpd - ship.speedScale) > 1e-6) {
            ship.SetSpeedScale(nextSpd);
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    shipSpeedSlider = spdSl;

    auto vfxLbl = panel->Make<xx::Label>();
    vfxLbl->Init(11, {14.f, 482.f}, {0.f, 0.5f}, 16.f, {255, 198, 134, 255});
    vfxStyleLabel = vfxLbl;

    auto vfxDd = panel->Make<xx::DropDownList>();
    vfxDd->InitBegin(14, {14.f, 498.f}, {0.f, 0.f}, {256.f, 36.f}, uiDefaults);
    vfxDd->items.Emplace(U"沙暴漫天 (浓雾碎石)");
    vfxDd->items.Emplace(U"熔岩爆裂 (火花余烬)");
    vfxDd->items.Emplace(U"晶石迸溅 (青蓝晶屑)");
    vfxDd->items.Emplace(U"经典碎石 (均衡特效)");
    vfxDd->items.Emplace(U"极简轻量 (低开销)");
    vfxDd->InitEnd(int32_t(ship.vfxStyle));
    vfxDd->onSelectedIndexChanged = [this](int32_t idx) {
        if (idx >= 0 && idx < int32_t(Ship::VfxStyle::Count)) {
            ship.SetVfxStyle(Ship::VfxStyle(idx));
            SyncVfxParamControls();
            MarkSettingsDirty();
        }
    };
    vfxStyleList = vfxDd;

    auto pmLbl = panel->Make<xx::Label>();
    pmLbl->Init(11, {14.f, 546.f}, {0.f, 0.5f}, 16.f, {134, 224, 255, 255});
    particleModeLabel = pmLbl;

    auto pmDd = panel->Make<xx::DropDownList>();
    pmDd->InitBegin(13, {14.f, 562.f}, {0.f, 0.f}, {256.f, 36.f}, uiDefaults);
    pmDd->items.Emplace(U"GPU-A: CS模拟+1/4RT");
    pmDd->items.Emplace(U"CPU 直画 (原版基准)");
    pmDd->InitEnd(int32_t(particleMode));
    pmDd->onSelectedIndexChanged = [this](int32_t idx) {
        if (idx >= 0 && idx < int32_t(Ship::ParticleMode::Count)) {
            SetParticleMode(Ship::ParticleMode(idx), true);
        }
    };
    particleModeList = pmDd;

    auto toggleBtn = panel->Make<xx::LabelButton>();
    toggleBtn->Init(12, {14.f, 608.f}, {0.f, 0.f}, 15.f, {168.f, 34.f}, vfxPanelOpen ? "收起参数 >>" : "参数调节 <<");
    toggleBtn->onClicked = [this] {
        SetVfxPanelOpen(!vfxPanelOpen, true);
    };
    vfxPanelToggleBtn = toggleBtn;

    auto saveBtn = panel->Make<xx::LabelButton>();
    saveBtn->Init(12, {190.f, 608.f}, {0.f, 0.f}, 15.f, {80.f, 34.f}, "存盘", accentBtnCfg);
    saveBtn->onClicked = [this] {
        SaveSettingsNow(true);
    };
    quickSaveBtn = saveBtn;

    // Secondary per-VFX parameter tuning panel docked to the left of the primary panel.
    auto sub = ui->Make<LightPanel>();
    sub->screenAnchor = xx::ScreenAnchor::TopRight;
    sub->Init(10, {-310.f, 16.f}, {1.f, 0.f}, {296.f, 558.f}, subPanelBg);
    vfxPanel = sub;

    auto subTitle = sub->Make<xx::Label>();
    subTitle->Init(11, {14.f, 24.f}, {0.f, 0.5f}, 16.5f, {255, 212, 140, 255});
    vfxPanelTitle = subTitle;

    auto closeBtn = sub->Make<xx::LabelButton>();
    closeBtn->Init(12, {282.f, 12.f}, {1.f, 0.f}, 13.5f, {52.f, 24.f}, "收起");
    closeBtn->onClicked = [this] {
        SetVfxPanelOpen(false, true);
    };
    vfxCloseBtn = closeBtn;

    auto fogSliderCfg = uiDefaults.slider;
    fogSliderCfg.bar = fogBar;
    auto sparkSliderCfg = uiDefaults.slider;
    sparkSliderCfg.bar = sparkBar;

    auto const& activeVp = ship.ActiveVfxParams();
    for (size_t i = 0; i < kVfxParamDescs.size(); ++i) {
        auto const& d = kVfxParamDescs[i];
        float rowY = 44.f + float(i) * 44.f;
        bool isFog = (i >= 4 && i <= 7);
        bool isSpark = (i >= 8);
        xx::RGBA8 lblColor = isFog   ? xx::RGBA8{248, 218, 158, 255}
                           : isSpark ? xx::RGBA8{255, 192, 148, 255}
                                     : xx::RGBA8{198, 222, 246, 255};
        auto const& slCfg = isFog ? fogSliderCfg : isSpark ? sparkSliderCfg : uiDefaults.slider;

        auto lbl = sub->Make<xx::Label>();
        lbl->Init(11, {14.f, rowY + 8.f}, {0.f, 0.5f}, 14.5f, lblColor);
        vfxParamLabels[i] = lbl;

        auto sl = sub->Make<xx::Slider>();
        sl->Init(12, {14.f, rowY + 18.f}, {0.f, 0.f}, {268.f, 22.f}, d.ToSlider(d.constAccessor(activeVp)), slCfg);
        sl->insetLeft = sl->insetRight = 10.f;
        sl->FillTrans();
        sl->callbackWhenBlockMoving = true;
        sl->onChanged = [this, i](double v) {
            auto const& desc = kVfxParamDescs[i];
            float& field = desc.accessor(ship.ActiveVfxParams());
            float nextVal = desc.FromSlider(v);
            if (std::abs(nextVal - field) > 1e-4f) {
                field = nextVal;
                if (auto l = vfxParamLabels[i].Lock()) {
                    l->SetText(FormatParamLabel(desc, field));
                }
                MarkSettingsDirty();
            }
        };
        vfxParamSliders[i] = sl;
    }

    auto subReset = sub->Make<xx::LabelButton>();
    subReset->Init(12, {14.f, 490.f}, {0.f, 0.f}, 14.5f, {130.f, 32.f}, "重置当前");
    subReset->onClicked = [this] {
        ship.ResetActiveVfxParams();
        SyncVfxParamControls();
        MarkSettingsDirty();
        SetVfxStatus("已重置当前特效 (未存盘)", {246, 214, 138, 255});
    };
    vfxResetBtn = subReset;

    auto subReload = sub->Make<xx::LabelButton>();
    subReload->Init(12, {152.f, 490.f}, {0.f, 0.f}, 14.5f, {130.f, 32.f}, "重新读档");
    subReload->onClicked = [this] {
        AppSettings loaded{};
        if (AppSettings::Load(configPath, loaded)) {
            ApplySettings(loaded, true);
            settingsDirty = false;
            SyncSaveButtonText();
            SyncAllControlsFromState();
            SetVfxStatus(std::format("已从 {} 恢复", FileNameUtf8(configPath)), {146, 232, 186, 255});
        } else {
            SetVfxStatus("未找到存档文件", {255, 190, 128, 255});
        }
    };
    vfxReloadBtn = subReload;

    auto statusLbl = sub->Make<xx::Label>();
    statusLbl->Init(11, {14.f, 540.f}, {0.f, 0.5f}, 13.5f, {158, 186, 218, 255});
    vfxStatusLabel = statusLbl;

    SyncLightLabels();
    SyncVfxParamControls();
    if (!vfxStatusStr.empty()) {
        statusLbl->SetText(vfxStatusStr);
    }
    panel->FillTransRecursive();
    sub->FillTransRecursive();
    sub->SetVisibleRecursive(showHud && vfxPanelOpen);
}

void Game::GfxInit() {
    InitDefaultCursors();
    uiCursorScale = 1.5f;
    if (configPath.empty()) configPath = DefaultSettingsPath();
    AppSettings cfg{};
    bool loadedFromDisk = false;
    if (!noLoadConfig) {
        loadedFromDisk = AppSettings::Load(configPath, cfg);
    }
    if (cliLighting) cfg.lighting = *cliLighting;
    if (cliLightRange) cfg.lightRange = *cliLightRange;
    if (cliWeathering) cfg.weathering = *cliWeathering;
    if (cliShowOverlay) cfg.showOverlay = *cliShowOverlay;
    if (cliShipScale) cfg.shipScale = *cliShipScale;
    if (cliShipSpeed) cfg.shipSpeed = *cliShipSpeed;
    if (cliVfxStyle) cfg.vfxStyle = *cliVfxStyle;
    if (cliParticleMode) cfg.particleMode = *cliParticleMode;
    if (cliOpenVfxPanel) cfg.vfxPanelOpen = *cliOpenVfxPanel;
    cfg.Clamp();

    ApplySettings(cfg, false);
    vfxStatusStr = loadedFromDisk
        ? std::format("存档: {} (已载入)", FileNameUtf8(configPath))
        : std::format("存档: {} (默认)", FileNameUtf8(configPath));

    view.Init(clearColor);
    world.Reset();
    if (rockPreview) {
        ApplyRockPreviewCarves(world);
    }
    if (!rockPreview) {
        ship.Spawn(world);
    }
#ifdef _WIN32
    constexpr std::u32string_view kHudChars = U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:.,()/-+= ";
    xx::Shared<xx::BMFont> hudFont;
    hudFont.Emplace()->FillSystemFont(24, kHudChars, L"Consolas");
    hudText.bmf = std::move(hudFont);
    hudText.fontSize = 20.f;
    hudText.pos = {16.f, 46.f};
    hudText.anchor = 0;
#endif
    InitLightUI();
    if (saveConfigOnStart) {
        SaveSettingsNow(true);
    }
    if (openVfxMenuOnStart) {
        if (auto vfx = vfxStyleList.Lock()) vfx->PopList();
    }
    if (rockPreview) {
        followShip = false;
        // Keep the clearing-mask preview centered by default. Explicit offsets remain
        // available for close edge and seam experiments.
        double previewX = rockPreviewOffsetX.value_or(580.0);
        double previewY = rockPreviewOffsetY.value_or(0.0);
        camX = world.homeX + previewX;
        camY = world.homeY + previewY;
        scale = initialScale > 0.0 ? initialScale : 10.25;
        ClampCamera();
        showHud = false;
        vfxPanelOpen = false;
    } else if (fitMap) FitWholeMap();
    else Home();
    if (initialScale > 0.0) {
        if (!rockPreview) scale = initialScale;
        ClampCamera();
    }
    started = xx::PlatformTime();
    lastFrameTime = started;
    PrepareFrame();
}

void Game::OnResize(bool) {
    hudLastStr.clear();
    if (ui) ui->Resize(xx::GameBase::scale);
    ClampCamera();
}

void Game::OnExit() {
    uiHandler.Reset();
    ui.Reset();
}

void Game::OnMouseDown(int button, int) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) leftDown = true;
    else if (button == GLFW_MOUSE_BUTTON_RIGHT) rightDown = true;
    else if (button == GLFW_MOUSE_BUTTON_MIDDLE) middleDown = true;
}

void Game::OnMouseUp(int button) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        leftDown = false;
        lastDigPos.reset();
    } else if (button == GLFW_MOUSE_BUTTON_RIGHT) rightDown = false;
    else if (button == GLFW_MOUSE_BUTTON_MIDDLE) middleDown = false;
}

void Game::OnMouseCancel() {
    leftDown = rightDown = middleDown = false;
    panning = false;
    lastDigPos.reset();
}

void Game::OnMouseWheel(double, double steps) {
    if (!steps || (console && console->visible) || PointerOverUI()) return;
    bool fast = keyboard[GLFW_KEY_LEFT_SHIFT] || keyboard[GLFW_KEY_RIGHT_SHIFT];
    double factor = fast ? 1.65 : 1.30;
    ZoomTo(scale * std::pow(factor, steps), mousePos);
}

void Game::Update() {
    world.BeginFrame();
    double now = xx::PlatformTime();
    double dtFrame = std::clamp(now - lastFrameTime, 1e-5, 0.25);
    lastFrameTime = now;
    lastFrameDt = dtFrame;
    smoothFps = smoothFps * 0.92 + (1.0 / dtFrame) * 0.08;

    bool enabled = focused && !(console && console->visible);
    if (enabled && keyboard[GLFW_KEY_ESCAPE].Once()) {
        running = false;
        return;
    }
    if (rockPreview) {
        PrepareFrame();
        if (runSeconds > 0 && xx::PlatformTime() - started >= runSeconds) {
            if (!capturePath.empty()) delayUpdates.Emplace([this] {
                failed = xx::CaptureBackbuffer(true, capturePath, true, false).savedFile.empty();
            });
            running = false;
        }
        return;
    }
    if (enabled && keyboard[GLFW_KEY_R].Once()) {
        world.Reset(world.worldSeed);
        view.Reset();
        ship.Spawn(world);
        Home();
        lastDigPos.reset();
    }
    if (enabled && keyboard[GLFW_KEY_HOME].Once()) Home();
    if (enabled && keyboard[GLFW_KEY_F].Once()) FitWholeMap();
    if (enabled && keyboard[GLFW_KEY_C].Once()) {
        if (auto cb = overlayCheck.Lock()) cb->SetValueEx(!cb->value);
        else {
            showOverlay = !showOverlay;
            SyncLightLabels();
        }
    }
    if (enabled && keyboard[GLFW_KEY_H].Once()) {
        showHud = !showHud;
        if (!showHud) {
            if (auto vfx = vfxStyleList.Lock()) vfx->CloseList();
            if (auto pm = particleModeList.Lock()) pm->CloseList();
        }
        if (auto p = uiPanel.Lock()) p->SetVisibleRecursive(showHud);
        if (auto vp = vfxPanel.Lock()) vp->SetVisibleRecursive(showHud && vfxPanelOpen);
    }
    if (enabled && keyboard[GLFW_KEY_G].Once()) {
        int nextIdx = (int(particleMode) + 1) % int(Ship::ParticleMode::Count);
        SetParticleMode(Ship::ParticleMode(nextIdx), true);
    }
    if (enabled && keyboard[GLFW_KEY_P].Once()) {
        if (!showHud) {
            showHud = true;
            if (auto p = uiPanel.Lock()) p->SetVisibleRecursive(true);
        }
        SetVfxPanelOpen(!vfxPanelOpen, true);
    }
    if (enabled && keyboard[GLFW_KEY_V].Once()) {
        int nextIdx = (int(ship.vfxStyle) + 1) % int(Ship::VfxStyle::Count);
        ship.SetVfxStyle(Ship::VfxStyle(nextIdx));
        if (auto vfx = vfxStyleList.Lock()) vfx->SetSelectedIndex(nextIdx);
        SyncVfxParamControls();
        MarkSettingsDirty();
    }
    if (enabled && keyboard[GLFW_KEY_L].Once()) {
        if (auto cb = lightCheck.Lock()) cb->SetValueEx(!cb->value);
        else {
            view.SetLighting(!view.lightingEnabled, view.lightRange);
            SyncLightLabels();
        }
    }
    if (enabled && keyboard[GLFW_KEY_E].Once()) {
        if (auto cb = weatherCheck.Lock()) cb->SetValueEx(!cb->value);
        else {
            view.SetWeathering(!view.weatheringEnabled);
            SyncLightLabels();
        }
    }
    if (enabled) {
        for (int slot = 1; slot <= 5; ++slot) {
            if (keyboard[GLFW_KEY_1 + (slot - 1)].Once() || keyboard[GLFW_KEY_KP_1 + (slot - 1)].Once()) {
                SetScalePreset(slot);
                break;
            }
        }
        int adjust = int(keyboard[GLFW_KEY_EQUAL].Once()) - int(keyboard[GLFW_KEY_MINUS].Once());
        if (adjust) brushLevel = std::clamp(brushLevel + adjust, 0, 8);
    }

    bool overUi = PointerOverUI() || bool(uiHandler);
    bool drag = enabled && (rightDown || middleDown);
    if (drag && panning) {
        camX -= double(mousePos.x - previousMouse.x) / scale;
        camY -= double(mousePos.y - previousMouse.y) / scale;
        ClampCamera();
        followShip = false;
        ResetCameraStabilizer();
    }
    panning = drag;
    previousMouse = mousePos;

    bool inWindow = !mousePos.IsOutOfEdge(windowSize);
    bool shiftHeld = keyboard[GLFW_KEY_LEFT_SHIFT] || keyboard[GLFW_KEY_RIGHT_SHIFT];
    bool brushMode = enabled && !drag && !overUi && inWindow && shiftHeld;
    bool pressing = enabled && !drag && !overUi && leftDown && inWindow;

    if (pressing && brushMode) {
        auto cur = ScreenToWorld(mousePos);
        auto prev = lastDigPos.value_or(cur);
        world.EraseStroke(prev.first, prev.second, cur.first, cur.second, BrushWorldRadius());
        lastDigPos = cur;
    } else {
        lastDigPos.reset();
    }

    Ship::Input input{};
    if (enabled && !drag && !brushMode) {
        input.thrust = float(keyboard[GLFW_KEY_W] || keyboard[GLFW_KEY_UP]) - float(keyboard[GLFW_KEY_S] || keyboard[GLFW_KEY_DOWN]);
        input.turn = float(keyboard[GLFW_KEY_D] || keyboard[GLFW_KEY_RIGHT]) - float(keyboard[GLFW_KEY_A] || keyboard[GLFW_KEY_LEFT]);
        input.drill = keyboard[GLFW_KEY_SPACE];
    }
    if (demoMode) {
        input.thrust = 1.f;
        input.drill = true;
    }
    bool aimDrive = pressing && !brushMode && !input.turn && !input.thrust && !demoMode;

    int steps = simClock.Advance(dtFrame);
    if (steps > 0) {
        double simStart = xx::PlatformTime();
        for (int i = 0; i < steps; ++i) {
            Ship::Input drive = input;
            if (aimDrive) {
                auto [mx, my] = ScreenToWorld(mousePos);
                Vec2d delta{mx - ship.pose.position.x, my - ship.pose.position.y};
                Vec2d dir = ship.pose.Forward();
                double angle = std::atan2(dir.x * delta.y - dir.y * delta.x, Dot(dir, delta));
                double stopR = 1.5 * ship.sizeScale;
                drive.turn = float(std::clamp(angle * 4.0, -1.0, 1.0));
                drive.thrust = (std::abs(angle) < 0.5 && Dot(delta, delta) > stopR * stopR) ? 1.f : 0.f;
                drive.drill = std::abs(angle) < 0.5;
            }
            ship.Tick(world, drive);
            if (drive.turn != 0.f || drive.thrust != 0.f || drive.drill) {
                followShip = true;
                if (drive.thrust != 0.f || drive.turn != 0.f) camOffset *= 0.985;
            }
        }
        // Normalize simulation cost to 60 FPS frame equivalent (2 ticks per 16.67ms frame).
        double simPer60HzMs = ((xx::PlatformTime() - simStart) * 1000.0 / double(steps)) * (double(SimulationClock::hz) / 60.0);
        smoothSimMs = smoothSimMs * 0.90 + simPer60HzMs * 0.10;
    }

    world.TrimCache();
    showBrush = brushMode;
    pendingSimSteps += uint32_t(std::max(0, steps));
    UpdateCursor();
    PrepareFrame();

    if (runSeconds > 0 && xx::PlatformTime() - started >= runSeconds) {
        if (!capturePath.empty()) delayUpdates.Emplace([this] {
            failed = xx::CaptureBackbuffer(true, capturePath, true, false).savedFile.empty();
        });
        running = false;
    }
}

void Game::UpdateCursor() {
    uiCursorVisible = true;
    bool blocked = !focused || (console && console->visible);
    if (blocked) {
        uiCursor = uiCursor_arrow;
        return;
    }
    auto cb = lightCheck.Lock();
    auto wcb = weatherCheck.Lock();
    auto ocb = overlayCheck.Lock();
    auto scb = camStableCheck.Lock();
    auto shcb = camShakeCheck.Lock();
    auto shStrSl = camShakeStrengthSlider.Lock();
    auto shDurSl = camShakeDurationSlider.Lock();
    auto sl = lightRangeSlider.Lock();
    auto ssl = shipSizeSlider.Lock();
    auto spd = shipSpeedSlider.Lock();
    auto vfx = vfxStyleList.Lock();
    auto pm = particleModeList.Lock();
    auto tbtn = vfxPanelToggleBtn.Lock();
    auto qsave = quickSaveBtn.Lock();
    auto cbtn = vfxCloseBtn.Lock();
    auto rbtn = vfxResetBtn.Lock();
    auto lbtn = vfxReloadBtn.Lock();
    bool overVfxItem = false;
    if (vfx && vfx->IsOpen()) {
        for (int32_t i = 0; i < vfx->items.len; ++i) {
            if (auto* item = vfx->ItemsAt(i); item && item->highLight) {
                overVfxItem = true;
                break;
            }
        }
    }
    bool overPmItem = false;
    if (pm && pm->IsOpen()) {
        for (int32_t i = 0; i < pm->items.len; ++i) {
            if (auto* item = pm->ItemsAt(i); item && item->highLight) {
                overPmItem = true;
                break;
            }
        }
    }
    bool overSubSlider = false;
    if (showHud && vfxPanelOpen) {
        for (auto const& ws : vfxParamSliders) {
            if (auto s = ws.Lock(); s && (s->hovered || s->blockMoving)) {
                overSubSlider = true;
                break;
            }
        }
    }
    if ((cb && cb->hovered) || (wcb && wcb->hovered) || (ocb && ocb->hovered)
        || (scb && scb->hovered) || (shcb && shcb->hovered)
        || (shStrSl && (shStrSl->hovered || shStrSl->blockMoving))
        || (shDurSl && (shDurSl->hovered || shDurSl->blockMoving))
        || (sl && (sl->hovered || sl->blockMoving))
        || (ssl && (ssl->hovered || ssl->blockMoving))
        || (spd && (spd->hovered || spd->blockMoving))
        || (vfx && vfx->hovered) || overVfxItem
        || (pm && pm->hovered) || overPmItem
        || (tbtn && tbtn->hovered) || (qsave && qsave->hovered)
        || (cbtn && cbtn->hovered)
        || (rbtn && rbtn->hovered) || (lbtn && lbtn->hovered)
        || overSubSlider) {
        uiCursor = uiCursor_hand;
        return;
    }
    if (PointerOverUI()) {
        uiCursor = uiCursor_arrow;
        return;
    }
    if (panning) {
        uiCursor = uiCursor_move;
    } else if (showBrush) {
        uiCursor = uiCursor_crosshair;
    } else {
        uiCursor = uiCursor_arrow;
    }
}

void Game::PrepareFrame() {
    if (rockPreview) {
        view.Prepare(world, camX, camY, scale, windowSize);
        return;
    }
    auto pose = ship.Interpolate(simClock.fraction);
    if (followShip) {
        double targetX = pose.position.x + camOffset.x;
        double targetY = pose.position.y + camOffset.y;
        if (cameraStabilize) {
            double dtCam = std::clamp(lastFrameDt, 0.0, 0.05);
            if (!camStableInit || dtCam <= 1e-6) {
                camX = targetX;
                camY = targetY;
                prevTargetX = targetX;
                prevTargetY = targetY;
                camVelX = camVelY = 0.0;
                camStableVelX = camStableVelY = 0.0;
                camStableInit = true;
            } else {
                // Moving-average velocity feed-forward + critically damped spring (SmoothDamp):
                // suppresses per-tile start/stop drill surges while keeping the ship centered at
                // any speed scale and ship size.
                constexpr double kVelTau = 0.20;
                constexpr double kSmoothTime = 0.10;
                double instVx = (targetX - prevTargetX) / dtCam;
                double instVy = (targetY - prevTargetY) / dtCam;
                prevTargetX = targetX;
                prevTargetY = targetY;

                double velAlpha = 1.0 - std::exp(-dtCam / kVelTau);
                camStableVelX += (instVx - camStableVelX) * velAlpha;
                camStableVelY += (instVy - camStableVelY) * velAlpha;

                double goalX = targetX + camStableVelX * kSmoothTime;
                double goalY = targetY + camStableVelY * kSmoothTime;

                double omega = 2.0 / kSmoothTime;
                double expF = std::exp(-omega * dtCam);
                auto dampAxis = [&](double& pos, double& vel, double goal) {
                    double x = pos - goal;
                    double temp = (vel + omega * x) * dtCam;
                    vel = (vel - omega * temp) * expF;
                    pos = goal + (x + temp) * expF;
                };
                dampAxis(camX, camVelX, goalX);
                dampAxis(camY, camVelY, goalY);

                double maxLag = std::max(2.0, ship.LengthCells() * 2.5);
                double dx = targetX - camX;
                double dy = targetY - camY;
                double dist = std::hypot(dx, dy);
                if (dist > maxLag) {
                    double pull = (dist - maxLag) / dist;
                    camX += dx * pull;
                    camY += dy * pull;
                }
            }
        } else {
            camX = targetX;
            camY = targetY;
            camStableInit = false;
        }
        ClampCamera();
    } else {
        camStableInit = false;
    }
    if (showBrush) {
        brushCenter = mousePos;
        brushScreenRadius = std::max(4.f, float(BrushWorldRadius() * scale));
        brushInner = std::max(0.f, 1.f - 2.f / brushScreenRadius);
    }
    double renderCamX = camX;
    double renderCamY = camY;
    float shakeImpulse = ship.TakePendingShake();
    double dtShake = std::clamp(lastFrameDt, 0.0, 0.05);
    if (screenShake) {
        if (shakeImpulse > 0.f) {
            camShakeTrauma = std::min(1.0f, camShakeTrauma + shakeImpulse);
        }
        if (camShakeTrauma > 0.f) {
            double dur = std::max(kMinShakeDuration, screenShakeDuration);
            camShakeTrauma = std::max(0.0f, camShakeTrauma - float(dtShake / dur));
        }
        if (camShakeTrauma > 0.001f && screenShakeStrength > 0.01 && scale > 1e-6) {
            camShakePhase += dtShake * 58.0;
            double ampPx = double(camShakeTrauma * camShakeTrauma) * screenShakeStrength;
            double ox = (std::sin(camShakePhase * 1.0) * 0.65 + std::sin(camShakePhase * 2.31 + 1.1) * 0.35) * ampPx;
            double oy = (std::cos(camShakePhase * 1.17 + 0.7) * 0.65 + std::sin(camShakePhase * 2.67 + 2.3) * 0.35) * ampPx;
            renderCamX += ox / scale;
            renderCamY += oy / scale;
        }
    } else {
        camShakeTrauma = 0.f;
    }
    view.Prepare(world, renderCamX, renderCamY, scale, windowSize);
    view.PrepareShip(ship, pose, renderCamX, renderCamY, scale, windowSize, showOverlay, particleMode, pendingSimSteps);
    pendingSimSteps = 0u;
    if (showHud && hudText.bmf) {
        char scaleStr[32];
        if (scale >= 0.01) std::snprintf(scaleStr, sizeof(scaleStr), "%.3f", scale);
        else std::snprintf(scaleStr, sizeof(scaleStr), "%.2e", scale);
        char buf[320];
        int sw = int(std::lround(ship.WidthCells()));
        int slen = int(std::lround(ship.LengthCells()));
        char const* modeTag = (particleMode == Ship::ParticleMode::GpuQuarterRt) ? "GPU-A" : "CPU";
        uint32_t fogCount = 0u, solidCount = 0u;
        if (particleMode == Ship::ParticleMode::CpuDirect) {
            fogCount = uint32_t(ship.fogParticles.size());
            solidCount = uint32_t(ship.particles.size());
        } else {
            auto const& gs = view.GpuStats();
            fogCount = gs.aliveFog;
            solidCount = gs.aliveSolid;
        }
        std::snprintf(buf, sizeof(buf),
            "FPS:%.0f  SIM:%.2fms  PTL:%s(F:%u S:%u)  SHIP:%dx%d  MINED:%llu  LOD:%d  SCALE:%s  VIS:%d (B:%d)",
            smoothFps, smoothSimMs, modeTag, fogCount, solidCount, sw, slen,
            (unsigned long long)ship.mined,
            view.activeLod, scaleStr,
            view.visibleChunks, view.bakedThisFrame);
        if (hudLastStr != buf) {
            hudLastStr = buf;
            hudText.SetText(hudLastStr);
            hudText.pos = {16.f, windowSize.y - hudText.size.y - 12.f};
            hudText.SyncDraw();
            hudBg.Fill({0, 0, 1, 1}, {8.f, hudText.pos.y - 4.f}, hudText.size + xx::XY{16.f, 8.f}, 0.f, {0, 0, 0, 192});
        }
    }
}

void Game::Draw() {
    view.Draw();
    if (rockPreview) return;
    if (showBrush) {
        Quad().DrawRing(brushCenter, brushScreenRadius, brushInner, 0xffce78_rgb, 0, 0, .5f, 0, 1, {}, .12f);
    }
    if (showHud && hudText.bmf && !hudLastStr.empty()) {
        *Quad().Alloc(whiteTex.tex.pointer, 1, xx::QuadMode::Normal, xx::QuadAnchorMode::TopLeft) = hudBg;
        hudText.DrawCached();
    }
    if (ui) {
        DrawNode(ui);
    }
}

} // namespace terraex2
