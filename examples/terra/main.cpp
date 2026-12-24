#include "xx_gamebase.h"
#include "xx_camera.h"
#include "terrain.h"

namespace terra {

using namespace xx::literals;

struct Game final : xx::GameBase {
    Terrain terrain;
    xx::Camera camera;
    xx::XY previousMouse{}, skyPos{}, mapPos{};
    float skyScale{}, runSeconds{};
    bool dragging{};

    void Init() override {
        title = "Terra  |  左键拖动 · 滚轮缩放 · Home 复位 · Esc 退出";
        designSize = windowSize = { 1280, 720 };
        clearColor = 0x191528_rgb;
        outputConfig.vsync = true;
    }

    float LimitZoom(float zoom) const {
        auto fit = std::max(size.x / Terrain::size.x, size.y / Terrain::size.y);
        return std::clamp(zoom, fit, std::max(fit, 5.f));
    }

    // World coordinates are atlas pixels. Keep camera.original at the viewport center.
    void SetView(xx::XY center, float zoom) {
        camera.Init(scale, LimitZoom(zoom));
        auto half = windowSize * (0.5f * camera._1_scale);
        camera.offset = -half;
        auto limit = [](float pos, float radius, float extent) {
            return std::max(radius, std::min(pos, extent - radius));
        };
        camera.SetOriginal({ limit(center.x, half.x, Terrain::size.x),
                             limit(center.y, half.y, Terrain::size.y) });

        skyPos = camera.ToScreenPos({});
        skyScale = Terrain::size.x / terrain.sky.size.x * camera.scale;
        // Shader_Tiled scales its center position together with the map.
        mapPos = Terrain::size * 0.5f - camera.original - camera.offset;
    }

    void GfxInit() override {
        terrain.Generate(2026);
        SetView(terrain.start, 1.f);
    }

    void OnResize(bool) override {
        SetView(camera.original, camera.logicScale);
    }

    void OnMouseWheel(double, double steps) override {
        auto anchor = camera.ToLogicPos(mousePos);
        auto zoom = LimitZoom(camera.logicScale * std::pow(1.2f, float(steps)));
        SetView(anchor + (windowSize * 0.5f - mousePos) / (scale * zoom), zoom);
    }

    void Update() override {
        if (keyboard[GLFW_KEY_ESCAPE] || (runSeconds > 0 && time >= runSeconds)) {
            running = false;
            return;
        }
        bool down = mouse[GLFW_MOUSE_BUTTON_LEFT];
        if (keyboard[GLFW_KEY_HOME].Once()) {
            SetView(terrain.start, 1.f);
        } else if (down && dragging && mousePos != previousMouse) {
            SetView(camera.original + (previousMouse - mousePos) * camera._1_scale, camera.logicScale);
        }
        previousMouse = mousePos;
        dragging = down;
    }

    void Draw() override {
        Quad().Draw(&terrain.sky, terrain.sky.Rect(), skyPos, 0, skyScale);
        Tiled().Alloc(&terrain.atlas, &terrain.map)->Fill(mapPos, camera.scale, Terrain::tile);
    }
};

} // namespace terra

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    terra::Game game;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--seconds") {
            if (i + 1 >= argc) return 1;
            game.runSeconds = std::strtof(argv[++i], nullptr);
            if (!std::isfinite(game.runSeconds) || game.runSeconds <= 0) return 1;
        }
    }
    return game.Run();
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
