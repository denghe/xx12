#pragma once
#include "game.h"
#include "scene_mining.h"
#include "ui_slider_row.h"
#include <optional>
#include <vector>

namespace terra_star {

// Cell-colored editor over one saved world map. The canvas is a zoomable
// material raster (like the planet editor), with brush editing, a persistent
// whole-map minimap, and direct chunk saving back to the map's data.mdb.
struct SceneMapEditor final : GameScene {
    SceneMapEditor() = default;
    ~SceneMapEditor();
    void Init();
    void OnEscape() override;
    void OnFocus(bool focused) override;
    void OnMouseWheel(double, double steps) override;
    void Layout() override;
    void PrepareFrame(double fraction) override;
    void DrawContent() override;
    void DrawOverlay() override;
    bool BeginFrame() override;

private:
    struct Canvas;
    struct Swatch;

    WorldSession editSession;
    Universe& world = editSession.world;
    LoadingBar loadingBar;
    MapEntry mapEntry;

    // 2D map view: center cell coordinate and screen pixels per cell.
    double viewX{}, viewY{};
    float cellPixels = 2.f;
    xx::Texture canvasTexture;
    std::vector<xx::RGBA8> canvasPixels;
    int canvasTexW{}, canvasTexH{};
    xx::XY canvasOrigin{};
    float canvasScale = 1.f;
    bool canvasDirty = true;

    xx::Node* optionsBar{};
    xx::Node* panel{};
    xx::Node* minimapPanel{};
    xx::Shared<xx::Label> nameLabel, statusLabel, seedLabel, brushLabel, infoLabel;
    xx::Shared<xx::Label> optionsRadiusLabel, optionsStateLabel, optionsHint;
    std::array<xx::LabelButton*, 2> optionsModeButtons{};
    xx::Slider* optionsSlider{};
    std::array<Swatch*, terra::materialCount> palette{};
    SliderRow brushRow;
    Canvas* canvas{};
    xx::Texture minimapTexture;
    std::vector<xx::RGBA8> minimapPixels;
    bool minimapDirty = true;
    double minimapBuilt{-1e9};

    float scale{1}, pageW{}, pageH{};
    float brushRadius = 3;
    uint8_t material = terra::Dirt;
    bool erasing{}, panelVisible = true, mapReady{}, loadFailed{}, dirty{};
    bool draggingMap{}, draggingMinimap{}, painting{};
    int activeButton = -1;
    xx::XY lastMouse{};
    std::optional<std::pair<int,int>> lastPaintCell;
    int hoverX = -1, hoverY = -1;
    bool hoverValid{};
    int optionsShownMode = -1, optionsShownMaterial = -1;
    float optionsShownRadius = -1.f;

    void OnMapReady();
    void BuildUI();
    void BuildOptionsBar();
    void BuildPanel();
    void SyncOptionsBar();
    void UpdateStatus();
    void SelectMaterial(uint8_t id);
    void AdjustBrushRadius(int delta);
    void TogglePanel();
    void ResetView();
    float MinCellPixels() const;
    float MaxCellPixels() const;
    void ClampView();
    xx::XY ScreenOfCell(float wx, float wy) const;
    void CellAtScreen(xx::XY screen, int& cx, int& cy, bool& valid) const;
    void CellUnderMouse(int& cx, int& cy, bool& valid) const;
    bool OverUI() const;
    void RebuildCanvas();
    void PaintAt(int cx, int cy);
    void PaintLine(int x0, int y0, int x1, int y1);
    void RebuildMinimap();
    void JumpMinimap(xx::XY mouse);
    bool SaveMap();
    void Press(int button);
    void Move();
    void Release();
};

} // namespace terra_star
