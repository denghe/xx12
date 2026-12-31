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
    xx::Node* preview{};
    xx::Shared<xx::Label> status, title, stats, brushLabel, info;
    std::array<xx::LabelButton*,3> slots{};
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
    bool refresh = true, showBrush{};
    std::optional<DigCircle> lastPoint;

    PlanetEditorState& State() { return *game.planetEditor; }
    PlanetDocument& Document() { return State().document; }
    std::filesystem::path Path(int slot) const;
    void Open(int slot);
    void SelectSlot(int slot);
    void Save();
    void BuildPanel();
    void Sync();
    void Rebuild();
    void ResetView();
    void PlaceView();
    void SelectMaterial(uint8_t id);
    int CellAt(xx::XY pos) const;
    void Press(int button);
    void Move();
    void Release();
};

} // namespace terra_star
