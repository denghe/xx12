#include "storage.h"
#include "ship.h"
#include "view.h"
#include "xx_bmtext.h"
#include "xx_console.h"
#include "xx_gamebase.h"
#include "xx_time.h"

namespace terra_star {

using namespace xx::literals;
constexpr int W = Universe::width, T = Universe::tile;
constexpr float extent = W * T;

struct LoadingBar {
    static constexpr std::string_view steps[]{"打开存档", "等待保存", "读取区块", "生成地形",
                                              "压缩区块", "写入区块", "提交存档", "绘制星图", "完成"};
    static_assert(std::size(steps) == LoadProgress::Complete + 1);
    xx::BMText heading, percentage, step, elapsed;
    xx::XY center, track, left, fill, tip, skyScale;
    xx::RGBA8 accent;
    LoadProgress::Status shown{};
    std::chrono::steady_clock::time_point startTime;
    float unit{};
    int seconds{};

    void Layout(xx::XY window, xx::Texture const& stars, bool rebuilding, auto const& font) {
        center = window * .5f;
        skyScale = window / stars.size;
        unit = std::min({window.x / 720.f, window.y / 240.f, std::max(1.f, window.y / 720.f)});
        track = xx::XY{600, 24} * unit;
        left = center - xx::XY{296 * unit, 0};
        accent = rebuilding ? 0xffbc57_rgb : 0x54e5ff_rgb;
        heading.SetEx(font, rebuilding ? "正在重建星域" : "正在加载星域",
                      center - xx::XY{300, 50} * unit, 34 * unit, 0xf1f8ff_rgb, {0,.5f});
        seconds = -1;
        shown.percent = -1;
    }

    void Update(LoadProgress::Status status) {
        auto duration = std::chrono::steady_clock::now() - startTime;
        int now = int(std::chrono::duration_cast<std::chrono::seconds>(duration).count());
        if (seconds != now) {
            seconds = now;
            elapsed.SetEx(heading.bmf, std::format("已用时 {} 秒", seconds),
                          center + xx::XY{300, 42} * unit, 19 * unit, 0xa1bed7_rgb, {1,.5f});
        }
        if (status == shown) return;
        if (status.stage != shown.stage || shown.percent < 0)
            step.SetEx(heading.bmf, steps[status.stage], center + xx::XY{-300, 42} * unit,
                       21 * unit, 0xc7e1f5_rgb, {0,.5f});
        shown = status;
        percentage.SetEx(heading.bmf, std::format("{}%", status.percent), center + xx::XY{300,-50} * unit,
                         38 * unit, accent, {1,.5f});
        fill = xx::XY{592 * status.percent / 100.f, 16} * unit;
        tip = left + xx::XY{fill.x - std::min(fill.x,fill.y) * .5f, 0};
    }

    void Draw(xx::Shader_Quad& q, xx::Texture& stars) const {
        q.DrawEx(&stars, stars.Rect(), {}, 0, skyScale, skyScale, {}, 0, .65f);
        q.DrawRoundRect(center, track, 12 * unit, 0x132940_rgb, unit, 0x416382_rgb);
        if (fill.x > 0) {
            q.DrawRoundRect(left, fill, 8 * unit, accent, 0, {}, {0,.5f});
            q.DrawGlow(tip, 36 * unit, accent, 3.f, 0.f, .65f);
            q.DrawGlow(tip, 11 * unit, 0xffffff_rgb, 1.5f);
        }
        heading.DrawCached();
        percentage.DrawCached();
        step.DrawCached();
        elapsed.DrawCached();
    }
};

struct BrushSize {
    int radius = 1, direction{}, startRadius{};
    double pressedAt{};

    bool Update(int dir, double now) {
        if (direction != dir) {
            direction = dir;
            startRadius = radius;
            pressedAt = now;
        }
        if (!dir) return false;
        // One immediate step, then a slow linear start plus cubic acceleration.
        // Derive the total from elapsed time so dropped frames don't lose steps.
        constexpr int limit = DigCircle::maxRadius, fineSteps = 32;
        double t = std::clamp((now-pressedAt) / 10., 0., 1.);
        int steps = 1 + int(fineSteps*t + (limit-1-fineSteps)*t*t*t);
        int next = std::clamp(startRadius + dir*steps, 0, limit);
        if (radius == next) return false;
        radius = next;
        return true;
    }
};

struct Game final : xx::GameBase {
    Universe world;
    Storage storage;
    View view;
    Ship ship;
    std::filesystem::path worldDir;
    LoadProgress progress;
    LoadingBar loadingBar;
    std::future<void> loading;
    xx::Camera camera;
    xx::XY previousMouse{}, brushCenter{}, labelSize{};
    BrushSize brushSize;
    DigCircle lastDig{};
    float ringRadius{}, ringInner{}, outlineInner{};
    xx::BMText label, shortcuts;
    float runSeconds{}, started{}, nextSave{};
    bool ready{}, rebuilding{}, failed{}, fitChart{}, dragging{}, digging{}, showBrush{}, outside{};
    int nextGiant = 0, hoveredGiant = -1;
    Cell hovered = vacuum;

    void Init() override {
        title = std::format("Terra Star Ship  |  {} × {} 格  |  WASD/方向键/手柄驾驶 · 空格或手柄 A 钻进 · Esc 退出", W, W);
        designSize = windowSize = {1280,720};
        clearColor = 0x040918_rgb;
        outputConfig.vsync = true;
        sysFontChars = U"真空外虚地表星图超大星体起点挖掘正在加载重建星域无法打开存档保存失败请检查磁盘目录和版本素材缺失或损坏可挖至半径单格最飞船移动钻进空格";
        sysFontChars += U"已用时秒";
        for (auto step : LoadingBar::steps) sysFontChars += xx::StringU8ToU32(step);
        for (char32_t c = 32; c < 127; ++c) sysFontChars += c;
        for (auto& m : terra::materials) sysFontChars += xx::StringU8ToU32(m.name);
        for (auto name : Body::names) sysFontChars += xx::StringU8ToU32(name);
    }

    void UpdateLabel() {
        std::string text;
        if (failed && !view.stars.texture) text = "terra_star_ship.bc6h 素材缺失或损坏";
        else if (rebuilding) text = "重建星域失败";
        else if (failed) text = ready ? "保存失败 / 请检查磁盘和目录" : "无法打开星域 / 请检查存档和版本";
        else {
            auto material = outside ? "域外虚空" : hovered == vacuum ? "真空"
                          : hovered == terra::Cave ? "地表" : terra::materials[hovered].name;
            text = brushSize.radius ? std::format("挖掘   半径 {} 格", brushSize.radius) : "挖掘   单格";
            if (brushSize.radius == DigCircle::maxRadius) text += " (最大)";
            text += std::format("    /    {}", material);
            if (hoveredGiant >= 0) {
                text += std::format("    /    {}", Body::names[hoveredGiant]);
                if (hovered != terra::Cave) text += "  可挖至地表";
            }
        }
        label.SetEx(uiDefaults.font, text, {26,windowSize.y-30}, 17, 0xbdf4ff_rgb, {0,.5f});
        labelSize = label.size + xx::XY{26,14};
        shortcuts.SetEx(uiDefaults.font, "WASD/方向键/左摇杆 移动    空格/A 钻进", {windowSize.x-24,windowSize.y-30}, 16, 0xb6cce4_rgb, {1,.5f});
    }

    void Load(bool rebuild) {
        ready = failed = dragging = digging = showBrush = outside = false;
        brushSize.Update(0, time);
        rebuilding = rebuild;
        nextGiant = 0;
        hovered = vacuum;
        hoveredGiant = -1;
        view.Reset();
        progress.Begin(rebuild ? LoadProgress::Waiting : LoadProgress::Opening);
        loadingBar.startTime = std::chrono::steady_clock::now();
        loadingBar.Layout(windowSize, view.stars, rebuilding, uiDefaults.font);
        loadingBar.Update(progress.Get());
        loading = std::async(std::launch::async, [this, rebuild] {
            if (rebuild) storage.Rebuild(world, uint64_t(xx::NowEpoch10m()), progress);
            else storage.Open(worldDir, world, 2026, progress);
            view.BuildOverview(world, progress);
        });
    }

    void GfxInit() override {
        try {
            view.LoadAssets();
            Load(false);
        } catch (std::exception const& e) {
            CoutN(e.what());
            failed = true;
            started = time;
            UpdateLabel();
        }
    }

    float LimitZoom(float zoom) const {
        float fit = .9f * std::min(size.x,size.y) / extent; // 5% margin on each side of the short axis
        return std::clamp(zoom, fit, std::max(5.f,fit));
    }

    void SetView(xx::XY center, float zoom) {
        camera.Init(scale, LimitZoom(zoom));
        fitChart = zoom <= LimitZoom(0);
        auto half = windowSize * (.5f * camera._1_scale);
        auto limit = [](float pos, float h) {
            // Expose up to 18% of the viewport beyond an edge. Ease back to
            // the center as the whole axis fits, including on wide windows.
            float room = std::max(0.f, extent*.5f-h);
            float travel = room + std::min(room, h*.36f);
            return std::clamp(pos, extent*.5f-travel, extent*.5f+travel);
        };
        camera.offset = -half;
        camera.SetOriginal({limit(center.x, half.x), limit(center.y, half.y)});
        digging = false;
    }

    void Home() {
        ship.Reset();
        SetView(ship.position * T, 6.f/T);
    }

    void Giant() {
        if (world.giants.empty()) return;
        auto& b = world.bodies[world.giants[nextGiant]];
        nextGiant = (nextGiant + 1) % int(world.giants.size());
        // Find the actual top of the noisy crust, not just the nominal radius.
        int y = std::max(0,b.y-b.radius-b.radius/16);
        while (y < b.y && world.Get(b.x,y) == vacuum) ++y;
        SetView({float(b.x*T),float((y+16)*T)}, 8.f/T);
    }

    void OnResize(bool) override {
        if (ready) SetView(camera.original, fitChart ? 0.f : camera.logicScale);
        if (loading.valid()) {
            loadingBar.Layout(windowSize, view.stars, rebuilding, uiDefaults.font);
            loadingBar.Update(progress.Get());
        } else if (uiDefaults.font && (ready || failed)) UpdateLabel();
    }

    void OnMouseWheel(double, double steps) override {
        if (!ready || (console && console->visible)) return;
        auto anchor = camera.ToLogicPos(mousePos);
        float zoom = LimitZoom(camera.logicScale * std::pow(1.25f,float(steps)));
        SetView(anchor + (windowSize*.5f - mousePos)/(scale*zoom), zoom);
    }

    void Brush(bool enabled) {
        auto p = camera.ToLogicPos(mousePos) / T;
        bool inWindow = mousePos.x >= 0 && mousePos.y >= 0 && mousePos.x < windowSize.x && mousePos.y < windowSize.y;
        bool beyond = inWindow && (p.x < 0 || p.x >= W || p.y < 0 || p.y >= W);
        bool crossed = outside != beyond;
        outside = beyond;
        showBrush = enabled && inWindow && !outside;
        if (!showBrush) {
            digging = false;
            if (crossed || hovered != vacuum) { hovered = vacuum; hoveredGiant = -1; UpdateLabel(); }
            return;
        }
        DigCircle circle{int(p.x),int(p.y),brushSize.radius};
        brushCenter = camera.ToScreenPos(xx::XY{circle.x+.5f,circle.y+.5f} * T);
        ringRadius = std::max(.5f, float(circle.radius)) * T * camera.scale;
        ringInner = std::max(0.f, 1.f - 2.f/(ringRadius+1));
        outlineInner = std::max(0.f, 1.f - 4.f/(ringRadius+2));
        bool pressed = mouse[GLFW_MOUSE_BUTTON_LEFT];
        if (pressed) {
            world.Dig(circle, digging ? &lastDig : nullptr);
            lastDig = circle;
        }
        digging = pressed;
        auto kind = world.Get(circle.x,circle.y);
        auto body = kind == vacuum ? nullptr : world.GiantAt(circle.x,circle.y);
        int type = body ? body->type : -1;
        if (crossed || hovered != kind || type != hoveredGiant) {
            hovered = kind;
            hoveredGiant = type;
            UpdateLabel();
        }
    }

    void Update() override {
        if (keyboard[GLFW_KEY_ESCAPE] || (runSeconds > 0 && (ready || failed) && time - started >= runSeconds)) {
            running = false;
            return;
        }
        bool enabled = !(console && console->visible);
        if (keyboard[GLFW_KEY_DELETE].Once() && ready && enabled) {
            Load(true);
            return;
        }
        if (!ready) {
            if (!loading.valid()) return;
            bool finished = loading.wait_for(0s) == std::future_status::ready;
            bool wasComplete = loadingBar.shown.stage == LoadProgress::Complete;
            loadingBar.Update(progress.Get());
            if (!finished || (!wasComplete && loadingBar.shown.stage == LoadProgress::Complete)) return;
            started = time;
            try { loading.get(); }
            catch (std::exception const& e) {
                CoutN(e.what());
                failed = true;
                UpdateLabel();
                return;
            }
            ready = true;
            rebuilding = false;
            nextSave = time+5;
            Home();
            UpdateLabel();
        }
        bool pan = enabled && mouse[GLFW_MOUSE_BUTTON_RIGHT];
        if (enabled && keyboard[GLFW_KEY_HOME].Once()) Home();
        else if (enabled && keyboard[GLFW_KEY_G].Once()) Giant();
        else if (enabled && keyboard[GLFW_KEY_M].Once()) SetView(extent*.5f,0);
        else if (pan && dragging) SetView(camera.original - (mousePos-previousMouse)*camera._1_scale, camera.logicScale);
        previousMouse = mousePos;
        dragging = pan;
        ship.Update(world, *this, enabled && !pan);
        if (ship.movedThisFrame) SetView(ship.position * T, camera.logicScale);
        ship.PrepareDraw(camera);
        bool grow = keyboard[GLFW_KEY_EQUAL] || keyboard[GLFW_KEY_KP_ADD];
        bool shrink = keyboard[GLFW_KEY_MINUS] || keyboard[GLFW_KEY_KP_SUBTRACT];
        if (brushSize.Update(enabled ? int(grow)-int(shrink) : 0, time)) UpdateLabel();
        Brush(enabled && !pan);
        view.Update(world, camera);
        bool manual = enabled && keyboard[GLFW_KEY_F5].Once();
        if (manual || time >= nextSave) {
            try { storage.Save(world, manual); if (failed) { failed = false; UpdateLabel(); } }
            catch (std::exception const& e) { CoutN(e.what()); failed = true; UpdateLabel(); }
            nextSave = time+5;
        }
    }

    void OnExit() override {
        try {
            if (loading.valid()) loading.get();
            if (ready) { storage.Save(world,true); failed = false; }
        } catch (std::exception const& e) { CoutN(e.what()); failed = true; }
    }

    void Draw() override {
        if (!ready && !failed) {
            loadingBar.Draw(Quad(), view.stars);
            return;
        }
        if (ready) view.Draw();
        if (ready) ship.Draw();
        auto& q = Quad();
        if (showBrush) {
            auto color = digging ? 0xff8742_rgb : 0xffdb6e_rgb;
            q.DrawRing(brushCenter,ringRadius+2,outlineInner,0x23172c_rgb);
            q.DrawRing(brushCenter,ringRadius+1,ringInner,color,0,0,.5f,0,1,{},.12f);
            if (ringRadius < 5) q.DrawRing(brushCenter,8,.78f,color,0,4,.58f);
            if (ringRadius > 12) q.DrawRing(brushCenter,2,0,color);
        }
        q.DrawRoundRect(label.pos - xx::XY{13,0}, labelSize, 6, {5,14,29,225},1,{53,95,119,190},{0,.5f});
        label.DrawCached();
        if (ready && shortcuts.size.x + labelSize.x + 80 < windowSize.x) {
            q.DrawRoundRect(shortcuts.pos + xx::XY{13,0}, shortcuts.size + xx::XY{26,14},6,{5,14,29,225},0,{},{1,.5f});
            shortcuts.DrawCached();
        }
    }
};

} // namespace terra_star

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    terra_star::Game game;
    wchar_t* local{};
    size_t length{};
    auto saveName = std::format("world-{}", terra_star::W);
    if (!_wdupenv_s(&local, &length, L"LOCALAPPDATA") && local) {
        game.worldDir = std::filesystem::path(local) / "xx12" / "TerraStarShip" / saveName;
        free(local);
    } else game.worldDir = "terra-star-ship-" + saveName;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--seconds" && i+1 < argc) {
            game.runSeconds = std::strtof(argv[++i], nullptr);
            if (!std::isfinite(game.runSeconds) || game.runSeconds <= 0) return 1;
        } else if (std::string_view(argv[i]) == "--world" && i+1 < argc) {
            auto path = std::string_view(argv[++i]);
            if (path.empty()) return 1;
            game.worldDir = std::u8string(path.begin(), path.end());
        } else return 1;
    }
    auto result = game.Run();
    return result ? result : int(game.failed);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
