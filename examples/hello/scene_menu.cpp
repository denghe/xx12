#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_ui_basic.h"
#include "scene_ui_views.h"
#include "scene_ui_window.h"

void SceneMenu::Init() {
	ui.Emplace()->InitRoot(gg.scale);
	ui->Make<xx::Label>()->Init(1, gg.size_2.AddY(-220), 0.5f, 48).SetText("Main Menu");

	auto& btnBasic = ui->Make<xx::LabelButton>()->Init(2, gg.size_2.AddY(-70), 0.5f, 24, { 460, 56 }, "UI Basic (Button/Input/Slider/DD)");
	btnBasic.onClicked = [] { gg.SwitchScene<SceneUIBasic>(); };

	auto& btnViews = ui->Make<xx::LabelButton>()->Init(2, gg.size_2.AddY(10), 0.5f, 24, { 460, 56 }, "UI Views (Scroll/Log/Color)");
	btnViews.onClicked = [] { gg.SwitchScene<SceneUIViews>(); };

	auto& btnWin = ui->Make<xx::LabelButton>()->Init(2, gg.size_2.AddY(90), 0.5f, 24, { 460, 56 }, "UI Window (Window + Controls)");
	btnWin.onClicked = [] { gg.SwitchScene<SceneUIWindow>(); };

	ui->Make<xx::Label>()->Init(1, gg.size_2.AddY(260), 0.5f, 17).SetText("Esc: Exit from main menu");
}

void SceneMenu::Draw() {
	gg.DrawNode(ui);
}

void SceneMenu::OnResize(bool modeChanged_) {
	ui->Resize(gg.scale);
}
