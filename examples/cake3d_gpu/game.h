#pragma once

#include "hud.h"
#include "gpu_volume.h"
#include "renderer.h"
#include "simulation.h"
#include "xx_gamebase.h"
#include <filesystem>
#include <memory>

namespace cake {

struct Game final : xx::GameBase {
    float seconds{};
    std::filesystem::path capturePath;
    bool captureFailed{};
    bool profile{}, selfTest{}, testPassed{}, autoScoop{};

    void Init() override;
    void GfxInit() override;
    void Update() override;
    void Draw() override;
    void OnResize(bool) override;
    void OnFocus(bool active) override;
    void OnKeyDown(int key, int mods, bool repeat) override;
    void OnMouseMove() override;
    void OnMouseDown(int button, int mods) override;
    void OnMouseUp(int button) override;
    void OnMouseCancel() override;
    void OnMouseLeave() override;
    void OnMouseWheel(double dx, double dy) override;

private:
    GpuVolume volume;
    std::unique_ptr<Simulation> simulation;
    std::unique_ptr<Hud> hud;
    Renderer renderer;
    bool ready{};
    float elapsed{};
    unsigned testStage{};
    void RunGpuTests();

    xx::XY windowedSize;
    bool toggleFullscreen{};
    void ApplyLayout();
    void UpdateWindowMode();
    void UpdateAutoCapture();

    int dragButton = -1;
    void ActivateButton(Button button);
    void UpdateCursor();
};

} // namespace cake
