#include "game.h"
#include "scene_play.h"
#include "xx_capture.h"
#include "xx_log.h"
#include "xx_opus.h"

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
    clearColor = 0x03070d_rgb;
    outputConfig.vsync = false;
    defaultVSyncKey = GLFW_KEY_F7;
    outputConfig.maxFrameRate = frameLimit ? float(maxFps) : 0.f;
    if (!capturePath.empty()) outputConfig.mode = xx::DXOutputMode::SDR;
    sysFontChars = U"关卡等级长度得分最高速度无尽方向移动转向菜单暂停空格开始继续下一重试回退步全屏安全模式开关";
    sysFontChars += U"游戏结束通过已暂停重新本局确定取消返回声音按住松手停止后选择调整确认从第一关退出？";
    sysFontChars += U"关闭画面亮度移动速度音效音量音乐垂直同步不可用恢复默认值将部四个滑块为。进和时光倒流记录被清空剩余数截图保存会窗口蛇身不";
    sysFontChars += U"自动失败";
    for (char32_t c = 32; c < 127; ++c) sysFontChars += c;
    chinese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
    wchar_t dir[1024];
    if (auto n = GetEnvironmentVariableW(L"LOCALAPPDATA",dir,DWORD(std::size(dir))); n && n < std::size(dir)) {
        settings = std::filesystem::path(dir)/L"xx12"/L"snake.ini";
        original = std::filesystem::path(dir)/L"PureGpuSnakeResLang";
        if (capturePath.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(settings.parent_path(),ec);
            if (!ec) std::filesystem::copy_file(original/L"settings.ini",settings,std::filesystem::copy_options::skip_existing,ec);
        }
        wchar_t language[16]{};
        GetPrivateProfileStringW(L"Interface",L"Language",L"auto",language,16,settings.c_str());
        if (!_wcsicmp(language,L"zh-CN")) chinese = true;
        if (!_wcsicmp(language,L"en")) chinese = false;
    }
}

void Game::SetLanguage(bool zh) {
    chinese = zh;
    if (settings.empty() || !capturePath.empty()) return;
    std::error_code error;
    std::filesystem::create_directories(settings.parent_path(),error);
    if (error || !WritePrivateProfileStringW(L"Interface",L"Language",zh ? L"zh-CN" : L"en",settings.c_str()))
        std::fprintf(stderr,"Cannot save Snake language preference\n");
}

namespace {
constexpr int trackCount = 24;

// Only the embedded resource and task-local buffers are used off the game thread.
xx::SoundSource DecodeMusic(int index) {
    auto data = Resource(MAKEINTRESOURCEW(200 + index));
    xx::List<float> samples;
    int channels = xx::LoadOpusMemory(samples, data.buf, data.len);
    xx::SoundSource source;
    if (channels <= 0 || source.LoadRawWaveInterleaved(samples.buf, samples.len, channels))
        throw std::runtime_error("Invalid Snake music resource");
    return source;
}
} // namespace

void Game::GfxInit() {
    InitDefaultCursors();
    if (runSeconds) SetMasterVolume(0);
    SetMusicVolume(.2f);
    for (int i = 0; i < CueCount; ++i) effects[i] = LoadSoundSourceFromData(Resource(MAKEINTRESOURCEW(100 + i)));
    auto seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    track = seed % trackCount;
    MakeScene<ScenePlay>()->Init(capturePath.empty() ? seed : 3067928073u);
}

void Game::Play(Cue cue, int cell) {
    PlayAudio(effects[cue], 1.f, float(cell % cols) / 16.f - 1.f);
}

void Game::UpdateMusic() {
    if (mute || !sound.IsEnabled() || failedTracks == trackCount) return;
    // Keep the current source alive for device recovery while its last play runs.
    if (!music || repeats == 3) {
        try {
            if (!pendingMusic.valid()) pendingMusic = std::async(std::launch::async, DecodeMusic, track);
            if (sound.bgm.h || pendingMusic.wait_for(0s) != std::future_status::ready) return;
            music.Emplace(pendingMusic.get());
            repeats = failedTracks = 0;
        } catch (std::exception const& e) {
            XX_LOG_WARNING(std::format("Skipping Snake track {}: {}", track, e.what()));
            ++failedTracks;
            track = (track + 1) % trackCount;
            return;
        }
    }
    if (!sound.bgm.h && PlayMusic(music, 1, 0, 1, false) && ++repeats == 3)
        track = (track + 1) % trackCount;
}

void Game::Update() {
    UpdateMusic();
    scene->Update();
    presses.clear();
    if (runSeconds > 0 && (runSeconds -= delta) <= 0) {
        if (!capturePath.empty()) delayUpdates.Emplace([this] {
            failed = xx::CaptureBackbuffer(true, capturePath, true, false).savedFile.empty();
        });
        running = false;
    }
}

void Game::ToggleFrameLimit() {
    frameLimit = !frameLimit;
    if (frameLimit && maxFps <= 0) maxFps = 120;
    float rate = frameLimit ? float(maxFps) : 0.f;
    outputConfig.maxFrameRate = rate;
    xx::DXSetMaxFrameRate(rate);
    CoutN("FrameLimit=", rate > 0.f ? std::to_string(int(rate)) : "off");
}

void Game::Draw() { scene->Draw(); }
void Game::OnKeyDown(int key, int, bool repeat) {
    if (repeat) return;
    if (key == GLFW_KEY_F10) return ToggleFrameLimit();
    presses.push_back(key);
}
void Game::OnMouseDown(int button, int) {
    if (scene && button == GLFW_MOUSE_BUTTON_LEFT) static_cast<ScenePlay&>(*scene).MouseDown();
}
void Game::OnFocus(bool active) {
    presses.clear();
    if (scene) scene->OnFocus(active);
}
void Game::OnExit() {
    if (scene) static_cast<ScenePlay&>(*scene).Save();
    scene.Reset();
}

} // namespace snake
