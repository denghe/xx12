#include "game.h"
#include "scene_mining.h"
#include "xx_capture.h"

namespace terraex {

void Game::Init() {
    title = "TerraEx  |  W/S 进退  A/D 转向  空格钻进  Alt + 左键敲击  Shift + 左键挖掘  C 圆轮廓  H 界面  Esc 退出";
    // Prefer 96 px per cell (2 screen px per 48 px atlas texel), preserving the
    // same opening view on a small display.
    auto monitor = xx::SystemWindow::PrimaryMonitorSize();
    constexpr xx::XYi base{viewCols*TileAtlas::tile,viewRows*TileAtlas::tile};
    int pixels = std::min((monitor.width-64)/base.x,(monitor.height-128)/base.y);
    designSize = base*designPixelScale;
    windowSize = capturePath.empty() ? xx::XY{base*std::clamp(pixels,1,designPixelScale)} : designSize;
    minSize = {720,480};
    outputConfig.vsync = true;
    if (!capturePath.empty()) outputConfig.mode = xx::DX12OutputMode::SDR;
    sysFontChars = U"矿石已采掘真空洞穴岩铁金晶体基岩前进后退转向钻探挖掘左键驾驶网格组合原始地块笔刷半径缩放重置返回飞船界面";
    sysFontChars += U"受击关闭扬尘整抖动碰撞固定九宫格多圆精细简边形轮廓附近全部敲区自动";
    for (char32_t c = 32; c < 127; ++c) sysFontChars += c;
}

void Game::GfxInit() {
    MakeScene<SceneMining>()->Init();
    started = xx::PlatformTime();
}

void Game::Update() {
    scene->Update();
    if (runSeconds > 0 && xx::PlatformTime()-started >= runSeconds) {
        if (!capturePath.empty()) delayUpdates.Emplace([this] {
            failed = xx::CaptureBackbuffer(true,capturePath,true,false).savedFile.empty();
        });
        running = false;
    }
}

void Game::Draw() { scene->Draw(); }
// These callbacks only receive presses that the UI did not consume.
void Game::OnMouseDown(int button, int mods) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        if ((mods & GLFW_MOD_ALT) && scene) static_cast<SceneMining&>(*scene).Strike();
        else leftDown = true;
    }
    if (button == GLFW_MOUSE_BUTTON_RIGHT) rightDown = true;
}
void Game::OnMouseUp(int button) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) leftDown = false;
    if (button == GLFW_MOUSE_BUTTON_RIGHT) rightDown = false;
}
void Game::OnMouseWheel(double x, double y) { if (scene) scene->OnMouseWheel(x,y); }
void Game::OnExit() { scene.Reset(); }

} // namespace terraex
