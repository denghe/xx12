#include "game.h"
#include "scene_menu.h"
#include "scene_mining.h"

namespace terra_star {

void Game::Init() {
    using namespace xx::literals;
    title = "Terra Star Ship 2  |  W/S 进退 · A/D 转向 · 左键切换钻尖跟随 · Shift + 左键挖掘 · 空格 100 倍幽灵飞行 · Home 镜头对准飞船 · Esc 返回";
    designSize = windowSize = {1280,720};
    minSize = {720,540};
    clearColor = 0x040918_rgb;
    sysFontChars = U"真空外虚地表星图超大星体起点挖掘正在加载重建星域无法打开存档保存失败请检查磁盘目录和版本素材缺失或损坏可挖至半径单格最飞船移动钻进空格已用时秒方向键左摇杆";
    sysFontChars += U"开始采矿测试房钻头与尾焰调节删除存档并重建重新生成地图调节退出返回菜单与实时预览速度每秒伤害预计钻穿耗时参数已保存未修改还原默认取消确定上次设置";
    sysFontChars += U"将替换当前的全部进度此操作不可撤销继续请检查文件权限，。？退转尖跟随手柄切驾驶";
    sysFontChars += U"测试房填充地块提交镜头对准全览×▼战争迷雾未探索加速倍无视碰撞显示盒碎裂特效恢复默认关闭载入";
    sysFontChars += U"收集货舱双层珍宝种";
    for (auto step : LoadingBar::steps) sysFontChars += xx::StringU8ToU32(step);
    for (auto& def : settings) {
        sysFontChars += xx::StringU8ToU32(def.group);
        sysFontChars += xx::StringU8ToU32(def.caption);
    }
    for (auto& def : fractureSettings) {
        sysFontChars += xx::StringU8ToU32(def.group);
        sysFontChars += xx::StringU8ToU32(def.caption);
    }
    for (char32_t c = 32; c < 127; ++c) sysFontChars += c;
    for (auto& m : terra::materials) sysFontChars += xx::StringU8ToU32(m.name);
    for (auto name : Body::names) sysFontChars += xx::StringU8ToU32(name);
}

void Game::GfxInit() {
    // Without capture the last move can be right on the edge, which would
    // otherwise keep steering the ship after the cursor leaves the window.
    wnd->SetNativeMessageHook([this](void* handle, unsigned msg, uintptr_t, intptr_t) -> intptr_t {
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
    try {
        session.view.LoadAssets();
        shipAtlas = Ship::LoadAtlas();
        settingsPath = session.directory.parent_path() / "exhaust-settings.txt";
        saved = ShipSettings::Load(settingsPath);
        fractureSettingsPath = session.directory.parent_path() / "fracture-settings.txt";
        fracture = FractureSettings::Load(fractureSettingsPath);
    } catch (std::exception const& e) {
        CoutN(e.what());
        failed = true;
    }
    if (runSeconds > 0) MakeScene<SceneMining>()->Init();
    else MakeScene<SceneMenu>()->Init();
}

void Game::Update() { scene->Update(); }
void Game::Draw() { scene->Draw(); }
void Game::OnFocus(bool focused) { if (scene) scene->OnFocus(focused); }
void Game::OnMouseWheel(double x, double y) { if (scene) scene->OnMouseWheel(x,y); }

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

void GameScene::Update() {
    const bool escape = game.keyboard[GLFW_KEY_ESCAPE].Once();
    if (leaving) return;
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
    if (dialog) dialog.Draw();
}

void GameScene::OnResize(bool) {
    Layout();
    dialog.Resize();
    if (dialog) PrepareFrame(clock.fraction);
}

} // namespace terra_star
