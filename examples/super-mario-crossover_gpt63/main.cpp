#include "xx_gamebase.h"
#include "scene.h"
#include <fstream>
#include <shlobj.h>

namespace {
struct App final : xx::GameBase {
    smc::Game game;
    smc::Scene scene;
    xx::Shared<xx::Texture> atlas;
    std::array<xx::Shared<xx::SoundSource>,168> clips;
    struct QuadData { xx::UVRect rect; xx::XY pos, zoom; xx::RGBA8 color; };
    std::vector<QuadData> quads;
    std::filesystem::path save;
    int playing{}, saved{};
    double elapsed{};

    static xx::Span resource(int id) {
        auto r = FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
        if (!r) return {};
        return {LockResource(LoadResource(nullptr,r)),SizeofResource(nullptr,r)};
    }
    static std::istringstream data(int id) {
        auto r = resource(id);
        return std::istringstream(std::string(reinterpret_cast<char const*>(r.buf),r.len));
    }
    void Init() override {
        title = "Super Mario Bros. Crossover";
        designSize = minSize = {512,480};
        windowSize = {768,720};
        outputConfig.vsync = true;
        outputConfig.mode = xx::DXOutputMode::SDR;
        clearColor = {0,0,0,255};
        auto frames = data(2), levels = data(3);
        scene.read(frames);
        game.read(levels);
        PWSTR path{};
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path))) {
            save = std::filesystem::path(path)/L"xx12"/L"SMBC"/L"progress.txt";
            CoTaskMemFree(path);
            int n;
            if (std::ifstream(save)>>n && n>=0 && n<smc::stageCount) game.unlocked = saved = n;
        }
    }
    void GfxInit() override {
        atlas = LoadTextureFromData(resource(1));
        atlas->SetParm(xx::TextureFilter::Nearest);
        quads.reserve(512);
    }
    void OnExit() override {
        sound.StopAll();
        atlas.Reset();
    }
    void OnFocus(bool focused) override {
        if (!focused && game.screen==smc::Screen::Playing) game.page(smc::Screen::Paused);
    }
    void OnSoundDeviceReset() override { playing = 0; }

    void audio() {
        auto clip = [&](int id) -> auto& {
            if (!clips[id]) clips[id] = LoadSoundSourceFromData(resource(id),id==51 || (id>=64 && id<=97));
            return clips[id];
        };
        int track = game.music();
        if (track != playing) {
            sound.StopBGM();
            if (track) PlayMusic(clip(track),.65f);
            playing = track;
        }
        if (!game.mute) for (int id : game.sounds) PlayAudio(clip(id));
        game.sounds.clear();
    }
    void Update() override {
        if (keyboard[GLFW_KEY_M].Once()) game.mute = !game.mute;
        elapsed += std::min(delta,.15f);
        constexpr double step = 1./60;
        auto key = [&](int code) { return bool(keyboard[code]); };
        while (elapsed>=step) {
            game.tick({key(GLFW_KEY_LEFT),key(GLFW_KEY_RIGHT),key(GLFW_KEY_UP),key(GLFW_KEY_DOWN),
                key(GLFW_KEY_Z) || key(GLFW_KEY_SPACE),key(GLFW_KEY_X),key(GLFW_KEY_S),
                key(GLFW_KEY_ENTER),key(GLFW_KEY_P),key(GLFW_KEY_ESCAPE)});
            elapsed -= step;
        }
        if (game.quit) running = false;
        if (saved!=game.unlocked && !save.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(save.parent_path(),ec);
            std::ofstream(save)<<game.unlocked;
            saved = game.unlocked;
        }
        audio();
        scene.compose(game);
        quads.clear();
        auto origin = (windowSize-designSize*scale)*.5f;
        for (auto const& s : scene.drawList) {
            quads.push_back({{uint16_t(s.u),uint16_t(s.v),uint16_t(s.w),uint16_t(s.h)},
                origin+xx::XY{float(s.x),float(s.y)}*scale,xx::XY{s.sx,s.sy}*scale,
                {uint8_t(s.rgb>>16),uint8_t(s.rgb>>8),uint8_t(s.rgb),255}});
        }
    }
    void Draw() override {
        auto& q = Quad();
        for (auto const& s : quads) q.Draw(atlas.pointer,s.rect,s.pos,0.f,s.zoom,0.f,1.f,s.color);
    }
};
App app;
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    return app.Run();
}
