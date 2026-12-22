#include "xx_gamebase.h"
#include "scene.h"
#include "xx_capture.h"
#include <fstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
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
#ifdef _DEBUG
    bool flagTest{}, actionTest{};
    std::string actionMode;
    std::filesystem::path flagTestDir;
    std::ofstream flagTestLog;
    std::ifstream flagCases;

    int sample{};
    bool actorPass{};
    std::ifstream replay;

    void tickActions() {
        auto& p = game.player;
        smc::Input input{};
        if (actionMode.empty()) {
            // Original combined recoil, coin brick and upgrade regression.
            if (++sample>225) { running = false; return; }
            if (sample==95 || sample==161)
                game.spawn(sample==95 ? smc::Kind::Mushroom : smc::Kind::Flower,p.x,p.y).vx = 0;
            input.jump = sample>=40 && sample<70;
            if (game.hero==smc::Bill) {
                input.attack = sample==3 || sample==16 || sample==28;
                input.down = sample>=15 && sample<=21;
                input.up = sample>=28 && sample<=32;
                input.right = sample==28;
            }
        } else {
            // Sample zero is the initial render. Replay the actual key edges
            // recorded on Adobe's clock, quantized to the next simulation tick.
            int pickup;
            if (!(replay>>input.right>>input.jump>>input.attack>>pickup)) {
                running = false;
                return;
            }
            if (!sample) return;
            if (actionMode=="pipe") {
                input.down = input.jump;
                input.jump = false;
                if (pickup) {
                    if (game.room.id!='b' || game.pipe) throw std::runtime_error("Missed vertical pipe");
                    p.x = 368; p.y = 416; p.vx = p.vy = 0;
                }
            } else if (pickup) game.spawn(pickup==1 ? smc::Kind::Mushroom : smc::Kind::Flower,p.x,p.y).vx = 0;
        }
        game.tick(input);
    }

    bool nextFlagCase() {
        int stage, power;
        char room;
        if (!(flagCases>>stage>>room>>power)) return false;
        flagTestLog.close();
        flagTestDir = save.parent_path()/std::to_string(stage)/"flag_frames";
        std::filesystem::create_directories(flagTestDir);
        flagTestLog.open(flagTestDir/"flag_frames.log",std::ios::trunc);
        game.stage = stage;
        game.player = {};
        game.player.power = power;
        game.enterRoom(room);
        game.page(smc::Screen::Playing);
        game.timer = 400*117;
        game.player.x = game.goal-18;
        game.player.y = power==0 ? 300.f : power==1 ? 90.f : 384.f;
        game.player.attack = 4;
        game.player.face = -1;
        game.player.star = 60;
        game.triggers({});
        flagTestLog << "hero=" << game.hero << " goal=" << game.goal << " exit=" << game.exitX
                    << " stage=" << stage << " power=" << game.player.power << '\n';
        return true;
    }

    void initFlagTest() {
        wchar_t value[32]{};
        auto len = GetEnvironmentVariableW(L"SMC_FLAG_TEST_HERO",value,DWORD(std::size(value)));
        if (!len || len >= std::size(value)) return;
        wchar_t* end{};
        auto number = std::wcstol(value,&end,10);
        if (end == value || *end || number < smc::Mario || number > smc::Samus) return;
        flagTest = true;
        windowSize = designSize; // One backbuffer pixel per SWF design pixel.
        outputConfig.vsync = false;
        // Pixel regressions compare against 8-bit sRGB references; keep capture
        // SDR even when the normal game uses Auto HDR output.
        outputConfig.mode = xx::DXOutputMode::SDR;
        game.mute = true;
        game.hero = smc::Hero(number);
        actionTest = GetEnvironmentVariableW(L"SMC_ACTION_TEST",value,DWORD(std::size(value)))==1 && value[0]=='1';
        wchar_t mode[32]{};
        auto modeLen = GetEnvironmentVariableW(L"SMC_ACTION_MODE",mode,DWORD(std::size(mode)));
        if (actionTest && modeLen && modeLen<std::size(mode)) {
            actionMode = std::filesystem::path(mode).string();
            replay.open(save.parent_path()/"input.txt");
        }
        flagCases.open(save.parent_path()/"cases.txt");
        if (flagCases) return;
        flagTestDir = save.parent_path()/L"flag_frames";
        std::filesystem::create_directories(flagTestDir);
        flagTestLog.open(flagTestDir/L"flag_frames.log",std::ios::trunc);
        game.stage = 0;
        game.start();
        game.page(smc::Screen::Playing);
        if (actionTest) {
            if (!actionMode.empty()) {
                int state;
                if (!(replay>>state) || state<1 || state>3) throw std::runtime_error("Invalid replay power");
                game.player.power = state-1;
            }
            std::erase_if(game.actors,[](auto const& a){ return a.kind<=smc::Kind::FlyingFish; });
            bool flag = actionMode=="flag";
            game.player.x = actionMode=="pipe" ? 1824.f : flag ? game.goal-24.f : actionMode=="move" ? 96.f :
                            actionMode=="brick" ? 528.f : 208.f;
            game.player.y = actionMode=="pipe" ? 288.f : flag ? 300.f : 416.f;
            game.player.vx = flag ? 2.f : 0.f;
            game.player.grounded = !flag;
            // Keep the actor-action regression aligned with the original 4:3
            // camera so its Flash-derived 512px crops remain directly comparable.
            game.camera = std::max(0.f,game.player.x-(flag ? 272.f : 256.f));
            if (actionMode.empty()) *game.at(6,9) = {smc::Block::Brick,"brickBrownDay","coinBrown"};
            std::ofstream(save.parent_path()/"action_init.log") << "hero=" << number
                << " mode=" << actionMode << " x=" << game.player.x << " y=" << game.player.y << '\n';
            return;
        }
        game.player.x = game.goal-24;
        game.player.y = 300;
        game.player.vx = 2;
        game.camera = game.cameraAt(game.player.x);
        flagTestLog << "hero=" << number << " goal=" << game.goal << " exit=" << game.exitX << '\n';
    }

    void recordFlagFrame() {
        if (!actionTest && game.screen!=smc::Screen::Clear) return;
        auto const& p = game.player;
        auto name = std::array{"Mario","Link","Bill","Simon","MegaMan","Samus"}[game.hero];
        int id = actionTest ? sample : game.frame;
        auto path = flagTestDir/(std::string(name)+"_"+std::to_string(id)+".png");
        delayUpdates.Emplace([path] { xx::CaptureBackbuffer(true,path,true,false); });
        flagTestLog << std::setprecision(9) << "frame=" << id << " local=" << game.frame << " screen=" << int(game.screen)
                    << " shots=" << game.shots.size() << " vx=" << p.vx*60 << " vy=" << p.vy*60
                    << " slide=" << game.onPole() << " flagY=" << game.flagY
                    << " x=" << p.x << " y=" << p.y << " camera=" << std::round(game.camera)
                    << " face=" << p.face << " grounded=" << p.grounded << " age=" << p.motionAge
                    << " power=" << p.power << " transform=" << p.transform << " crouch=" << p.crouch
                    << " recoil=" << p.recoilTicks << " coins=" << game.coins
                    << " pipe=" << int(game.pipe.phase) << " area=" << int(game.room.id)
                    << " hidden=" << game.playerHidden << " heroSprites=" << scene.heroEnd-scene.heroBegin
                    << " drawCount=" << scene.drawList.size() << '\n';
        flagTestLog.flush();
    }
#endif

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
        designSize = {smc::width,smc::height};
        minSize = {640,360};
        windowSize = {1280,720};
        outputConfig.vsync = true;
        outputConfig.mode = xx::DXOutputMode::Auto;
        clearColor = {0,0,0,255};
        auto frames = data(2), levels = data(3);
        scene.read(frames);
        game.read(levels);
#ifdef _DEBUG
        wchar_t testRoot[32768];
        auto len = GetEnvironmentVariableW(L"SMC_TEST_DIR",testRoot,DWORD(std::size(testRoot)));
        if (len && len<std::size(testRoot)) {
            save = std::filesystem::path(testRoot)/L"progress.txt";
            initFlagTest();
            return;
        }
#endif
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
        quads.reserve(1024);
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
#ifdef _DEBUG
        if (keyboard[GLFW_KEY_F10].Once() && !save.empty()) delayUpdates.Emplace([this] {
            xx::CaptureBackbuffer(true,save.parent_path()/"backbuffer.png",true,false);
        });
#endif
        if (keyboard[GLFW_KEY_M].Once()) game.mute = !game.mute;
        constexpr double step = 1./60;
        elapsed += std::min(delta,.15f);
#ifdef _DEBUG
        if (flagTest) {
            // Advance exactly once per captured render, even after a slow GPU readback.
            elapsed = 0;
            if (actionTest) {
                if (actorPass) {
                    // Second backbuffer render uses precisely the submitted hero
                    // quads on the same neutral background as Probe.as.
                    quads[0].color = {102,102,102,255};
                    auto first = scene.heroBegin;
                    auto count = scene.heroEnd-first;
                    auto& p = game.player;
                    xx::XY offset{80.f-std::round(p.x-std::round(game.camera)),96.f-std::round(p.y)};
                    for (size_t i=0;i<count;++i) {
                        quads[i+1] = quads[first+i];
                        quads[i+1].pos += offset;
                    }
                    quads.resize(count+1);
                    auto path = flagTestDir/("actor_"+std::to_string(sample++)+".png");
                    delayUpdates.Emplace([path] { xx::CaptureBackbuffer(true,path,true,false); });
                    actorPass = false;
                    return;
                }
                tickActions();
                if (!running) return;
                actorPass = !actionMode.empty();
            } else {
                if (!flagCases.is_open() || game.screen==smc::Screen::Clear)
                    game.tick({.right=true});
                if (game.screen==smc::Screen::Select || game.screen==smc::Screen::Title) {
                    if (!nextFlagCase()) { running = false; return; }
                }
            }
        }
#endif
        auto key = [&](int code) { return bool(keyboard[code]); };
        while (elapsed>=step) {
            bool begin = game.screen==smc::Screen::Title && (mouse[GLFW_MOUSE_BUTTON_LEFT] ||
                key(GLFW_KEY_X) || key(GLFW_KEY_S) || key(GLFW_KEY_P));
            game.tick({key(GLFW_KEY_LEFT),key(GLFW_KEY_RIGHT),key(GLFW_KEY_UP),key(GLFW_KEY_DOWN),
                key(GLFW_KEY_Z) || key(GLFW_KEY_SPACE),key(GLFW_KEY_X),key(GLFW_KEY_S),
                key(GLFW_KEY_ENTER) || begin,key(GLFW_KEY_P),key(GLFW_KEY_ESCAPE)});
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
                {uint8_t(s.rgb>>16),uint8_t(s.rgb>>8),uint8_t(s.rgb),s.alpha}});
        }
#ifdef _DEBUG
        if (flagTest) recordFlagFrame();
#endif
    }
    void Draw() override {
        auto& q = Quad();
        for (auto const& s : quads) q.Draw(atlas.pointer,s.rect,s.pos,0.f,s.zoom,0.f,1.f,s.color);
    }
};
}

namespace {
std::wstring StartupWide(std::string_view text) {
    if (text.empty()) return {};
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (count <= 0) {
        count = MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        if (count <= 0) return L"(unprintable error)";
        std::wstring result(static_cast<size_t>(count), L'\0');
        MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), result.data(), count);
        return result;
    }
    std::wstring result(static_cast<size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), count);
    return result;
}

void ShowStartupError(std::string const& stage, std::string const& reason) {
    auto message = StartupWide("游戏启动失败\n\n阶段: " + stage + "\n原因: " + reason);
    MessageBoxW(nullptr, message.c_str(), L"Super Mario Bros. Crossover - 启动失败", MB_OK | MB_ICONERROR);
}

LONG WINAPI StartupUnhandledException(EXCEPTION_POINTERS* info) noexcept {
    auto code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0u;
    wchar_t message[256]{};
    swprintf_s(message, L"游戏启动失败\n\n未处理的系统异常。\n异常代码: 0x%08X", code);
    MessageBoxW(nullptr, message, L"Super Mario Bros. Crossover - 启动失败", MB_OK | MB_ICONERROR);
    return EXCEPTION_EXECUTE_HANDLER;
}
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    MessageBoxW(nullptr, L"程序已进入 wWinMain。点击“确定”继续启动游戏。",
        L"Super Mario Bros. Crossover - 启动测试", MB_OK | MB_ICONINFORMATION);
    SetUnhandledExceptionFilter(StartupUnhandledException);
    std::string stage = "process startup";
    try {
        xx::LogInit();
        auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
        stage = "engine startup";
        App app;
        auto result = app.Run();
        if (result != 0) {
            stage = app.startupStage.empty() ? std::string("engine startup") : app.startupStage;
            auto reason = app.startupError.empty()
                ? std::format("engine returned error code {}", result) : app.startupError;
            xx::LogError("Startup failed: " + stage + ": " + reason);
            ShowStartupError(stage, reason);
        }
        return result;
    } catch (std::exception const& e) {
        auto reason = std::string(e.what());
        xx::LogError("Startup exception: " + stage + ": " + reason);
        ShowStartupError(stage, reason);
        return 1;
    } catch (std::string const& e) {
        xx::LogError("Startup exception: " + stage + ": " + e);
        ShowStartupError(stage, e);
        return 1;
    } catch (...) {
        xx::LogError("Unknown startup exception: " + stage);
        ShowStartupError(stage, "unknown exception");
        return 1;
    }
}
