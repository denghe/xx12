#pragma once
#include "game.h"
#include "ui_slider_row.h"
#include "xx_scissor.h"

namespace terra_star {

struct ScenePlanetEditor final : GameScene {
    void Init();
    void OnEscape() override;
    void OnFocus(bool focused) override;
    void OnMouseWheel(double, double steps) override;
    bool BeginFrame() override;
    void PrepareFrame(double) override;
    void Layout() override;
    void DrawContent() override;

private:
    struct Canvas;
    struct Swatch;
    Canvas* canvas{};
    xx::Scissor clip;
    xx::Node* panel{};
    xx::Shared<xx::Label> status, title, stats, brushLabel, info, nameLabel;
    std::array<xx::LabelButton*,std::size(Body::names)> types{};
    std::array<Swatch*,terra::materialCount> palette{};
    xx::LabelButton *undo{}, *redo{};
    std::array<SliderRow,5> rows;
    float radius{}, seed{}, veins{}, caves{};
    xx::Texture texture;
    Universe::Cells cells{};
    std::vector<xx::RGBA8> pixels;
    xx::XY origin{}, extent{}, launch{}, brushPos{}, lastMouse{};
    float pitch{}, brushPixels{}, inner{}, scale{};
    int activeButton = -1, shownMaterial = -1, shownCell = -2;
    bool refresh = true, showBrush{}, panelVisible{};
    std::optional<DigCircle> lastPoint;
    std::vector<std::array<float,4>> limitEdges;
    float limitRadius{-1};

    PlanetEditorState& State() { return *game.planetEditor; }
    PlanetDocument& Document() { return State().document; }
    void Open(int id);
    bool Save();
    void BuildPanel();
    void TogglePanel();
    void Sync();
    void Rebuild();
    void UpdateLimitRing();
    void ResetView();
    void PlaceView();
    void SelectMaterial(uint8_t id);
    int CellAt(xx::XY pos) const;
    void Press(int button);
    void Move();
    void Release();
};

} // namespace terra_star
