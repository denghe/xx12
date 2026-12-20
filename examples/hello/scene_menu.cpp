#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_ui_basic.h"
#include "scene_ui_views.h"
#include "scene_ui_window.h"
#include "scene_bmtext_bench.h"

void SceneMenu::Init() {
	ui.Emplace()->InitRoot(gg.scale);
	auto& title = *ui->Make<xx::Label>();
	title.screenAnchor = xx::ScreenAnchor::Center;
	title.Init(1, { 0, -240 }, 0.5f, 48).SetText("Main Menu");

	auto addButton = [&](float offsetY, std::string_view text, auto&& onClick) {
		auto& btn = *ui->Make<xx::LabelButton>();
		btn.screenAnchor = xx::ScreenAnchor::Center;
		btn.Init(2, { 0, offsetY }, 0.5f, 24, { 460, 56 }, text).onClicked = std::forward<decltype(onClick)>(onClick);
	};
	addButton(-110, "UI Basic (Button/Input/Slider/DD)", [] { gg.SwitchScene<SceneUIBasic>(); });
	addButton(-30, "UI Views (Scroll/Log/Color)", [] { gg.SwitchScene<SceneUIViews>(); });
	addButton(50, "UI Window (Window + Controls)", [] { gg.SwitchScene<SceneUIWindow>(); });
	addButton(130, "BMText Stress (All Chars x100)", [] { gg.SwitchScene<SceneBMTextBench>(); });

	auto& hint = *ui->Make<xx::Label>();
	hint.screenAnchor = xx::ScreenAnchor::BottomCenter;
	hint.Init(1, { 0, -40 }, 0.5f, 17).SetText("Esc: Exit from main menu");
}
