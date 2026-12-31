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
    return {std::max(20, even(cells.x)), std::max(12, even(cells.y))};
}

} // namespace

TestRoom::TestRoom(xx::XY window) : world(RoomSize(window)) {}

TestRoom::TestRoom(PlanetDesign const& design)
    : world(Universe::Size{PlanetDesign::side, PlanetDesign::side}), planet(&design) {}

float TestRoom::FitZoom(Game const& game) const {
    auto area = PlayArea(game.windowSize) / (game.scale * Universe::tile);
    return std::min(area.x / world.size.x, area.y / world.size.y);
}

void TestRoom::BuildControls(Game& game, xx::Node& root, std::function<void()> submit, std::function<void()> back) {
    if (planet) {
        panel = &game.theme.Panel(root, {}, {630,56});
        Theme::Label(*panel, {20,28}, std::format("{}试采", Body::names[planet->recipe.type]), 20, Theme::cyan);
        Theme::Label(*panel, {150,28}, "M 全览    试采不会修改图纸", 16, Theme::muted);
        game.theme.Button(*panel, {436,28}, {104,36}, "重新试采").onClicked = std::move(submit);
        game.theme.Button(*panel, {556,28}, {116,36}, "返回编辑", true).onClicked = std::move(back);
        return;
    }
    panel = &game.theme.Panel(root, {}, {772,56});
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
    materials->items.Emplace(U"双层珍宝   48 种");
    // Sky and cave floor are passable. All remaining material IDs are solid.
    for (int id = terra::Surface; id < terra::materialCount; ++id) {
        auto text = std::format("{}   {} HP",terra::materials[id].name,Universe::MaxHealth(Cell(id)));
        materials->items.Emplace(xx::StringU8ToU32(text));
    }
    materials->InitEnd(0);
    materials->Make<xx::Label>()->Init(7, {179,18}, .5f, 14, Theme::cyan, 1.5f).SetText("▼");
    game.theme.Button(*panel, {718,28}, {88,36}, "提交", true).onClicked = std::move(submit);
}

void TestRoom::Fill() {
    if (planet) return planet->Fill(world);
    captions.clear();
    if (materials->selectedIndex == 0) {
        world.FillTreasureRoom();
        current->SetText("当前  双层珍宝");
        for (int y = 0; y < world.size.y; ++y) for (int x = 0; x < world.size.x; ++x) {
            auto kind = world.Get(x,y);
            if (!HasTreasure(kind)) continue;
            auto& caption = captions.emplace_back(x,y);
            caption.name.SetEx(xx::GameBase::instance->uiDefaults.font, terra::materials[kind].name,
                               {}, 16, Theme::text).SetColorMult(1.45f);
        }
        return;
    }
    auto material = Cell(terra::Surface + materials->selectedIndex - 1);
    world.FillRoom(material);
    current->SetText(std::format("当前  {}",terra::materials[material].name));
}

void TestRoom::PrepareCaptions(xx::Camera const& camera) {
    std::erase_if(captions, [&](auto const& c) { return world.Get(c.x,c.y) == vacuum; });
    // Keep the fitted room at the original 16 px caption size (48 px cells),
    // then scale the caption with the same on-screen tile size as the camera.
    float scale = camera.scale * Universe::tile / 48.f;
    for (auto& c : captions) {
        auto pos = camera.ToScreenPos(xx::XY{c.x+.5f, c.y+1.33f} * Universe::tile);
        if (c.name.pos == pos && c.name.scale.x == scale) continue;
        c.name.pos = pos;
        c.name.scale = scale;
        c.name.SyncDraw();
    }
}

void TestRoom::DrawCaptions() const {
    for (auto const& c : captions) c.name.DrawCached();
}

bool TestRoom::UsingControls(xx::XY mouse) const {
    return (materials && materials->IsOpen()) || panel->PosInArea(mouse);
}

void TestRoom::ScrollList(double steps) {
    if (!materials || !materials->IsOpen()) return;
    auto& list = materials->RefPopupScrollView();
    list.UpdateContentPosition(list.children[0]->position.AddY(3 * materials->size.y * steps));
}

} // namespace terra_star
