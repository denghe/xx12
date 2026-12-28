#include "game.h"
#include "xx_capture.h"
#include "xx_console.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace terraex2 {
using namespace xx::literals;

void Game::Init() {
    title = "TerraEx2 (1073741824x1073741824 星空)  |  左键破坏  右键/中键拖动  滚轮缩放(Shift加速)  1-5 缩放档位  +/- 笔刷  R 重置  Home 返回  F 全图  H 信息  Esc 退出";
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
}

void Game::Home() {
    camX = world.homeX;
    camY = world.homeY;
    scale = std::clamp(double(windowSize.y) / 260.0, 2.0, 16.0);
    lastDigPos.reset();
    ClampCamera();
}

double Game::FitScale() const {
    double margin = std::max(32.0, std::min(double(windowSize.x), double(windowSize.y)) * 0.06);
    return std::clamp((std::min(double(windowSize.x), double(windowSize.y)) - margin) / double(Terrain::MapSize), minScale, maxScale);
}

void Game::FitWholeMap() {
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

void Game::GfxInit() {
    InitDefaultCursors();
    uiCursorScale = 1.5f;
    view.Init(clearColor);
    world.Reset();
#ifdef _WIN32
    constexpr std::u32string_view kHudChars = U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:.,()/-+= ";
    xx::Shared<xx::BMFont> hudFont;
    hudFont.Emplace()->FillSystemFont(24, kHudChars, L"Consolas");
    hudText.bmf = std::move(hudFont);
    hudText.fontSize = 20.f;
    hudText.pos = {16.f, 46.f};
    hudText.anchor = 0;
#endif
    if (fitMap) FitWholeMap();
    else Home();
    if (initialScale > 0.0) {
        scale = initialScale;
        ClampCamera();
    }
    started = xx::PlatformTime();
    PrepareFrame();
}

void Game::OnResize(bool) {
    hudLastStr.clear();
    ClampCamera();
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
    if (!steps || (console && console->visible)) return;
    bool fast = keyboard[GLFW_KEY_LEFT_SHIFT] || keyboard[GLFW_KEY_RIGHT_SHIFT];
    double factor = fast ? 1.65 : 1.30;
    ZoomTo(scale * std::pow(factor, steps), mousePos);
}

void Game::Update() {
    world.BeginFrame();
    bool enabled = focused && !(console && console->visible);
    if (enabled && keyboard[GLFW_KEY_ESCAPE].Once()) {
        running = false;
        return;
    }
    if (enabled && keyboard[GLFW_KEY_R].Once()) {
        world.Reset(world.worldSeed);
        view.Reset();
        lastDigPos.reset();
    }
    if (enabled && keyboard[GLFW_KEY_HOME].Once()) Home();
    if (enabled && keyboard[GLFW_KEY_F].Once()) FitWholeMap();
    if (enabled && keyboard[GLFW_KEY_H].Once()) showHud = !showHud;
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

    bool drag = enabled && (rightDown || middleDown);
    if (drag && panning) {
        camX -= double(mousePos.x - previousMouse.x) / scale;
        camY -= double(mousePos.y - previousMouse.y) / scale;
        ClampCamera();
    }
    panning = drag;
    previousMouse = mousePos;

    bool inWindow = !mousePos.IsOutOfEdge(windowSize);
    bool digging = enabled && !drag && leftDown && inWindow;
    if (digging) {
        auto cur = ScreenToWorld(mousePos);
        auto prev = lastDigPos.value_or(cur);
        world.EraseStroke(prev.first, prev.second, cur.first, cur.second, BrushWorldRadius());
        lastDigPos = cur;
    } else {
        lastDigPos.reset();
    }

    world.TrimCache();
    showBrush = enabled && !drag && inWindow && (leftDown || keyboard[GLFW_KEY_LEFT_SHIFT] || keyboard[GLFW_KEY_RIGHT_SHIFT]);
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
    if (panning) {
        uiCursor = uiCursor_move;
    } else if (showBrush) {
        uiCursor = uiCursor_crosshair;
    } else {
        uiCursor = uiCursor_arrow;
    }
}

void Game::PrepareFrame() {
    if (showBrush) {
        brushCenter = mousePos;
        brushScreenRadius = std::max(4.f, float(BrushWorldRadius() * scale));
        brushInner = std::max(0.f, 1.f - 2.f / brushScreenRadius);
    }
    view.Prepare(world, camX, camY, scale, windowSize);
    if (showHud && hudText.bmf) {
        char scaleStr[32];
        if (scale >= 0.01) std::snprintf(scaleStr, sizeof(scaleStr), "%.4f", scale);
        else std::snprintf(scaleStr, sizeof(scaleStr), "%.2e", scale);
        char buf[224];
        long long step = (long long)Terrain::CellSize(view.activeLod);
        std::snprintf(buf, sizeof(buf),
            "LOD:%d (1:%lld)  SCALE:%s  CAM:%.0f,%.0f  VIS:%d (M:%d F:%d FB:%d)  CACHE:%zu  MOD:%zu  BRUSH:%d",
            view.activeLod, step, scaleStr, camX, camY,
            view.visibleChunks, view.visibleMixed, view.visibleDeepFull, view.visibleFallback,
            world.CachedChunkCount(), world.ModifiedChunkCount(), brushLevel);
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
}

} // namespace terraex2
