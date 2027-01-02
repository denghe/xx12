#include "scene_menu.h"
#include "scene_map_manager.h"
#include "scene_mining.h"
#include "scene_planet_repository.h"

namespace terra_star {

void SceneMenu::Init() {
    try {
        game.EnsureActiveMapSession();
        if (!game.session.ready && !game.session.Loading()
            && std::filesystem::exists(game.session.directory / "data.mdb"))
            game.session.Start();
    } catch (std::exception const& e) {
        game.CoutN(e.what());
    }
    ui.Emplace()->InitRoot();
    Layout();
    ship.atlas = game.shipAtlas;
    ship.tuning = game.saved;
    ship.Reset();
    Theme::Label(*ui, {0,-270}, "TERRA STAR SHIP 3", 48, Theme::text, .5f);
    if (!ship.atlas) {
        Theme::Label(*ui, {}, game.session.view.stars.texture ? "miner07-blender.png 素材缺失或损坏"
                         : "terra_star_ship3.bc7 素材缺失或损坏", 18, Theme::gold, .5f);
    } else {
        game.theme.Button(*ui, {0,26}, {352,52}, "开始采矿", true, 22).onClicked = [this] { SwitchTo<SceneMining>(); };
        game.theme.Button(*ui, {0,104}, {352,52}, "测试房", false, 20).onClicked = [this] { SwitchTo<SceneTestRoom>(); };
        game.theme.Button(*ui, {0,182}, {352,52}, "星球编辑器", false, 20).onClicked = [this] { SwitchTo<ScenePlanetRepository>(); };
        game.theme.Button(*ui, {0,260}, {352,52}, "地图管理", false, 20).onClicked = [this] { SwitchTo<SceneMapManager>(); };
    }
    float scale = Theme::Scale(game.windowSize);
    float pageW = game.windowSize.x / scale, pageH = game.windowSize.y / scale;
    exitHint = Theme::Label(*ui, {-pageW * .5f + 24.f, pageH * .5f - 24.f}, "Esc   退出", 17, Theme::muted, {0, .5f});
    ResetClock();
}

void SceneMenu::Layout() {
    float scale = Theme::Scale(game.windowSize);
    float pageW = game.windowSize.x / scale, pageH = game.windowSize.y / scale;
    if (exitHint) exitHint->position = {-pageW * .5f + 24.f, pageH * .5f - 24.f};
    ui->Resize(game.windowSize*.5f, scale);
    shipCenter = ui->worldMinXY + xx::XY{0,-116} * ui->scale;
    previewArea = xx::XY{548,198} * ui->scale;
    game.session.view.PrepareBackdrop(game.windowSize);
}

void SceneMenu::PrepareFrame(double fraction) {
    ship.PreparePreview(shipCenter, previewArea, 1.f, fraction);
}

void SceneMenu::DrawContent() {
    auto& view = game.session.view;
    if (view.stars.texture) view.DrawBackdrop();
    if (ship.atlas) {
        view.DrawExhaust(ship.exhaust);
        ship.Draw(view.shipDetail, view.noise);
    }
}

} // namespace terra_star
