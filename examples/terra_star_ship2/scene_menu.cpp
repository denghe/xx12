#include "scene_menu.h"
#include "scene_mining.h"
#include "scene_ship_lab.h"

namespace terra_star {

void SceneMenu::Init() {
    ui.Emplace()->InitRoot();
    Layout();
    ship.atlas = game.shipAtlas;
    ship.tuning = game.saved;
    ship.Reset();
    Theme::Label(*ui, {0,-246}, "TERRA STAR SHIP", 64, Theme::text, .5f);
    if (!ship.atlas) {
        Theme::Label(*ui, {}, game.session.view.stars.texture ? "miner07-blender.png 素材缺失或损坏"
                         : "terra_star_ship2.bc6h 素材缺失或损坏", 18, Theme::gold, .5f);
    } else {
        game.theme.Button(*ui, {0,77}, {352,58}, "开始采矿", true, 22).onClicked = [this] { SwitchTo<SceneMining>(); };
        game.theme.Button(*ui, {0,150}, {352,58}, "测试房", false, 20).onClicked = [this] { SwitchTo<SceneTestRoom>(); };
        game.theme.Button(*ui, {0,223}, {352,58}, "钻头与尾焰调节", false, 20).onClicked = [this] {
            game.shipLabReturnToMining = false;
            SwitchTo<SceneShipLab>();
        };
    }
    Theme::Label(*ui, {0,299}, "Esc   退出", 17, Theme::muted, .5f);
    ResetClock();
}

void SceneMenu::Layout() {
    ui->Resize(game.windowSize*.5f, Theme::Scale(game.windowSize));
    shipCenter = ui->worldMinXY + xx::XY{0,-76} * ui->scale;
    previewArea = xx::XY{548,222} * ui->scale;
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
