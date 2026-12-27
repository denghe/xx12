#include "game.h"
#include "xx_capture.h"
#include <algorithm>

namespace cake {

void Game::Init() {
    title = "圣诞焦糖布丁 · Crème Caramel GPU";
    designSize = windowSize = {1280, 800};
    minSize = {320, 216};
    clearColor = {21, 14, 9, 255};
    outputConfig.vsync = true;
    if (!capturePath.empty()) {
        outputConfig.mode = xx::DX12OutputMode::SDR;
    }
}

void Game::GfxInit() {
    InitDefaultCursors();
    hud = std::make_unique<Hud>();
    volume.Init(profile || selfTest);
    simulation = std::make_unique<Simulation>(volume);
    renderer.Init(volume);
    ApplyLayout();
}

void Game::Update() {
    UpdateWindowMode();
    ready = volume.TryFinishLoading();
    if (ready && selfTest && !testPassed) RunGpuTests();
    if (ready && autoScoop && !selfTest) {
        OnKeyDown('C', 0, false);
        autoScoop = false;
    }

    auto changes = ready ? simulation->Tick(delta) : FrameChanges{};
    hud->Update(*simulation, {.ready = ready, .fullscreen = isFullScreen, .dt = delta});
    UpdateCursor();
    renderer.Update(*simulation, changes);
    UpdateAutoCapture();
}

void Game::Draw() {
    renderer.Draw(*hud);
}

void Game::OnResize(bool) {
    if (simulation) {
        ApplyLayout();
    }
}

void Game::ApplyLayout() {
    // Limit UI scaling to the space available above the design resolution.
    float dpi = std::clamp(wnd->DpiScale(), 1.0f, std::max(1.0f, scale));
    simulation->Resize(windowSize.x, windowSize.y);
    hud->Resize(int(windowSize.x), int(windowSize.y), dpi);
    renderer.Resize(int(windowSize.x), int(windowSize.y));
}

void Game::UpdateWindowMode() {
    if (!toggleFullscreen) {
        return;
    }
    toggleFullscreen = false;
    if (isFullScreen) {
        SetWindowMode(windowedSize);
    } else {
        windowedSize = windowSize;
        SetBorderlessMode();
    }
    hud->Reveal();
}

void Game::UpdateAutoCapture() {
    if (!ready || !(seconds > 0)) {
        return;
    }
    elapsed += delta;
    if (elapsed < seconds) {
        return;
    }
    if (!capturePath.empty()) {
        delayUpdates.Emplace([this] {
            auto shot = xx::CaptureBackbuffer(true, capturePath, true, false);
            captureFailed = shot.savedFile.empty();
        });
    }
    running = false;
}

} // namespace cake
