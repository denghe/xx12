#include "xx_gamebase.h"
#include "xx_bmtext.h"
#include "xx_console.h"
#include "xx_time.h"
#include "storage.h"

namespace terra {

using namespace xx::literals;

struct Game final : xx::GameBase {
    Terrain terrain;
    TerrainView view;
    Storage storage;
    std::filesystem::path worldDir;
    std::future<void> loading;
    xx::Camera camera;
    xx::XY previousMouse{}, boxPos{}, boxSize{}, labelSize{};
    xx::XY boxCenter{};
    xx::BMText label;
    float runSeconds{}, started{}, nextSave{};
    bool dragging{}, showBrush{}, digging{}, ready{}, rebuilding{}, failed{};
    int radius = 1;
    Cell hovered = Sky;
    static constexpr float initialZoom = 32.f / Terrain::tile;
    xx::XYi lastDig{};

    void Init() override {
        title = std::format("Terra  |  地图 {} × {} 格  |  右键拖动 · 左键挖掘 · +/- 调整范围 · 滚轮缩放 · Home 复位 · Del 重建地图 · Esc 退出",
                            Terrain::width, Terrain::height);
        designSize = windowSize = { 1280, 720 };
        clearColor = 0x191528_rgb;
        outputConfig.vsync = true;
        sysFontChars = U"正在重建地图失败，请启以读取原存档保存检查磁盘和目录无法打开世界版本加载首次生成需要一些时间左键挖掘缺少或损坏运行";
        for (char32_t c = 32; c < 127; ++c) sysFontChars += c;
        for (auto const& material : materials) sysFontChars += xx::StringU8ToU32(material.name);
    }

    float LimitZoom(float zoom) const {
        auto fit = std::max(size.x / Terrain::size.x, size.y / Terrain::size.y);
        return std::clamp(zoom, fit, std::max(fit, 5.f));
    }

    // Camera and brush always use logical world units, independent of atlas resolution.
    void SetView(xx::XY center, float zoom) {
        camera.Init(scale, LimitZoom(zoom));
        auto half = windowSize * (0.5f * camera._1_scale);
        camera.offset = -half;
        auto limit = [](float pos, float radius, float extent) {
            return std::max(radius, std::min(pos, extent - radius));
        };
        camera.SetOriginal({ limit(center.x, half.x, Terrain::size.x),
                             limit(center.y, half.y, Terrain::size.y) });

        digging = false;
    }

    void UpdateLabel() {
        int n = radius * 2 + 1;
        std::string text;
        if (failed && !view.sky.texture) text = "terra.bc6h 缺少或损坏，请运行 terra_atlas.exe";
        else if (rebuilding) text = failed ? "重建失败，请重启以读取原存档" : "正在重建地图...";
        else if (failed) text = ready ? "保存失败，请检查磁盘和存档目录" : "无法打开世界，请检查存档目录和版本";
        else if (!ready) text = "正在加载世界，首次生成需要一些时间...";
        else text = std::format("左键挖掘  {} x {}    - / +    |    {}", n, n, materials[hovered].name);
        label.SetEx(uiDefaults.font, text, { 24, windowSize.y - 32 }, 17, 0xffedb0_rgb, { 0, 0.5f });
        labelSize = label.size + xx::XY{ 24, 12 };
    }

    void LoadWorld(bool rebuild) {
        ready = failed = dragging = digging = showBrush = false;
        rebuilding = rebuild;
        view.maps.clear();
        view.visible.clear();
        view.overview = {};
        UpdateLabel();
        loading = std::async(std::launch::async, [this, rebuild] {
            if (rebuild) storage.Rebuild(terrain, uint64_t(xx::NowEpoch10m()));
            else storage.Open(worldDir, terrain, 2026);
            view.BuildOverview(terrain); // Avoid scanning the entire world on the first zoom out.
        });
    }

    void GfxInit() override {
        try { view.LoadAssets(); }
        catch (std::exception const& e) {
            CoutN(e.what());
            view.sky = {};
            failed = true;
            UpdateLabel();
            return;
        }
        LoadWorld(false);
    }

    void OnResize(bool) override {
        if (ready) SetView(camera.original, camera.logicScale);
        if (uiDefaults.font) UpdateLabel();
    }

    void OnMouseWheel(double, double steps) override {
        if (!ready || (console && console->visible)) return;
        auto anchor = camera.ToLogicPos(mousePos);
        auto zoom = LimitZoom(camera.logicScale * std::pow(1.2f, float(steps)));
        SetView(anchor + (windowSize * 0.5f - mousePos) / (scale * zoom), zoom);
    }

    void UpdateBrush(bool enabled) {
        int deltaRadius = (keyboard[GLFW_KEY_EQUAL](.13f) || keyboard[GLFW_KEY_KP_ADD](.13f))
                        - (keyboard[GLFW_KEY_MINUS](.13f) || keyboard[GLFW_KEY_KP_SUBTRACT](.13f));
        if (enabled && deltaRadius) {
            radius = std::clamp(radius + deltaRadius, 0, 31);
            UpdateLabel();
        }
        showBrush = enabled && mousePos.x >= 0 && mousePos.y >= 0 && mousePos.x < windowSize.x && mousePos.y < windowSize.y;
        if (!showBrush) { digging = false; return; }

        auto p = camera.ToLogicPos(mousePos) / Terrain::tile;
        xx::XYi cell{ std::clamp(int(p.x), 0, Terrain::width - 1), std::clamp(int(p.y), 0, Terrain::height - 1) };
        auto area = Area::Brush(cell.x, cell.y, radius);
        boxPos = camera.ToScreenPos(xx::XY{area.x0, area.y0} * Terrain::tile);
        boxSize = xx::XY{area.x1 - area.x0, area.y1 - area.y0} * (Terrain::tile * camera.scale);
        boxCenter = boxPos + boxSize * .5f;
        bool pressed = mouse[GLFW_MOUSE_BUTTON_LEFT];
        if (pressed) {
            // Fill gaps between successive cursor samples during fast drags.
            if (digging && cell != lastDig) {
                auto d = cell - lastDig;
                int steps = std::max(std::abs(d.x), std::abs(d.y));
                for (int i = 1; i < steps; ++i) {
                    float t = float(i) / steps;
                    terrain.Dig(Area::Brush(lastDig.x + int(std::round(d.x * t)),
                                            lastDig.y + int(std::round(d.y * t)), radius));
                }
            }
            terrain.Dig(area);
            lastDig = cell;
        }
        digging = pressed;
        auto kind = MaterialId(terrain.Get(cell.x, cell.y));
        if (kind != hovered) { hovered = kind; UpdateLabel(); }
    }

    void Update() override {
        if (keyboard[GLFW_KEY_ESCAPE] || (runSeconds > 0 && (ready || failed) && time - started >= runSeconds)) {
            running = false;
            return;
        }
        // Consume presses during loading and console input without queuing another rebuild.
        bool enabled = !(console && console->visible);
        if (keyboard[GLFW_KEY_DELETE].Once() && ready && enabled) {
            LoadWorld(true);
            return;
        }
        if (!ready) {
            if (!loading.valid() || loading.wait_for(0s) != std::future_status::ready) return;
            try { loading.get(); }
            catch (std::exception const& e) {
                CoutN("Terra: ", e.what());
                failed = true;
                UpdateLabel();
                return;
            }
            SetView(terrain.start, initialZoom);
            rebuilding = false;
            ready = true;
            started = time;
            nextSave = time + 5;
            UpdateLabel();
        }
        bool down = enabled && mouse[GLFW_MOUSE_BUTTON_RIGHT];
        if (keyboard[GLFW_KEY_HOME].Once()) {
            SetView(terrain.start, initialZoom);
        } else if (down && dragging && mousePos != previousMouse) {
            SetView(camera.original + (previousMouse - mousePos) * camera._1_scale, camera.logicScale);
        }
        previousMouse = mousePos;
        dragging = down;
        UpdateBrush(enabled && !down);
        view.Update(terrain, camera);
        bool manualSave = keyboard[GLFW_KEY_F5].Once();
        if (time >= nextSave || manualSave) {
            try {
                storage.Save(terrain, manualSave);
                if (failed) { failed = false; UpdateLabel(); }
            } catch (std::exception const& e) {
                CoutN("Terra: ", e.what());
                failed = true;
                UpdateLabel();
            }
            nextSave = time + 5;
        }
    }

    void OnExit() override {
        try {
            if (loading.valid()) loading.get();
            if (ready) { storage.Save(terrain, true); failed = false; }
        } catch (std::exception const& e) {
            CoutN("Terra: ", e.what());
            failed = true;
        }
    }

    void Draw() override {
        if (ready) view.Draw();
        auto& q = Quad();
        q.DrawRoundRect(label.pos - xx::XY{12, 0}, labelSize, 6, { 15, 16, 29, 220 }, 0, {}, { 0, .5f });
        label.DrawCached();
        if (showBrush) {
            auto color = digging ? 0xff934a_rgb : 0xffec74_rgb;
            if (boxSize.x < 5 || boxSize.y < 5) q.DrawRing(boxCenter, 8, .75f, color);
            q.DrawRoundRect(boxPos - 1, boxSize + 2, 0, {}, 1, 0x21162c_rgb, 0);
            q.DrawRoundRect(boxPos, boxSize, 0, { 255, 210, 71, 26 }, 2, color, 0);
        }
    }
};

} // namespace terra

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    terra::Game game;
    wchar_t* local{};
    size_t length{};
    if (!_wdupenv_s(&local, &length, L"LOCALAPPDATA") && local) {
        game.worldDir = std::filesystem::path(local) / "xx12" / "Terra" / "world-2026";
        free(local);
    } else game.worldDir = "terra-world";
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--seconds") {
            if (i + 1 >= argc) return 1;
            game.runSeconds = std::strtof(argv[++i], nullptr);
            if (!std::isfinite(game.runSeconds) || game.runSeconds <= 0) return 1;
        } else if (std::string_view(argv[i]) == "--world" && i + 1 < argc) {
            auto path = std::string_view(argv[++i]);
            game.worldDir = std::u8string(path.begin(), path.end());
        } else return 1;
    }
    auto result = game.Run();
    return result ? result : int(game.failed);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
