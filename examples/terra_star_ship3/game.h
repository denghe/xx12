#pragma once
#include "map_repository.h"
#include "planet.h"
#include "ship.h"
#include "ui_dialog.h"
#include "world_session.h"
#include "xx_scenebase.h"
#include "xx_framebuffer.h"

namespace terra_star {

struct PlanetEditorState {
    PlanetDocument document;
    uint8_t material = terra::Gold;
    float brushRadius = 3, zoom = 1;
    xx::XY center{Universe::side*.5f, Universe::side*.5f};
    int sizeTier = 2;
    bool hasFile{};
};

struct Game final : xx::GameBaseEx {
    MapRepository mapRepository;
    PlanetRepository planetRepository;
    WorldSession session;
    std::filesystem::path dataRoot, overrideMapPath;
    std::optional<PlanetEditorState> planetEditor;
    int planetId{}, mapId{};
    std::optional<float> planetRepositoryScroll;
    Theme theme;
    xx::Shared<xx::Texture> shipAtlas;
    ShipSettings saved;
    FractureSettings fracture;
    SettingsStore settingsDb;
    float runSeconds{};
    bool failed{};
    bool trackingMouseLeave{};
    bool closeRequested{};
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
    // Makes the WorldSession point at the currently focused map file/seed.
    // Returns true when the session had to be unloaded for a different map.
    bool EnsureActiveMapSession();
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
    virtual void RequestClose();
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
