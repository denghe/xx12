#include "pch.h"
#include "game.h"
#include "scene_menu.h"

void SceneMenu::Init() {
	ui.Emplace()->InitRoot(gg.scale);
	ui->Make<xx::Label>()->Init(1, { gg.p5.x, gg.p5.y - 290 }, gg.a5, 48).SetText("Main Menu");
	ui->Make<xx::Label>()->Init(1, { gg.p5.x, gg.p5.y + 350 }, gg.a5, 17).SetText("Esc: Exit from main menu");
}

void SceneMenu::Draw() {
	gg.DrawNode(ui);
}

void SceneMenu::OnResize(bool modeChanged_) {
	ui->Resize(gg.scale);
}
