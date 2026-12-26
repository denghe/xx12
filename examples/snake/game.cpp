#include "game.h"
#include "scene_play.h"
#include "xx_capture.h"

namespace snake {

xx::Span Resource(wchar_t const* name) {
    auto res = FindResourceW(nullptr, name, RT_RCDATA);
    auto blob = res ? LoadResource(nullptr, res) : nullptr;
    auto data = blob ? LockResource(blob) : nullptr;
    if (!data) throw std::runtime_error("Missing Snake resource");
    return {data, SizeofResource(nullptr, res)};
}

void Game::Init() {
    using namespace xx::literals;
    title = "CPU Snake  |  贪吃蛇";
    designSize = windowSize = {1280,800};
    minSize = {720,450};
    clearColor = 0x0c1522_rgb;
    outputConfig.vsync = true;
    if (!capturePath.empty()) outputConfig.mode = xx::DXOutputMode::SDR;
    sysFontChars = U"关卡等级长度得分最高速度无尽方向移动转向菜单暂停空格开始继续下一重试回退步全屏安全模式开关";
    sysFontChars += U"游戏结束通过已暂停重新本局确定取消返回声音按住松手停止后选择调整确认从第一关退出？";
    for (char32_t c = 32; c < 127; ++c) sysFontChars += c;
}

void Game::GfxInit() {
    InitDefaultCursors();
    if (runSeconds) SetMasterVolume(0);
    SetMusicVolume(.2f);
    for (int i = 0; i < CueCount; ++i) effects[i] = LoadSoundSourceFromData(Resource(MAKEINTRESOURCEW(100 + i)));
    auto seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    track = seed % 24;
    MakeScene<ScenePlay>()->Init(seed);
}

void Game::Play(Cue cue, int cell) {
    PlayAudio(effects[cue], 1.f, float(cell % cols) / 16.f - 1.f);
}

void Game::Update() {
    if (!mute && sound.IsEnabled() && !sound.bgm.h) {
        if (!repeats) music = LoadSoundSourceFromData(Resource(MAKEINTRESOURCEW(200 + track)));
        if (PlayMusic(music, 1, 0, 1, false) && ++repeats == 3) {
            track = (track + 1) % 24;
            repeats = 0;
        }
    }
    scene->Update();
    presses.clear();
    if (runSeconds > 0 && (runSeconds -= delta) <= 0) {
        if (!capturePath.empty()) delayUpdates.Emplace([this] {
            failed = xx::CaptureBackbuffer(true, capturePath, true, false).savedFile.empty();
        });
        running = false;
    }
}

void Game::Draw() { scene->Draw(); }
void Game::OnKeyDown(int key, int, bool repeat) { if (!repeat) presses.push_back(key); }
void Game::OnMouseDown(int button, int) {
    if (scene && button == GLFW_MOUSE_BUTTON_LEFT) static_cast<ScenePlay&>(*scene).MouseDown();
}
void Game::OnFocus(bool active) {
    presses.clear();
    if (scene) scene->OnFocus(active);
}
void Game::OnExit() { scene.Reset(); }

} // namespace snake
