#include "scene_planet_repository.h"

#include "scene_menu.h"
#include "scene_planet_editor.h"
#include "xx_time.h"

#include <algorithm>
#include <cmath>

namespace terra_star {
namespace {

constexpr int side = PlanetDesign::side;
constexpr int thumbSize = 64;

xx::RGBA8 PreviewColor(Cell cell, float light = 1.f) {
    if (cell == vacuum) return {};
    auto& m = terra::materials[cell];
    float mix = HasTreasure(cell) ? .85f : .28f;
    auto channel = [&](int shift) {
        float v = std::lerp(float((m.base >> shift) & 255), float((m.accent >> shift) & 255), mix);
        return uint8_t(std::clamp(v * light, 0.f, 255.f));
    };
    return {channel(16), channel(8), channel(0), 255};
}

xx::Shared<xx::Texture> RenderThumbnail(PlanetDesign const& design) {
    Universe::Cells cells;
    design.Render(cells);
    std::vector<xx::RGBA8> pixels(thumbSize * thumbSize);
    constexpr int stride = side / thumbSize;
    for (int y = 0; y < thumbSize; ++y) {
        for (int x = 0; x < thumbSize; ++x) {
            int sx = x * stride + stride / 2;
            int sy = y * stride + stride / 2;
            // Skip the protected launch pad so it does not become a transparent hole.
            if (sx >= side / 2 - 2 && sx < side / 2 + 2 && sy >= side / 2 - 2 && sy < side / 2 + 2) sx += stride;
            auto cell = cells[Universe::Index(std::min(sx, side - 1), sy)];
            if (cell == vacuum) {
                pixels[y * thumbSize + x] = {};
                continue;
            }
            float light = 1.14f - .00094f * (sx + sy);
            pixels[y * thumbSize + x] = PreviewColor(cell, light);
        }
    }
    auto texture = xx::MakeShared<xx::Texture>();
    *texture = xx::LoadTexture(pixels.data(), thumbSize, thumbSize, xx::TextureFormat::RGBA8);
    texture->SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
    return texture;
}

xx::Shared<xx::Label> AddText(xx::Node& parent, int64_t z, xx::XY pos, std::string_view text,
                              float size, xx::RGBA8 color, xx::XY anchor = {0, .5f}) {
    auto label = parent.Make<xx::Label>();
    label->Init(z, pos, anchor, size, color, 1.55f).SetText(text);
    return label;
}

} // namespace

struct ScenePlanetRepository::Tile final : xx::ButtonBase {
    ScenePlanetRepository* scene{};
    int id{};
    xx::Shared<xx::Texture> thumbnail;

    int32_t OnMouseDown(int32_t button) override {
        if (button == GLFW_MOUSE_BUTTON_RIGHT) {
            if (enabled && IsShown() && scene) scene->SelectTile(id);
            return 1;
        }
        return xx::ButtonBase::OnMouseDown(button);
    }

    void Draw() override {
        auto& q = xx::GameBase::instance->Quad();
        float s = worldScale.x;
        if (selected)
            q.DrawRoundRect(worldMinXY, worldSize, 8 * s, {17, 58, 92, 235}, 2 * s, Theme::gold, 0);
        else if (focused)
            q.DrawRoundRect(worldMinXY, worldSize, 8 * s, {10, 34, 58, 190}, 1.5f * s, {79, 140, 178, 190}, 0);
        if (thumbnail && thumbnail->texture) {
            auto* tex = thumbnail.pointer;
            auto center = worldMinXY + xx::XY{worldSize.x * .5f, 46 * s};
            q.Draw(tex, tex->Rect(), center, .5f, 76 * s / tex->size.x);
        }
    }
};

void ScenePlanetRepository::Init() {
    game.planetEditor.reset();
    selectedId = game.planetId;
    try {
        PlanetRepository::SeedPlaceholders(game.session.directory);
    } catch (std::exception const& e) {
        game.CoutN(e.what());
    }
    ReloadEntries();
    Layout();
    ResetClock();
}

void ScenePlanetRepository::ReloadEntries() {
    entries = PlanetRepository::List(game.session.directory);
}

void ScenePlanetRepository::OnEscape() {
    if (overlay) {
        CloseOverlay();
        return;
    }
    SwitchTo<SceneMenu>();
}

void ScenePlanetRepository::OnMouseWheel(double, double steps) {
    if (overlay || !scroll || scroll->children.Empty()) return;
    scroll->UpdateContentPosition(scroll->children[0]->position + xx::XY{0, float(steps) * 96.f});
}

void ScenePlanetRepository::Layout() {
    scale = Theme::Scale(game.windowSize);
    pageW = game.windowSize.x / scale;
    pageH = game.windowSize.y / scale;
    if (overlay) CloseOverlay();
    game.session.view.PrepareBackdrop(game.windowSize);
    BuildPage();
}

void ScenePlanetRepository::BuildPage() {
    float oldScroll{};
    if (scroll && !scroll->children.Empty()) oldScroll = scroll->children[0]->position.y;
    scroll = nullptr;
    overlayPanel = nullptr;
    tiles.clear();
    ui.Emplace()->InitRoot(scale);
    auto& root = *ui;

    constexpr float margin = 20, barTop = 20, barH = 72;
    float barW = pageW - margin * 2;
    auto& bar = game.theme.Panel(root, {pageW * .5f, barTop + barH * .5f}, {barW, barH});
    AddText(bar, 3, {28, 37}, "星球仓库", 27, Theme::cyan);
    countLabel = AddText(bar, 3, {166, 39}, std::format("共 {} 颗星球  ·  按尺寸等级分类", entries.size()),
                         15, Theme::muted);
    game.theme.Button(bar, {barW - 200, 36}, {112, 40}, "新建", true, 18).onClicked = [this] { pendingNew = true; };
    game.theme.Button(bar, {barW - 76, 36}, {112, 40}, "返回菜单", false, 17).onClicked = [this] {
        SwitchTo<SceneMenu>();
    };

    float scrollTop = barTop + barH + 14;
    float viewW = pageW - margin * 2;
    float viewH = pageH - scrollTop - margin;
    constexpr float tileW = 128, tileH = 126, gapX = 12, gapY = 10;
    int columns = std::max(1, int((viewW - 32 + gapX) / (tileW + gapX)));

    std::array<std::vector<PlanetEntry const*>, PlanetRepository::tierCount> groups;
    for (auto const& entry : entries) {
        int tier = PlanetRepository::TierForRadius(entry.recipe.radius);
        groups[tier].push_back(&entry);
    }
    std::array<int, PlanetRepository::tierCount> groupRows{};
    for (int tier = 0; tier < PlanetRepository::tierCount; ++tier) {
        auto& group = groups[tier];
        std::sort(group.begin(), group.end(), [](PlanetEntry const* a, PlanetEntry const* b) {
            if (a->recipe.type != b->recipe.type) return a->recipe.type < b->recipe.type;
            return a->id < b->id;
        });
        groupRows[tier] = group.empty() ? 0 : (int(group.size()) + columns - 1) / columns;
    }

    float contentH = 8;
    for (int tier = 0; tier < PlanetRepository::tierCount; ++tier) {
        contentH += 44;
        contentH += groupRows[tier] ? groupRows[tier] * (tileH + gapY) + 6 : 44;
        contentH += 10;
    }
    contentH += 8;
    float contentW = viewW;

    auto& sv = *root.Make<xx::ScrollView>();
    scroll = &sv;
    sv.Init(10, {margin, scrollTop}, 0, 1, {viewW, viewH}, {contentW, contentH}, game.uiDefaults.scrollView);
    sv.SetMouseWheelSpeed(0);
    sv.SetHorizontalScrollBarEnabled(false);
    sv.SetVerticalScrollBarEnabled(true);

    auto& rows = *sv.MakeContent<xx::Node>();
    rows.Init(12, {}, 0, 1, {contentW, contentH});

    float y = 8;
    for (int tier = 0; tier < PlanetRepository::tierCount; ++tier) {
        auto const& group = groups[tier];
        AddText(rows, 12, {18, y + 22}, PlanetRepository::TierTitle(tier), 19, Theme::cyan);
        AddText(rows, 12, {contentW - 18, y + 22}, std::format("{} 颗", group.size()), 15, Theme::muted, {1, .5f});
        y += 44;
        if (group.empty()) {
            AddText(rows, 12, {18, y + 18}, "暂无星球", 15, Theme::muted);
            y += 44;
        } else {
            float rowWidth = columns * tileW + (columns - 1) * gapX;
            float startX = (contentW - rowWidth) * .5f;
            for (size_t i = 0; i < group.size(); ++i) {
                int col = int(i) % columns;
                int row = int(i) / columns;
                float left = startX + col * (tileW + gapX);
                float top = y + row * (tileH + gapY);
                auto const& entry = *group[i];
                auto& tile = *rows.Make<Tile>();
                tile.scene = this;
                tile.id = entry.id;
                tile.thumbnail = Thumbnail(entry);
                tile.Init(13, {left + tileW * .5f, top + tileH * .5f}, .5f, {tileW, tileH});
                tile.onClicked = [this, id = entry.id] { SelectTile(id); };
                if (entry.id == selectedId) tile.selected = true;
                tiles[entry.id] = &tile;
                auto label = tile.Make<xx::Label>();
                label->Init(14, {tileW * .5f, 104}, {.5f, .5f}, 15, Theme::text, 1.45f)
                    .SetText(PlanetRepository::Name(entry.recipe, entry.id));
            }
            y += groupRows[tier] * (tileH + gapY) + 6;
        }
        y += 10;
    }
    if (oldScroll != 0) sv.UpdateContentPosition({0, oldScroll});
}

void ScenePlanetRepository::SelectTile(int id) {
    selectedId = id;
    for (auto& [tileId, node] : tiles)
        if (node) node->selected = tileId == id;
    auto it = tiles.find(id);
    if (it != tiles.end() && it->second) {
        menuAnchorMin = it->second->worldMinXY;
        menuAnchorMax = it->second->worldMaxXY;
    }
    pendingMenuId = id;
}

xx::Shared<xx::Texture> ScenePlanetRepository::Thumbnail(PlanetEntry const& entry) {
    auto path = PlanetRepository::FilePath(game.session.directory, entry.id);
    std::error_code ec;
    auto modified = std::filesystem::last_write_time(path, ec);
    auto it = game.planetThumbnails.find(entry.id);
    if (it != game.planetThumbnails.end() && it->second.texture && !ec && it->second.modified == modified)
        return it->second.texture;
    try {
        auto design = PlanetDesign::Load(path);
        auto texture = RenderThumbnail(design);
        game.planetThumbnails[entry.id] = {modified, texture};
        return texture;
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        game.planetThumbnails.erase(entry.id);
        return {};
    }
}

void ScenePlanetRepository::CloseOverlay() {
    if (overlay) xx::GameBase::instance->RemoveUIModal(overlay.pointer);
    overlay.Reset();
    overlayPanel = nullptr;
    overlayKind = OverlayKind::None;
    for (auto& b : newTypeButtons) b = nullptr;
    for (auto& b : newTierButtons) b = nullptr;
}

void ScenePlanetRepository::OpenTileMenu(int id) {
    auto it = std::find_if(entries.begin(), entries.end(), [id](PlanetEntry const& e) { return e.id == id; });
    if (it == entries.end()) return;
    CloseOverlay();
    overlay.Emplace()->InitRoot(scale);
    overlay->Resize(game.windowSize * .5f, scale);
    auto& backdrop = *overlay->Make<xx::ButtonBase>();
    backdrop.Init(1, {}, .5f, {pageW, pageH});
    backdrop.onClicked = [this] {
        if (!overlayPanel || !overlayPanel->PosInArea(game.mousePos)) pendingCloseOverlay = true;
    };
    constexpr float menuW = 176, menuH = 128;
    auto centerPx = game.windowSize * .5f;
    auto toLocal = [&](xx::XY p) { return (p - centerPx) / scale; };
    auto minL = toLocal(menuAnchorMin), maxL = toLocal(menuAnchorMax);
    float left = std::clamp(maxL.x - 28.f, -pageW * .5f + 8.f, pageW * .5f - 8.f - menuW);
    float top = std::clamp(maxL.y + 4.f, -pageH * .5f + 8.f, pageH * .5f - 8.f - menuH);
    auto& panel = game.theme.Panel(*overlay, {left + menuW * .5f, top + menuH * .5f}, {menuW, menuH});
    overlayPanel = &panel;
    AddText(panel, 3, {16, 26}, PlanetRepository::Name(it->recipe, id), 15, Theme::muted);
    game.theme.Button(panel, {menuW * .5f, 64}, {144, 34}, "编辑", true, 17).onClicked = [this, id] {
        pendingEditId = id;
    };
    game.theme.Button(panel, {menuW * .5f, 102}, {144, 34}, "删除", false, 17).onClicked = [this, id] {
        pendingDeleteId = id;
    };
    overlayKind = OverlayKind::Menu;
    xx::GameBase::instance->PushUIModal(overlay);
}

void ScenePlanetRepository::OpenNewDialog() {
    CloseOverlay();
    newType = 0;
    newTier = 2;
    newSeed = float(1 + int(xx::NowEpoch10m() % uint64_t(PlanetRecipe::maxSeed)));
    newVeins = 100;
    newCaves = 100;
    overlay.Emplace()->InitRoot(scale);
    overlay->Resize(game.windowSize * .5f, scale);
    auto& backdrop = *overlay->Make<xx::ButtonBase>();
    backdrop.Init(1, {}, .5f, {pageW, pageH});
    backdrop.onClicked = [this] {
        if (!overlayPanel || !overlayPanel->PosInArea(game.mousePos)) pendingCloseOverlay = true;
    };
    auto& panel = game.theme.Panel(*overlay, {}, {452, 548});
    overlayPanel = &panel;
    auto& form = panel.Make<xx::Node>()->Init(2, {28, 0});

    AddText(form, 3, {0, 38}, "新建星球", 26, Theme::text);
    AddText(form, 3, {396, 40}, "进入编辑器前选择基础参数", 14, Theme::muted, {1, .5f});
    AddText(form, 3, {0, 92}, "星球类型", 19, Theme::cyan);
    for (int i = 0; i < int(newTypeButtons.size()); ++i) {
        newTypeButtons[i] = &game.theme.Button(form, {30.5f + 67 * i, 136}, {61, 35}, Body::names[i], false, 15);
        newTypeButtons[i]->onClicked = [this, i] {
            newType = i;
            MarkNewChoices();
        };
    }
    AddText(form, 3, {0, 190}, "尺寸等级", 19, Theme::cyan);
    for (int i = 0; i < int(newTierButtons.size()); ++i) {
        newTierButtons[i] = &game.theme.Button(form, {42.f + 78 * i, 234}, {72, 36},
            std::format("{} · {}格", i + 1, PlanetRepository::tierRadii[i]), false, 14);
        newTierButtons[i]->onClicked = [this, i] {
            newTier = i;
            MarkNewChoices();
        };
    }
    AddText(form, 3, {0, 272}, "等级越高星球半径越大，进入编辑器后仍可微调", 14, Theme::muted);

    auto changed = [] {};
    auto& slider = game.uiDefaults.slider;
    newRows[0].Init(form, 312, "地形种子", newSeed, {1, PlanetRecipe::maxSeed, 1}, slider, changed);
    newRows[1].Init(form, 348, "矿脉丰度", newVeins, {0, 200, 1}, slider, changed, "%");
    newRows[2].Init(form, 384, "洞穴密度", newCaves, {0, 200, 1}, slider, changed, "%");
    AddText(form, 3, {0, 430}, "确认后将在星球仓库新建一颗星球并进入编辑", 14, Theme::muted);
    game.theme.Button(form, {104, 486}, {164, 44}, "取消", false, 18).onClicked = [this] {
        pendingCloseOverlay = true;
    };
    game.theme.Button(form, {288, 486}, {164, 44}, "确认", true, 18).onClicked = [this] {
        pendingConfirmNew = true;
    };
    MarkNewChoices();
    overlayKind = OverlayKind::New;
    xx::GameBase::instance->PushUIModal(overlay);
}

void ScenePlanetRepository::MarkNewChoices() {
    auto mark = [this](auto& buttons, int selected) {
        for (int i = 0; i < int(buttons.size()); ++i) {
            if (!buttons[i]) continue;
            auto& button = *buttons[i];
            bool sel = i == selected;
            if (button.selected == sel) continue;
            button.selected = sel;
            button.SetDefaults(sel ? game.theme.primary : game.uiDefaults.labelButton).Commit();
        }
    };
    mark(newTypeButtons, newType);
    mark(newTierButtons, newTier);
}

bool ScenePlanetRepository::BeginFrame() {
    if (pendingCloseOverlay) {
        pendingCloseOverlay = false;
        CloseOverlay();
    }
    if (pendingMenuId) {
        int id = pendingMenuId;
        pendingMenuId = 0;
        OpenTileMenu(id);
    }
    if (pendingNew) {
        pendingNew = false;
        OpenNewDialog();
    }
    if (pendingEditId) {
        int id = pendingEditId;
        pendingEditId = 0;
        CloseOverlay();
        OpenEditor(id);
        return false;
    }
    if (pendingDeleteId) {
        int id = pendingDeleteId;
        pendingDeleteId = 0;
        CloseOverlay();
        ShowDeleteDialog(id);
    }
    if (pendingConfirmNew) {
        pendingConfirmNew = false;
        CloseOverlay();
        CreateNewPlanet();
        return false;
    }
    if (needsRefresh) {
        needsRefresh = false;
        ReloadEntries();
        BuildPage();
    }
    return true;
}

void ScenePlanetRepository::OpenEditor(int id) {
    game.planetId = id;
    game.planetEditor.reset();
    SwitchTo<ScenePlanetEditor>();
}

void ScenePlanetRepository::CreateNewPlanet() {
    int id = PlanetRepository::NextId(game.session.directory);
    PlanetDesign design;
    design.recipe.type = std::clamp(newType, 0, int(std::size(Body::names)) - 1);
    design.recipe.radius = PlanetRepository::tierRadii[std::clamp(newTier, 0, PlanetRepository::tierCount - 1)];
    design.recipe.seed = std::clamp(int(std::lround(newSeed)), 1, PlanetRecipe::maxSeed);
    design.recipe.veins = std::clamp(int(std::lround(newVeins)), 0, 200);
    design.recipe.caves = std::clamp(int(std::lround(newCaves)), 0, 200);
    try {
        design.Save(PlanetRepository::FilePath(game.session.directory, id));
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.Show(game.theme, "新建失败", "无法写入星球文件，请检查磁盘和目录权限");
        return;
    }
    game.planetId = id;
    game.planetEditor.reset();
    SwitchTo<ScenePlanetEditor>();
}

void ScenePlanetRepository::ShowDeleteDialog(int id) {
    auto it = std::find_if(entries.begin(), entries.end(), [id](PlanetEntry const& e) { return e.id == id; });
    if (it == entries.end()) return;
    auto name = PlanetRepository::Name(it->recipe, id);
    dialog.Show(game.theme, "删除星球？", std::format("将删除星球 {}，此操作不可撤销", name), "删除",
                [this, id] { DeletePlanet(id); });
}

void ScenePlanetRepository::DeletePlanet(int id) {
    std::error_code ec;
    bool removed = std::filesystem::remove(PlanetRepository::FilePath(game.session.directory, id), ec);
    if (!removed || ec) {
        game.CoutN(ec ? ec.message().c_str() : "planet file missing");
        dialog.Show(game.theme, "删除失败", "无法删除星球文件，请检查磁盘和目录权限");
        return;
    }
    game.planetThumbnails.erase(id);
    if (game.planetId == id) game.planetId = 0;
    if (selectedId == id) selectedId = 0;
    needsRefresh = true;
}

void ScenePlanetRepository::DrawContent() {
    game.session.view.DrawBackdrop();
}

void ScenePlanetRepository::DrawOverlay() {
    if (!overlay) return;
    auto& g = *xx::GameBase::instance;
    g.Quad().DrawRoundRect({}, g.windowSize, 0, {0, 0, 0, overlayKind == OverlayKind::New ? uint8_t(168) : uint8_t(72)}, 0, {}, 0);
    g.DrawNode(overlay);
}

} // namespace terra_star
