#pragma once
#include "game.h"
#include "xx_ui_scrollview.h"
#include "xx_ui_textinput.h"
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace terra_star {

// Grid browser for the saved maps under the app data root. Clicking a tile
// focuses it and opens its context menu; the focused/default map is the one
// entered from the main menu.
struct SceneMapManager final : GameScene {
    void Init();
    void OnEscape() override;
    void OnMouseWheel(double, double steps) override;
    void PrepareFrame(double fraction) override;
    void Layout() override;
    void DrawContent() override;
    void DrawOverlay() override;
    bool BeginFrame() override;

private:
    struct Tile;
    struct ThumbnailLoader;

    std::vector<MapEntry> entries;
    std::unordered_map<int, Tile*> tiles;
    xx::ScrollView* scroll{};
    xx::Shared<xx::Label> countLabel;
    xx::Shared<xx::Node> overlay;
    xx::Node* overlayPanel{};
    xx::TextInput* renameInput{};
    int selectedId{};
    int pendingMenuId{};
    int pendingDefaultId{};
    int pendingEditId{};
    int pendingRenameId{};
    int pendingDeleteId{};
    bool pendingNew{};
    bool pendingCloseOverlay{};
    bool pendingRenameConfirm{};
    std::string renameText;
    xx::XY menuMouse{};
    float scale{1}, pageW{}, pageH{};
    float contentH{}, viewH{};
    std::shared_ptr<ThumbnailLoader> thumbnailLoader;
    int sessionThumbnailId{};
    uint64_t thumbnailGeneration{};

    void BuildPage();
    void RequestThumbnails();
    void PollThumbnails();
    void ReloadEntries();
    void SelectTile(int id);
    void OpenTileMenu(int id);
    void OpenRenameDialog(int id);
    void CloseOverlay();
    void CreateNewMap();
    void DeleteMap(int id);
    void RefreshTiles();
    void UpdateCount();
};

} // namespace terra_star
