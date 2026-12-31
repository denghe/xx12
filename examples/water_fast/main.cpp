#include "demo.h"
#include "xx_gamebase.h"
#include "xx_capture.h"
#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace water {
namespace {
struct Demo final : xx::GameBase {
    RenderMode mode = RenderMode::Fast;
    bool uncapped{}, benchmark{};
    Coast coast;
    Camera camera;
    Renderer renderer;
    Toolbar toolbar;
    xx::Shared<xx::SoundSource> surf;
    bool playing{}, drawing{}, rotating{}, ready{}, selfTest{}, passed{}, captureFailed{};
    double volumeDb = -22., elapsed{};
    V2 previous{};
    int originX{}, originY{}, width{}, height{}, frame{};
    std::filesystem::path trace, captures;

    void Init() override {
        title = "Wildshell Water";
        designSize = windowSize = {1280, 720};
        clearColor = {14, 45, 52, 255};
        hiddenWindow = benchmark || selfTest || !captures.empty();
        outputConfig.vsync = false;
        outputConfig.mode = xx::DX12OutputMode::SDR;
        if (!captures.empty()) std::filesystem::create_directories(captures);
    }
    void GfxInit() override {
        auto module = GetModuleHandleW(nullptr);
        auto resource = FindResourceW(module, MAKEINTRESOURCEW(101), RT_RCDATA);
        auto bytes = static_cast<uint8_t*>(LockResource(LoadResource(module, resource)));
        if (!bytes) throw std::runtime_error("Missing surf.opus");
        surf = LoadSoundSourceFromData(bytes, SizeofResource(module, resource), true);
        if (!surf || !surf->Valid()) throw std::runtime_error("Invalid surf.opus");
        if (selfTest && !testSwash(trace)) {
            running = false;
            return;
        }
        coast.setup();
        camera.set(View::Reef);
        renderer.setup(coast, mode);
        ready = true;
        if (benchmark) {
            windowSize = {3840.f, 2160.f};
            xx::DX12Resize(3840, 2160);
        }
        OnResize(false);
        if (benchmark) {
            benchmark4K();
            running = false;
            return;
        }
        if (selfTest) {
            passed = checkControls();
            running = false;
        }
    }
    void OnResize(bool) override {
        if (!ready || windowSize.x < 1 || windowSize.y < 1) return;
        float ratio = std::min(windowSize.x / 1280, windowSize.y / 720);
        width = std::max(1, int(std::round(1280 * ratio)));
        height = std::max(1, int(std::round(720 * ratio)));
        originX = (int(windowSize.x) - width) / 2;
        originY = (int(windowSize.y) - height) / 2;
        toolbar.resize(width, height);
        renderer.resize(width, height);
    }
    V2 pointer() const { return {(mousePos.x - originX) * 1280 / width, (mousePos.y - originY) * 720 / height}; }
    void setView(View view) {
        coast.inlet = view == View::Inlet;
        drawing = false;
        coast.endWake();
        camera.set(view);
    }
    float volume() const { return float(pow(10., volumeDb / 20.)); }
    void choose(int i) {
        if (i >= 0 && i < 3)
            setView(View(i));
        else if (i >= 3 && i < 6) {
            if (coast.inlet) setView(View::Reef);
            coast.tide = Tide(i - 3);
        } else if (i == 6)
            coast.night = !coast.night;
        else if (i == 7) {
            playing = !playing;
            if (playing)
                sound.PlayBGM(surf, volume());
            else
                sound.StopBGM();
        }
    }
    void OnSoundDeviceReset() override {
        if (playing) sound.PlayBGM(surf, volume());
    }
    void OnExit() override { sound.StopBGM(); }
    void OnKeyDown(int key, int, bool repeat) override {
        if (repeat || !ready) return;
        switch (key) {
        case 'V':
            setView(View((int(camera.preset) + 1) % 3));
            break;
        case '1':
        case '2':
        case '3':
            choose(3 + key - '1');
            break;
        case 'N':
            choose(6);
            break;
        case 'M':
            choose(7);
            break;
        case 'H':
            toolbar.state.visible = !toolbar.state.visible;
            toolbar.state.pressed = -1;
            break;
        case 'R':
            setView(camera.preset);
            break;
        }
    }
    void pointAt(V2 p) {
        V2 at;
        if (!camera.pick(p, coast.level, at, coast.transform)) return;
        if (!drawing) coast.splash(at);
        drawing = true;
        coast.moveWake(at);
    }
    static bool inside(V2 p) { return p.x >= 0 && p.y >= 0 && p.x < 1280 && p.y < 720; }
    void OnMouseDown(int button, int) override {
        if (!ready) return;
        auto p = pointer();
        if (!inside(p)) return;
        int hit = toolbar.hit(p);
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            if (hit == -1)
                pointAt(p);
            else
                toolbar.state.pressed = hit;
        } else if (button == GLFW_MOUSE_BUTTON_RIGHT && hit == -1) {
            previous = p;
            rotating = true;
        }
    }
    void OnMouseUp(int button) override {
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            drawing = false;
            coast.endWake();
            int selected = toolbar.state.pressed;
            toolbar.state.pressed = -1;
            if (selected >= 0 && toolbar.hit(pointer()) == selected) choose(selected);
        } else if (button == GLFW_MOUSE_BUTTON_RIGHT)
            rotating = false;
    }
    void OnMouseCancel() override {
        drawing = rotating = false;
        coast.endWake();
        toolbar.state.pressed = -1;
    }
    void OnFocus(bool active) override {
        if (!active) OnMouseCancel();
    }
    void OnMouseMove() override {
        if (!ready) return;
        auto p = pointer();
        if (inside(p) && toolbar.hit(p) == -1) {
            if (drawing)
                pointAt(p);
            else if (rotating)
                camera.orbit(p.x - previous.x, p.y - previous.y);
        }
        previous = p;
    }
    void OnMouseWheel(double, double dy) override {
        if (ready && inside(pointer()) && toolbar.hit(pointer()) == -1) camera.wheel(dy);
    }
    void tick(double dt) {
        double lightBlend = coast.nightBlend;
        volumeDb = approach(volumeDb, coast.storm() ? -14. : -21., dt * 12.);
        if (playing) {
            auto gain = volume();
            if (sound.bgm.volume != gain) sound.SetBGMVolume(gain);
        }
        elapsed += dt;
        coast.advance(dt);
        auto& t = toolbar.state;
        t.view = int(camera.preset);
        t.tide = int(coast.tide);
        t.night = coast.night;
        t.playing = playing;
        toolbar.update(dt, mouseInWindow ? toolbar.hit(pointer()) : -1);
        renderer.update(coast, camera, elapsed, lightBlend);
    }
    void Update() override {
        if (!ready) return;
        if (captures.empty()) {
            tick(delta);
            return;
        }
        if (frame == 60 || frame == 120) OnKeyDown('V', 0, false);
        if (frame == 180) OnKeyDown('3', 0, false);
        if (frame == 240) OnKeyDown('N', 0, false);
        tick(1. / 60.);
        frame++;
        if (frame % 60 == 0) {
            auto file = captures / ("shot" + std::to_string(frame / 60 - 1) + ".png");
            delayUpdates.Emplace([this, file] {
                auto shot = xx::CaptureBackbuffer(true, file, true, false);
                if (shot.savedFile.empty()) captureFailed = true;
            });
        }
        if (frame == 300) running = false;
    }
    void Draw() override {
        if (ready) renderer.draw(coast, toolbar, originX, originY);
    }

    void benchmark4K() {
        using namespace xx;
        constexpr int warmup = 90, frames = 330, ring = 12;
        constexpr char const* views[]{"Reef", "Bay", "Inlet", "Storm"};
        DX12Timestamps stamps[ring];
        for (auto& q : stamps) q.Init(2);
        double unit = 1000. / stamps[0].Frequency();
        auto label = mode == RenderMode::Fast ? "fast" : mode == RenderMode::Quality ? "quality" : "performance";
        printf("GPU milliseconds, 3840x2160 output, %s, %d frames per scene, no Present\n", label, frames);
        double mean = 0;
        for (int scene = 0; scene < 4; ++scene) {
            setView(View(scene % 3));
            coast.tide = scene == 3 ? Tide::Storm : Tide::High;
            std::vector<double> timings(frames);
            auto read = [&](int index) {
                uint64_t ticks[2]{};
                if (!stamps[index % ring].TryRead(ticks)) throw std::runtime_error("GPU query unavailable");
                timings[index] = (ticks[1] - ticks[0]) * unit;
            };
            for (int i = -warmup; i < frames; ++i) {
                if (i == 0) DX12WaitIdle();
                if (i >= ring) read(i - ring);
                DX12BindBackBuffer();
                DX12Clear(clearColor);
                if (i >= 0) stamps[i % ring].Write(0);
                tick(1. / 60.);
                Draw();
                DX12Compose();
                if (i >= 0) {
                    auto& q = stamps[i % ring];
                    q.Write(1);
                    q.Resolve();
                }
                DX12Submit();
            }
            DX12WaitIdle();
            for (int i = frames - ring; i < frames; ++i) read(i);
            std::sort(timings.begin(), timings.end());
            double median = (timings[frames / 2 - 1] + timings[frames / 2]) * .5;
            mean += median * .25;
            printf("%s  median %.4f  p95 %.4f\n", views[scene], median, timings[frames * 95 / 100]);
        }
        printf("BENCH_OK  mean of medians %.4f ms\n", mean);
    }

    bool checkControls() {
        auto check = [](bool b, char const* what) {
            if (!b) throw std::runtime_error(what);
        };
        auto key = [&](int k) { OnKeyDown(k, 0, false); };
        auto move = [&](float x, float y) {
            mousePos = {x * width / 1280 + originX, y * height / 720 + originY};
            OnMouseMove();
        };
        check(surf->looping && surf->fmt.nSamplesPerSec == 48000 &&
                  surf->pcm.size() == 12 * 48000 * surf->fmt.nBlockAlign,
              "surf length");
        tick(1. / 60.);
        check(camera.preset == View::Reef && coast.tide == Tide::High && !playing, "initial state");
        key('V');
        key('V');
        tick(1. / 60.);
        check(coast.inlet && coast.level == -.1, "inlet");
        move(640, 360);
        OnMouseDown(0, 0);
        tick(.05);
        check(drawing && coast.splashAge < .1 && coast.wake.x > -1, "picked water");
        move(680, 365);
        tick(.05);
        check(coast.lastWake.x == coast.wake.x && coast.splashAge > .09, "continuous wake");
        move(340, 670);
        OnMouseUp(0);
        check(!drawing && coast.wake.x == -99 && coast.lastWake.x == -99, "release over toolbar");
        OnMouseDown(0, 0);
        OnMouseUp(0);
        check(camera.preset == View::Reef, "reef button");
        move(640, 360);
        auto yaw = camera.yaw;
        OnMouseDown(1, 0);
        move(650, 340);
        OnMouseUp(1);
        OnMouseWheel(0, 1);
        check(camera.yaw < yaw && camera.zoom == .9, "orbit and zoom");
        key('R');
        check(camera.yaw == yaw && camera.zoom == 1., "reset");
        key('V');
        key('V');
        key('1');
        tick(.4);
        check(camera.preset == View::Reef && coast.level == -.24, "inlet exit to low");
        key('2');
        tick(.4);
        check(abs(coast.level + .115) < 1e-6, "high tide");
        key('3');
        key('N');
        tick(.6);
        check(coast.nightBlend == 1 && coast.storm() && volumeDb == -14., "night and storm");
        key('H');
        check(toolbar.hit({340, 670}) == -1, "hidden toolbar");
        key('M');
        check(playing && (!sound.IsEnabled() || sound.bgm.h != 0), "sound on");
        key('M');
        check(!playing && !sound.bgm.h, "sound off");
        OnKeyDown('H', 0, true);
        check(!toolbar.state.visible, "key repeat ignored");
        key('H');
        tick(.05);
        check(toolbar.state.visible && toolbar.state.night && toolbar.state.tide == 2, "toolbar sync");
        // Exercise both pillarboxing and letterboxing without touching the desktop.
        auto saved = windowSize;
        for (auto size : {xx::XY{1024, 768}, xx::XY{1600, 600}}) {
            windowSize = size;
            OnResize(false);
            move(341, 672);
            check(toolbar.hit(pointer()) == 0, "scaled toolbar");
            move(640, 360);
            V2 picked;
            check(camera.pick(pointer(), camera.target.y, picked) && abs(picked.x - camera.target.x) < .0001 &&
                      abs(picked.y - camera.target.z) < .0001,
                  "scaled centre pick");
            tick(.016);
            Draw();
        }
        windowSize = saved;
        OnResize(false);
        move(640, 360);
        OnMouseDown(0, 0);
        OnMouseCancel();
        check(!drawing && coast.wake.x == -99, "focus cancellation");
        key('V');
        key('V');
        coast.buoy = {0, 0};
        coast.diving = true;
        tick(.05);
        check(coast.inlet && !coast.showSpray() && coast.swash.heave() > -.03 && coast.swash.heave() < .06,
              "inlet heave");
        Draw();
        key('V');
        coast.sprayEnabled = false;
        tick(.05);
        check(!coast.inlet && !coast.showSpray(), "spray disabled");
        Draw();
        coast.sprayEnabled = true;
        auto shift = DirectX::XMMatrixTranslation(1.f, 0.f, -.75f);
        DirectX::XMStoreFloat4x4(&coast.transform, shift);
        V2 local;
        check(camera.pick({640, 360}, camera.target.y, local, coast.transform) &&
                  abs(local.x - (camera.target.x - 1)) < .0001 && abs(local.y - (camera.target.z + .75)) < .0001,
              "translated coast pick");
        camera.target.x += 1.f;
        camera.target.z -= .75f;
        camera.update();
        coast.tide = Tide::High;
        coast.night = false;
        // Observe one complete swell. Between crests the reef may have no visible drops.
        size_t affected = 0;
        for (int window = 0; window < 22 && affected == 0; window++) {
            for (int i = 0; i < 15; i++) tick(1. / 60.);
            coast.sprayEnabled = true;
            Draw();
            auto translated = xx::DX12ReadbackOutput();
            check(translated && !translated.hdr, "SDR scene readback");
            // Compare two draws of exactly the same time step, with only spray toggled.
            coast.sprayEnabled = false;
            Draw();
            auto dry = xx::DX12ReadbackOutput();
            check(dry && dry.pixels.size() == translated.pixels.size(), "spray readback");
            for (size_t i = 0; i < dry.pixels.size(); i += 4) {
                if (abs(int(translated.pixels[i]) - int(dry.pixels[i])) > 2) affected++;
            }
        }
        printf("SPRAY_PIXELS %zu\n", affected);
        check(affected > 0, "visible spray on transformed coast");
        // Draw over a caller-owned target. A cleared near plane must occlude
        // everything, while a cleared far plane must receive the same wave.
        Renderer overlay;
        overlay.setup(coast, RenderMode::Overlay);
        overlay.resize(width, height);
        overlay.updateWater(coast, camera.view(), camera.projection(), elapsed);
        auto renderOver = [&](float z) {
            xx::DX12BindBackBuffer();
            xx::DX12Clear(clearColor);
            check(xx::DX12DepthTestBegin(z), "overlay depth");
            overlay.drawWater(coast);
            return xx::DX12ReadbackOutput();
        };
        xx::DX12BindBackBuffer();
        xx::DX12Clear(clearColor);
        auto blank = xx::DX12ReadbackOutput();
        auto hidden = renderOver(0.f);
        auto visible = renderOver(1.f);
        check(blank && hidden && visible && hidden.pixels == blank.pixels &&
                  visible.pixels != blank.pixels, "overlay depth occlusion");
        printf("OVERLAY_OK\n");
        printf("CONTROLS_OK, surf %u Hz, 12 s, XAudio2 %s\n", surf->fmt.nSamplesPerSec,
               sound.IsEnabled() ? "enabled" : "unavailable");
        return true;
    }
};

int run(int argc, char** argv) {
    xx::LogInit();
    auto cleanup = xx::MakeScopeGuard(xx::LogShutdown);
    Demo game;
    game.toolbar.state.chinese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
    for (int i = 1; i < argc; i++) {
        std::string_view option(argv[i]);
        if (option == "--quality")
            game.mode = RenderMode::Quality;
        else if (option == "--fast")
            game.mode = RenderMode::Fast;
        else if (option == "--performance")
            game.mode = RenderMode::Performance;
        else if (option == "--bench-4k")
            game.benchmark = true;
        else if (option == "--uncapped")
            game.uncapped = true;
        else if (option == "--self-test")
            game.selfTest = true;
        else if (option == "--debug-layer")
            game.outputConfig.debugLayer = true;
        else if (option == "--zh")
            game.toolbar.state.chinese = true;
        else if (option == "--en")
            game.toolbar.state.chinese = false;
        else if ((option == "--trace" || option == "--captures") && i + 1 < argc) {
            auto path = std::filesystem::path(std::u8string_view(reinterpret_cast<char8_t const*>(argv[++i])));
            if (option == "--trace") {
                game.trace = path;
                game.selfTest = true;
            } else
                game.captures = path;
        } else
            throw std::runtime_error(
                "Usage: water [--quality|--fast|--performance] [--uncapped] [--zh|--en] [--bench-4k|--self-test|--trace DIR|--captures DIR] [--debug-layer]");
    }
    if (int(game.selfTest) + int(game.benchmark) + int(!game.captures.empty()) > 1)
        throw std::runtime_error("Run captures, self-test and benchmark separately");
    auto result = game.Run();
    if (!game.startupError.empty()) fprintf(stderr, "%s\n", game.startupError.c_str());
    if (result) return result;
    if (game.selfTest && !game.passed) return 3;
    if (!game.captures.empty() && (game.captureFailed || game.frame < 300)) return 2;
    return 0;
}
} // namespace
} // namespace water

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) try {
    auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto cleanup = xx::MakeScopeGuard([&] {
        if (SUCCEEDED(hr)) CoUninitialize();
    });
    return xx::WinMainUtf8(water::run);
} catch (std::exception const& e) {
    fprintf(stderr, "%s\n", e.what());
    return 1;
} catch (std::string const& e) {
    fprintf(stderr, "%s\n", e.c_str());
    return 1;
}
