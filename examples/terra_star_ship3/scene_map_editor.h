#pragma once
#include "game.h"
#include "scene_mining.h"
#include "ui_slider_row.h"
#include <optional>
#include <vector>

namespace terra_star {

// Cell-colored editor over one saved world map. The canvas is a zoomable
// material raster (like the planet editor), with brush editing, a persistent
// whole-map minimap, and direct chunk saving back to the map's map_??.mdb.
struct SceneMapEditor final : GameScene {
    SceneMapEditor() = default;
    void Init();
    void OnEscape() override;
    void RequestClose() override;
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
    std::vector<int> canvasSampleX;
    int canvasTexW{}, canvasTexH{};
    xx::XY canvasOrigin{};
    float canvasScale = 1.f;
    double canvasViewX{}, canvasViewY{};
    float canvasCellPixels{};
    int canvasMarginPx{};
    bool canvasDirty = true;

    xx::Node* optionsBar{};
    xx::Node* panel{};
    xx::Node* minimapPanel{};
    xx::Shared<xx::Label> nameLabel, statusLabel, brushLabel, infoLabel;
    xx::Shared<xx::Label> optionsRadiusLabel, optionsStateLabel, optionsHint;
    xx::Shared<xx::Label> fillInfoLabel;
    std::array<xx::Shared<xx::Label>, 5> tierReadouts;
    std::array<xx::Slider*, 5> tierSliders{};
    xx::LabelButton* fillHomeButton{};
    std::array<xx::LabelButton*, 2> optionsModeButtons{};
    xx::Slider* optionsSlider{};
    std::array<Swatch*, terra::materialCount> palette{};
    SliderRow brushRow, fillDensityRow, fillSizeRow;
    float fillDensity = 100.f, fillSize = 100.f;
    std::array<float, 5> fillTierRatio{100.f, 100.f, 100.f, 100.f, 100.f};
    bool fillHome = true;
    bool topologyDirty{};
    bool fillHomeTip{};
    bool fillHomeTipDirty{true};
    double fillHomeHoverSince{-1.0};
    std::array<xx::BMText, 9> fillHomeTipDisplay;
    xx::XY tipMin{}, tipSize{};
    float tipScale{};
    Canvas* canvas{};
    xx::Texture minimapTexture;
    std::vector<xx::RGBA8> minimapPixels;
    bool minimapDirty = true;
    double minimapBuilt{-1e9};

    float scale{1}, pageW{}, pageH{};
    float brushRadius = 3;
    uint8_t material = terra::Dirt;
    bool erasing{}, panelVisible = true, mapReady{}, loadFailed{}, dirty{};
    bool draggingMap{}, draggingMinimap{}, painting{}, restoringBrush{};
    int activeButton = -1;
    xx::XY lastMouse{};
    std::optional<std::pair<int,int>> lastPaintCell;
    struct BrushQuad { xx::XY center, size; xx::RGBA8 color; };
    std::vector<BrushQuad> brushQuads;
    struct BrushKey {
        int x, y, radius, material;
        bool erasing;
        float pitch, scale, originX, originY;
        bool operator==(BrushKey const&) const = default;
    };
    std::optional<BrushKey> brushKey;
    int optionsShownMode = -1, optionsShownMaterial = -1;
    float optionsShownRadius = -1.f;

    void OnMapReady();
    void BuildUI();
    void BuildOptionsBar();
    void BuildPanel();
    void SyncOptionsBar();
    void UpdateStatus();
    void UpdateFillInfo();
    void SyncFillReadouts();
    void SyncHomeButton();
    bool WorldHasContent() const;
    void RequestAutoFill();
    void PerformAutoFill();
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
    void CanvasViewChanged();
    int PreviewDownscale() const;
    void PrepareBrush(int cx, int cy);
    void PrepareFillHomeTip();
    void Leave(bool close);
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
