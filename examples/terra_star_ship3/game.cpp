#include "game.h"
#include "data_paths.h"
#include "scene_menu.h"
#include "scene_mining.h"

namespace terra_star {

void Game::Init() {
    using namespace xx::literals;
    DisableIME();
    title = "Terra Star Ship 3  |  W/S 进退 · A/D 转向 · 左键切换钻尖跟随 · Shift + 左键挖掘 · 空格 100 倍幽灵飞行 · Home 镜头对准飞船 · Esc 返回";
    designSize = windowSize = {1280,720};
    minSize = {720,540};
    clearColor = 0x040918_rgb;
    // Leave sysFontChars empty so the engine bakes its default system font.
}

void Game::GfxInit() {
    // Without capture the last move can be right on the edge, which would
    // otherwise keep steering the ship after the cursor leaves the window.
    wnd->SetNativeMessageHook([this](void* handle, unsigned msg, uintptr_t, intptr_t) -> intptr_t {
        if (msg == WM_CLOSE && scene && running) {
            closeRequested = true;
            // A minimized window gets no Update() calls to dispatch a pending prompt.
            if (wnd->Minimized()) PostMessageW(static_cast<HWND>(handle), WM_SYSCOMMAND, SC_RESTORE, 0);
            return 1;
        }
        if (msg == WM_MOUSEMOVE && !trackingMouseLeave) {
            TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, static_cast<HWND>(handle)};
            trackingMouseLeave = TrackMouseEvent(&event) != FALSE;
        } else if (msg == WM_MOUSELEAVE) {
            trackingMouseLeave = false;
            if (!mouse[GLFW_MOUSE_BUTTON_LEFT] && !mouse[GLFW_MOUSE_BUTTON_RIGHT]) HandleMouseMove({-1,-1});
        }
        return 0;
    });
    theme.Init(*this);
    crtFb.Init();
    InitDefaultCursors();
    try {
        if (dataRoot.empty()) {
            dataRoot = session.mapPath.empty() ? std::filesystem::current_path()
                                               : session.mapPath.parent_path();
        }
        mapRepository.Open(dataRoot);
        if (!overrideMapPath.empty()) {
            if (std::filesystem::is_directory(overrideMapPath))
                throw std::runtime_error("--world must be a map .mdb file path");
            session.mapPath = overrideMapPath;
            session.seed = 2026;
        } else {
            auto map = mapRepository.Active();
            session.mapPath = map.path;
            session.seed = map.seed;
        }
        // Warm an existing baked world in the background while assets load,
        // so entering mining from the menu is immediate.
        if (std::filesystem::exists(session.mapPath)) session.Start();
        session.view.LoadAssets();
        shipAtlas = Ship::LoadAtlas();
        settingsDb.Open(SettingsPath(dataRoot));
        saved = settingsDb.LoadShip();
        fracture = settingsDb.LoadFracture();
    } catch (std::exception const& e) {
        CoutN(e.what());
        failed = true;
    }
    if (runSeconds > 0) MakeScene<SceneMining>()->Init();
    else MakeScene<SceneMenu>()->Init();
}

void Game::Update() {
    scene->Update();
    if (!crtEnabled) return;
    xx::XY size{ float(std::max(1, int(windowSize.x + .5f))), float(std::max(1, int(windowSize.y + .5f))) };
    if (!crtSurface || crtSurface->size.x != size.x || crtSurface->size.y != size.y) {
        crtSurface = xx::MakeShared<xx::Texture>();
        crtSurface->Make(size, false);
    }
}
void Game::Draw() {
    if (!scene) return;
    if (!crtEnabled) {
        scene->Draw();
        return;
    }
    crtFb.DrawTo(crtSurface, clearColor, [this] { scene->Draw(); });
    CRT().Draw(crtSurface.pointer);
}
void Game::OnFocus(bool focused) { if (scene) scene->OnFocus(focused); }
void Game::OnMouseWheel(double x, double y) { if (scene) scene->OnMouseWheel(x,y); }

bool Game::EnsureActiveMapSession() {
    if (!mapRepository.Ready() || !overrideMapPath.empty()) return false;
    auto map = mapRepository.Active();
    if (session.mapPath == map.path && session.seed == map.seed) return false;
    session.Unload();
    session.mapPath = map.path;
    session.seed = map.seed;
    return true;
}

void Game::OnExit() {
    wnd->SetNativeMessageHook({});
    scene.Reset();
    try {
        if (session.Finish(true)) {
            session.Save(true);
            failed = false;
        }
    } catch (std::exception const& e) {
        CoutN(e.what());
        failed = true;
    }
}

void GameScene::ResetClock() {
    clock = {};
    lastUpdate = xx::PlatformTime();
}

void GameScene::RequestClose() {
    try {
        if (game.session.ready) game.session.Save(true);
        game.running = false;
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.ShowChoices(game.theme, "保存失败", "无法保存采矿进度，请检查磁盘和目录权限。",
                           "重试", [this] { GameScene::RequestClose(); },
                           "放弃并退出", [this] { game.session.Discard(); game.running = false; }, "取消");
    }
}

void GameScene::Update() {
    const bool escape = game.keyboard[GLFW_KEY_ESCAPE].Once();
    if (leaving) return;
    if (std::exchange(game.closeRequested, false)) {
        if (dialog) dialog.Update(true);
        RequestClose();
        return;
    }
    if (dialog) {
        dialog.Update(escape);
        lastUpdate = xx::PlatformTime();
        return;
    }
    if (escape) {
        OnEscape();
        return;
    }
    if (!BeginFrame()) return;
    auto now = xx::PlatformTime();
    auto ticks = clock.Advance(now - lastUpdate);
    lastUpdate = now;
    for (int i = 0; i < ticks; ++i) Tick();
    PrepareFrame(clock.fraction);
}

void GameScene::Draw() {
    DrawContent();
    xx::SceneBase::Draw();
    DrawOverlay();
    if (dialog) dialog.Draw();
}

void GameScene::OnResize(bool) {
    Layout();
    dialog.Resize();
    if (dialog) PrepareFrame(clock.fraction);
}

} // namespace terra_star
