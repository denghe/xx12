#include "scene_ship_lab.h"
#include "scene_menu.h"
#include "scene_mining.h"

namespace terra_star {
namespace {
constexpr float panelWidth = 452;
constexpr terra::Cell samples[]{terra::Dirt, terra::Cell(terra::firstRock), terra::Cell(terra::firstMetal),
                                terra::Cell(terra::firstGem), terra::Cell(terra::firstCrystal)};
}

void SceneShipLab::Init() {
    fromMining = game.shipLabReturnToMining;
    // The preview ship owns the draft. Only Save publishes it to the other scenes.
    ship.tuning = game.saved;
    ship.atlas = game.shipAtlas;
    ship.Reset();
    ui.Emplace()->InitRoot();
    BuildPanel();
    BuildPreview();
    Sync("已保存");
    Layout();
    ResetClock();
}

void SceneShipLab::BuildPanel() {
    auto& panel = game.theme.Panel(*ui, {panelWidth*.5f,360}, {panelWidth,696});
    auto& form = panel.Make<xx::Node>()->Init(2, {28,0});
    Theme::Label(form, {0,38}, "钻头与尾焰调节", 26);
    status = Theme::Label(form, {396,38}, "", 16, Theme::muted, {1,.5f});
    float y = 48;
    std::string_view group;
    for (size_t i = 0; i < rows.size(); ++i) {
        auto& def = settings[i];
        bool drill = def.group == "钻头";
        if (group != def.group) {
            group = def.group;
            y += 41;
            Theme::Label(form, {0,y}, group, 19, drill ? Theme::gold : Theme::cyan);
        }
        y += 31;
        auto& slot = def.get(ship.tuning);
        rows[i].Init(form, y, def.caption, slot, def.range, drill ? game.theme.drill : game.uiDefaults.slider,
            [this, movedEnd = &slot == &ship.tuning.exhaust.tailFadeEnd] {
                ship.tuning.FixFadeRange(movedEnd);
                Sync("未保存");
            });
    }
    auto& theme = game.theme;
    theme.Button(form, {45,653}, {90,42}, "保存", true).onClicked = [this] { Save(); };
    theme.Button(form, {147,653}, {90,42}, "还原").onClicked = [this] {
        ship.tuning = game.saved;
        Sync("已还原");
    };
    theme.Button(form, {249,653}, {90,42}, "默认").onClicked = [this] {
        ship.tuning = {};
        Sync("默认参数 / 未保存");
    };
    theme.Button(form, {351,653}, {90,42}, "返回").onClicked = [this] { OnEscape(); };
}

void SceneShipLab::BuildPreview() {
    preview = ui->Make<xx::Node>();
    preview->Init();
    Theme::Label(*preview, {0,55}, "MINER 07   /   实时预览", 24, Theme::text, .5f);
    auto& controls = preview->Make<xx::Node>()->Init(2, {-198,0});
    speedRow.Init(controls, 453, "预览速度", previewSpeed, {0,100,1}, game.uiDefaults.slider, {}, "%");
    auto& stats = game.theme.Panel(*preview, {0,590}, {476,166});
    Theme::Label(stats, {24,33}, "原地钻进预计耗时", 19, Theme::text);
    dps = Theme::Label(stats, {452,33}, "", 18, Theme::gold, {1,.5f});
    for (size_t i = 0; i < times.size(); ++i) {
        float x = 62.f + i*88.f;
        Theme::Label(stats, {x,84}, std::format("{} HP", Universe::MaxHealth(samples[i])), 16, Theme::muted, .5f);
        times[i] = Theme::Label(stats, {x,120}, "", 20, Theme::cyan, .5f);
    }
}

void SceneShipLab::Sync(std::string_view message) {
    for (auto& row : rows) row.Sync();
    status->SetText(message);
    auto& drill = ship.tuning.drill;
    if (displayedDamage == drill.damage && displayedRate == drill.hitsPerSecond) return;
    displayedDamage = int(drill.damage);
    displayedRate = int(drill.hitsPerSecond);
    dps->SetText(std::format("每秒伤害  {}", displayedDamage * displayedRate));
    for (size_t i = 0; i < times.size(); ++i) {
        int ticks = drill.TicksToBreak(Universe::MaxHealth(samples[i]));
        times[i]->SetText(std::format("{:.2f}s", ticks * SimulationClock::step));
    }
}

void SceneShipLab::Save() {
    try {
        game.settingsDb.SaveShip(ship.tuning);
        game.saved = ship.tuning;
        status->SetText("已保存");
    } catch (std::exception const& e) {
        game.CoutN(e.what());
        dialog.Show(game.theme, "保存失败", "请检查磁盘和目录权限。");
    }
}

void SceneShipLab::OnEscape() {
    if (fromMining) {
        game.shipLabReturnToMining = false;
        SwitchTo<SceneMining>();
    } else {
        SwitchTo<SceneMenu>();
    }
}

bool SceneShipLab::BeginFrame() {
    if (game.keyboard[GLFW_KEY_GRAVE_ACCENT].Once()) {
        OnEscape();
        return false;
    }
    return true;
}

void SceneShipLab::Layout() {
    auto scale = Theme::Scale(game.windowSize);
    auto size = game.windowSize / scale;
    float width = size.x - panelWidth - 16;
    preview->position = {panelWidth + width*.5f, 0};
    ui->Resize({16*scale,(game.windowSize.y - 720*scale)*.5f}, scale);
    previewCenter = preview->worldMinXY + xx::XY{0,256}*scale;
    previewArea = xx::XY{width-56,330}*scale;
    game.session.view.PrepareBackdrop(game.windowSize);
}

void SceneShipLab::PrepareFrame(double fraction) {
    ship.PreparePreview(previewCenter, previewArea, previewSpeed*.01f, fraction);
}

void SceneShipLab::DrawContent() {
    auto& view = game.session.view;
    view.DrawBackdrop();
    view.DrawExhaust(ship.exhaust);
    ship.Draw(view.shipDetail, view.noise);
}

} // namespace terra_star
