#include "game.h"
#include "xx_capture.h"
#include <algorithm>

namespace cake {

void Game::Init() {
    title = "圣诞焦糖布丁 · Crème Caramel";
    designSize = windowSize = {1280, 800};
    minSize = {320, 216};
    clearColor = {21, 14, 9, 255};
    outputConfig.vsync = true;
    if (!capturePath.empty()) outputConfig.mode = xx::DX12OutputMode::SDR;
}

void Game::GfxInit() {
    hud = std::make_unique<Hud>();
    assets = std::make_unique<SceneAssets>();
    simulation = std::make_unique<Simulation>(assets->spoon);
    renderer.Init(*assets);
    ApplyLayout();
    InstallInputHook();
}

void Game::Update() {
    UpdateWindowMode();
    if (!ready) ready = simulation->TryFinishLoading();

    auto changes = ready ? simulation->Tick(delta) : FrameChanges{};
    hud->Update(*simulation, ready, isFullScreen, std::min(double(delta), .051));
    renderer.Update(*simulation, changes);
    UpdateAutoCapture();
}

void Game::Draw() {
    renderer.Draw(*hud);
}

void Game::OnExit() {
    wnd->SetNativeMessageHook({});
}

void Game::OnResize(bool) {
    if (simulation) ApplyLayout();
}

void Game::ApplyLayout() {
    float dpi = GetDpiForWindow(HWND(wnd->NativeHandle())) / 96.f;
    // Keep the original CSS breakpoints in the default 1280 x 800 view.
    auto scale = std::min(windowSize.x / designSize.x, windowSize.y / designSize.y);
    dpi = std::clamp(dpi, 1.f, std::max(1.f, scale));
    simulation->Resize(windowSize.x, windowSize.y);
    hud->Resize(int(windowSize.x), int(windowSize.y), dpi);
    renderer.Resize(int(windowSize.x), int(windowSize.y));
}

void Game::UpdateWindowMode() {
    if (!toggleFullscreen) return;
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
    if (!ready || !(seconds > 0)) return;
    elapsed += delta;
    if (elapsed < seconds) return;
    if (!capturePath.empty()) {
        delayUpdates.Emplace([this] {
            auto shot = xx::CaptureBackbuffer(true, capturePath, true, false);
            captureFailed = shot.savedFile.empty();
        });
    }
    running = false;
}

} // namespace cake
