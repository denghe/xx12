#pragma once

#include "hud.h"
#include "renderer.h"
#include "simulation.h"
#include "xx_gamebase.h"
#include <filesystem>
#include <map>
#include <memory>

namespace cake {

struct Game final : xx::GameBase {
    double seconds{};
    std::filesystem::path capturePath;
    bool captureFailed{};

    void Init() override;
    void GfxInit() override;
    void Update() override;
    void Draw() override;
    void OnExit() override;
    void OnResize(bool) override;
    void OnFocus(bool active) override;
    void OnMouseWheel(double dx, double dy) override;

  private:
    // Simulation borrows the spoon mesh for picking, so assets must outlive it.
    std::unique_ptr<SceneAssets> assets;
    std::unique_ptr<Simulation> simulation;
    std::unique_ptr<Hud> hud;
    Renderer renderer;
    bool ready{};
    double elapsed{};

    xx::XY windowedSize;
    bool toggleFullscreen{};
    void ApplyLayout();
    void UpdateWindowMode();
    void UpdateAutoCapture();

    std::map<UINT, ScreenPoint> touchPoints;
    double pinchDistance{}, pinchStartZoom{};
    bool trackingMouse{};
    void InstallInputHook();
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void HandleTouch(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void HandlePointer(UINT msg, float x, float y, bool orbit = false);
    void HandleKey(UINT key, bool repeat);
    void ActivateButton(Button button);
    void UpdateCursor();
    void CancelInput();
};

} // namespace cake
