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

} // namespace

void Game::Init() {
    title = "TerraEx2 (1073741824x1073741824 星空)  |  WASD/方向键/左键驾驶  空格钻进  Shift+左键笔刷  右键拖动  滚轮缩放  1-5 档位  L 光照  E 风化  C 轮廓  R 重置  Home 聚焦  F 全图  H 界面";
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

void Game::ZoomTo(double targetScale, xx::XY anchor) {
    auto [wx, wy] = ScreenToWorld(anchor);
    scale = std::clamp(targetScale, minScale, maxScale);
    camX = wx - (double(anchor.x) - double(windowSize.x) * 0.5) / scale;
    camY = wy - (double(anchor.y) - double(windowSize.y) * 0.5) / scale;
    lastDigPos.reset();
    ClampCamera();
    if (followShip) {
        camOffset = {camX - ship.pose.position.x, camY - ship.pose.position.y};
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
    auto panel = uiPanel.Lock();
    return panel && panel->IsShown() && panel->PosInArea(mousePos);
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
}

void Game::InitLightUI() {
#ifdef _WIN32
    constexpr std::u32string_view kUiChars =
        U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:.,()/-+=% 光照效果距离开关格岩石风化飞船尺寸物理碰撞环";
    xx::Shared<xx::BMFont> uiFont;
    uiFont.Emplace()->FillSystemFont(32, kUiChars, L"Microsoft YaHei");
#else
    auto uiFont = uiDefaults.font;
#endif
    auto trackBg = xx::MakeRoundedS9(24, 5.f, 1.f, {16, 22, 34, 245}, {68, 88, 118, 255});
    auto panelBg = xx::MakeRoundedS9(32, 8.f, 1.f, {10, 15, 26, 212}, {74, 98, 132, 224});
    auto bar = xx::MakeRoundedS9(16, 3.f, 0.f, {92, 166, 255, 255}, {92, 166, 255, 255});
    auto thumb = xx::MakeRoundedS9(24, 7.f, 1.f, {226, 238, 255, 255}, {114, 154, 204, 255});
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

    ui.Emplace()->InitRoot();
    auto panel = ui->Make<LightPanel>();
    panel->screenAnchor = xx::ScreenAnchor::TopRight;
    panel->Init(10, {-16.f, 16.f}, {1.f, 0.f}, {284.f, 242.f}, panelBg);
    uiPanel = panel;

    auto cb = panel->Make<xx::CheckBox>();
    cb->Init(12, {14.f, 14.f}, {0.f, 0.f}, {24.f, 24.f}, view.lightingEnabled);
    cb->onValueChanged = [this](bool on) {
        view.SetLighting(on, view.lightRange);
        SyncLightLabels();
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
    };
    overlayCheck = ocb;

    auto overlayLbl = panel->Make<xx::Label>();
    overlayLbl->Init(11, {48.f, 94.f}, {0.f, 0.5f}, 18.f, {230, 240, 255, 255});
    overlayStateLabel = overlayLbl;

    auto rangeLbl = panel->Make<xx::Label>();
    rangeLbl->Init(11, {14.f, 124.f}, {0.f, 0.5f}, 16.f, {182, 206, 236, 255});
    lightRangeLabel = rangeLbl;

    auto slider = panel->Make<xx::Slider>();
    slider->Init(12, {14.f, 140.f}, {0.f, 0.f}, {256.f, 28.f}, LightRangeToSlider(view.lightRange));
    slider->insetLeft = slider->insetRight = 10.f;
    slider->FillTrans();
    slider->callbackWhenBlockMoving = true;
    slider->onChanged = [this](double v) {
        int range = SliderToLightRange(v);
        if (range != view.lightRange) {
            view.SetLighting(view.lightingEnabled, range);
            SyncLightLabels();
        }
    };
    lightRangeSlider = slider;

    auto shipLbl = panel->Make<xx::Label>();
    shipLbl->Init(11, {14.f, 182.f}, {0.f, 0.5f}, 16.f, {250, 214, 152, 255});
    shipSizeLabel = shipLbl;

    auto shipSl = panel->Make<xx::Slider>();
    shipSl->Init(12, {14.f, 198.f}, {0.f, 0.f}, {256.f, 28.f}, ShipScaleToSlider(ship.sizeScale));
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
            }
            SyncLightLabels();
        }
    };
    shipSizeSlider = shipSl;

    SyncLightLabels();
    panel->FillTransRecursive();
}

void Game::GfxInit() {
    InitDefaultCursors();
    uiCursorScale = 1.5f;
    view.SetLighting(initialLighting, initialLightRange);
    view.SetWeathering(initialWeathering);
    view.Init(clearColor);
    world.Reset();
    ship.sizeScale = std::clamp(initialShipScale, Ship::MinSizeScale, Ship::MaxSizeScale);
    ship.Spawn(world);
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
    if (fitMap) FitWholeMap();
    else Home();
    if (initialScale > 0.0) {
        scale = initialScale;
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
    smoothFps = smoothFps * 0.92 + (1.0 / dtFrame) * 0.08;

    bool enabled = focused && !(console && console->visible);
    if (enabled && keyboard[GLFW_KEY_ESCAPE].Once()) {
        running = false;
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
        if (auto p = uiPanel.Lock()) p->SetVisibleRecursive(showHud);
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
    auto sl = lightRangeSlider.Lock();
    auto ssl = shipSizeSlider.Lock();
    if ((cb && cb->hovered) || (wcb && wcb->hovered) || (ocb && ocb->hovered)
        || (sl && (sl->hovered || sl->blockMoving))
        || (ssl && (ssl->hovered || ssl->blockMoving))) {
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
    auto pose = ship.Interpolate(simClock.fraction);
    if (followShip) {
        camX = pose.position.x + camOffset.x;
        camY = pose.position.y + camOffset.y;
        ClampCamera();
    }
    if (showBrush) {
        brushCenter = mousePos;
        brushScreenRadius = std::max(4.f, float(BrushWorldRadius() * scale));
        brushInner = std::max(0.f, 1.f - 2.f / brushScreenRadius);
    }
    double renderCamX = camX;
    double renderCamY = camY;
    if (ship.shatterShake > 0.01f && scale > 1e-6) {
        double ampPx = double(ship.shatterShake * ship.shatterShake) * 2.4;
        double ang = double(ship.ticks) * 2.71828;
        renderCamX += (std::cos(ang) * ampPx) / scale;
        renderCamY += (std::sin(ang * 1.61803) * ampPx) / scale;
    }
    view.Prepare(world, renderCamX, renderCamY, scale, windowSize);
    view.PrepareShip(ship, pose, renderCamX, renderCamY, scale, windowSize, showOverlay);
    if (showHud && hudText.bmf) {
        char scaleStr[32];
        if (scale >= 0.01) std::snprintf(scaleStr, sizeof(scaleStr), "%.3f", scale);
        else std::snprintf(scaleStr, sizeof(scaleStr), "%.2e", scale);
        char buf[256];
        int sw = int(std::lround(ship.WidthCells()));
        int slen = int(std::lround(ship.LengthCells()));
        std::snprintf(buf, sizeof(buf),
            "FPS:%.0f  SIM:%.2fms  SHIP:%dx%d (PLOD:%d)  MINED:%llu  LOD:%d  SCALE:%s  VIS:%d (B:%d)  MOD:%zu",
            smoothFps, smoothSimMs, sw, slen, ship.lastPhysLod,
            (unsigned long long)ship.mined,
            view.activeLod, scaleStr,
            view.visibleChunks, view.bakedThisFrame, world.ModifiedChunkCount());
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
