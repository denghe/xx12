#include "game.h"
#include "scene_mining.h"
#include "xx_capture.h"

namespace terraex {

void Game::Init() {
    title = "TerraEx  |  W/S 进退  A/D 转向  空格钻进  Shift + 左键挖掘  G 网格  H 界面  Esc 退出";
    // Prefer 12x (96 px per cell), preserving the same opening view on a small display.
    auto monitor = xx::SystemWindow::PrimaryMonitorSize();
    constexpr xx::XYi base{viewCols*TileAtlas::tile,viewRows*TileAtlas::tile};
    int pixels = std::min((monitor.width-64)/base.x,(monitor.height-128)/base.y);
    designSize = base*pixelScale;
    windowSize = capturePath.empty() ? xx::XY{base*std::clamp(pixels,5,pixelScale)} : designSize;
    minSize = {720,480};
    outputConfig.vsync = true;
    if (!capturePath.empty()) outputConfig.mode = xx::DX12OutputMode::SDR;
    sysFontChars = U"矿石已采掘真空洞穴岩铁金晶体基岩前进后退转向钻探挖掘左键驾驶网格组合原始地块笔刷半径缩放重置返回飞船界面";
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
void Game::OnMouseWheel(double x, double y) { if (scene) scene->OnMouseWheel(x,y); }
void Game::OnExit() { scene.Reset(); }

} // namespace terraex
