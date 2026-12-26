#include "scene_mining.h"

namespace terra_star {
namespace {

// Leave a strip for the controls and HUD. Pick the dimensions once, then
// resize the camera (never the terrain) when the window changes size.
xx::XY PlayArea(xx::XY window) {
    return window - xx::XY{32,144} * Theme::Scale(window);
}

Universe::Size RoomSize(xx::XY window) {
    auto cells = PlayArea(window) / (48 * Theme::Scale(window));
    auto even = [](float n) { return std::clamp(2 * int(std::round(n*.5f)), 6, Universe::side); };
    return {even(cells.x), even(cells.y)};
}

} // namespace

TestRoom::TestRoom(xx::XY window) : world(RoomSize(window)) {}

float TestRoom::FitZoom(Game const& game) const {
    auto area = PlayArea(game.windowSize) / (game.scale * Universe::tile);
    return std::min(area.x / world.size.x, area.y / world.size.y);
}

void TestRoom::BuildControls(Game& game, xx::Node& root, std::function<void()> submit) {
    panel = &game.theme.Panel(root, {}, {784,56});
    Theme::Label(*panel, {20,28}, "测试房", 22, Theme::cyan);
    Theme::Label(*panel, {106,28}, std::format("{} × {} 格", world.size.x,world.size.y), 17, Theme::muted);
    current = Theme::Label(*panel, {234,28}, "", 17);
    Theme::Label(*panel, {384,28}, "填充地块", 17, Theme::muted);
    materials = panel->Make<xx::DropDownList>();
    materials->InitBegin(4, {468,28}, {0,.5f}, {198,36});
    materials->RefArrow().visible = false;
    materials->maxPopupHeight = 10 * materials->size.y;
    // Scroll by wheel events, independent of the render frame rate.
    materials->onAfterPop = [this] { materials->RefPopupScrollView().SetMouseWheelSpeed(0); };
    materials->onSelectedIndexChanged = {};
    // Sky and cave floor are passable. All remaining material IDs are solid.
    for (int id = terra::Surface; id < terra::materialCount; ++id) {
        auto text = std::format("{}   {} HP",terra::materials[id].name,Universe::MaxHealth(Cell(id)));
        materials->items.Emplace(xx::StringU8ToU32(text));
    }
    materials->InitEnd(terra::Dirt - terra::Surface);
    materials->Make<xx::Label>()->Init(7, {179,18}, .5f, 14, Theme::cyan, 1.5f).SetText("▼");
    game.theme.Button(*panel, {721,28}, {92,36}, "提交", true).onClicked = std::move(submit);
}

void TestRoom::Fill() {
    auto material = Cell(terra::Surface + materials->selectedIndex);
    world.FillRoom(material);
    current->SetText(std::format("当前  {}",terra::materials[material].name));
}

bool TestRoom::UsingControls(xx::XY mouse) const {
    return materials->IsOpen() || panel->PosInArea(mouse);
}

void TestRoom::ScrollList(double steps) {
    if (!materials->IsOpen()) return;
    auto& list = materials->RefPopupScrollView();
    list.UpdateContentPosition(list.children[0]->position.AddY(3 * materials->size.y * steps));
}

} // namespace terra_star
