#pragma once
#include "planet.h"
#include "ship.h"
#include "ui_dialog.h"
#include "world_session.h"
#include "xx_scenebase.h"
#include "xx_framebuffer.h"
#include <unordered_map>

namespace terra_star {

struct PlanetEditorState {
    PlanetDocument document;
    uint8_t material = terra::Gold;
    float brushRadius = 3, zoom = 1;
    xx::XY center{Universe::side*.5f, Universe::side*.5f};
    bool hasFile{};
};

struct PlanetThumbnail {
    std::filesystem::file_time_type modified{};
    xx::Shared<xx::Texture> texture;
};

struct Game final : xx::GameBaseEx {
    WorldSession session;
    std::optional<PlanetEditorState> planetEditor;
    int planetId{};
    std::unordered_map<int, PlanetThumbnail> planetThumbnails;
    Theme theme;
    xx::Shared<xx::Texture> shipAtlas;
    ShipSettings saved;
    FractureSettings fracture;
    std::filesystem::path settingsPath, fractureSettingsPath;
    float runSeconds{};
    bool failed{};
    bool rebuildWorld{};
    bool trackingMouseLeave{};
    bool shipLabReturnToMining{};
    bool ghostExpandsVision = false; // HUD switch (default off), kept for the session
    bool minimapIndependentZoom = false; // HUD switch (default off = linked to main view)
    bool minimapShipCentered = true; // HUD switch (default on = map centre follows ship)
    bool crtEnabled = false; // HUD switch (default off): present the frame through Shader_CRT
    xx::FrameBuffer crtFb;
    xx::Shared<xx::Texture> crtSurface;

    void Init() override;
    void GfxInit() override;
    void Update() override;
    void Draw() override;
    void OnFocus(bool focused) override;
    void OnMouseWheel(double x, double y) override;
    void OnExit() override;
};

struct GameScene : xx::SceneBase {
    Game& game = static_cast<Game&>(*xx::GameBase::instance);
    Dialog dialog;

    template<class T> void SwitchTo() {
        if (leaving) return;
        leaving = true;
        game.SwitchScene<T>();
    }

    void Update() final;
    void Draw() final;
    void OnResize(bool modeChanged) final;
    void ResetClock();
    virtual void OnEscape() = 0;
    virtual bool BeginFrame() { return true; }
    virtual void Tick() {}
    virtual void PrepareFrame(double fraction) {}
    virtual void Layout() = 0;
    virtual void DrawContent() = 0;
    virtual void DrawOverlay() {}

private:
    SimulationClock clock;
    double lastUpdate{};
    bool leaving{};
};

} // namespace terra_star
