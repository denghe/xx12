#pragma once
#include "game.h"
#include "ui_slider_row.h"
#include "xx_ui_scrollview.h"
#include "xx_ui_textinput.h"
#include <unordered_map>

namespace terra_star {

// Explorer-like overview of the planet repository. Planets are stored as
// independent files, grouped by size tier, with a context menu on selection
// and a modal panel for creating a new planet before entering the editor.
struct ScenePlanetRepository final : GameScene {
    void Init();
    void OnEscape() override;
    void OnMouseWheel(double, double steps) override;
    void Layout() override;
    void DrawContent() override;
    void DrawOverlay() override;
    bool BeginFrame() override;

private:
    enum class OverlayKind : uint8_t { None, Menu, New, Rename };
    struct Tile;

    std::vector<PlanetEntry> entries;
    std::unordered_map<int, xx::Node*> tiles;
    std::unordered_map<int, xx::Shared<xx::Texture>> thumbnails;
    xx::Shared<xx::Node> overlay;
    xx::Node* overlayPanel{};
    xx::ScrollView* scroll{};
    xx::Shared<xx::Label> countLabel;
    OverlayKind overlayKind{OverlayKind::None};
    int selectedId{};
    int pendingMenuId{};
    int pendingEditId{};
    int pendingDeleteId{};
    int pendingRenameId{};
    int renameTargetId{};
    bool pendingNew{};
    bool pendingCloseOverlay{};
    bool pendingConfirmNew{};
    bool pendingRenameConfirm{};
    bool needsRefresh{};
    std::string renameText;
    xx::TextInput* renameInput{};
    xx::XY menuAnchorMin{}, menuAnchorMax{};
    float scale{1}, pageW{}, pageH{};
    // New-planet panel state.
    int newType{}, newTier{};
    float newSeed{}, newVeins{100}, newCaves{100};
    std::array<xx::LabelButton*, 6> newTypeButtons{};
    std::array<xx::LabelButton*, 5> newTierButtons{};
    std::array<SliderRow, 3> newRows{};

    void BuildPage();
    void ReloadEntries();
    void SelectTile(int id);
    void OpenTileMenu(int id);
    void OpenRenameDialog(int id);
    void OpenNewDialog();
    void MarkNewChoices();
    void CloseOverlay();
    void CreateNewPlanet();
    void OpenEditor(int id);
    void ShowDeleteDialog(int id);
    void DeletePlanet(int id);
    xx::Shared<xx::Texture> Thumbnail(PlanetEntry const& entry);
};

} // namespace terra_star
