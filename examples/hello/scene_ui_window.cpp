#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_ui_window.h"

void SceneUIWindow::Init() {
	ui.Emplace()->InitRoot(gg.scale);

	ui->Make<xx::Label>()->Init(1, { 40, 30 }, 0, 32).SetText("UI Window: Window (Drag / Resize / Min / Max / Close)");
	auto& escHint = *ui->Make<xx::Label>();
	escHint.screenAnchor = xx::ScreenAnchor::BottomLeft;
	escHint.Init(1, { 40, -36 }, 0, 16).SetText("Esc: Back to Main Menu");

	auto& back = *ui->Make<xx::LabelButton>();
	back.screenAnchor = xx::ScreenAnchor::TopRight;
	back.Init(2, { -40, 30 }, { 1, 0 }, 20, "Back").onClicked = [] { gg.SwitchScene<SceneMenu>(); };

	// 8. Window A with controls inside
	auto& win1 = ui->Make<xx::Window>()->Init(10, { 80, 110 }, 0, { 460, 340 }, "Controls Window");
	auto& c1 = win1.MakeContent<xx::Node>();
	auto z1 = win1.RefContent().z + 1;
	c1->Init(z1, {}, 0, 1, win1.RefContent().size);
	auto& lbl1 = c1->Make<xx::Label>()->Init(z1 + 1, { 20, 20 }, 0, 20).SetText("Inside Window 1:");
	auto& ti1 = c1->Make<xx::TextInput>()->Init(z1 + 2, { 20, 56 }, 0, { 320, 38 }, 20);
	ti1.SetPlaceholder("Input inside window...");
	auto& s1 = c1->Make<xx::Slider>()->Init(z1 + 2, { 20, 112 }, 0, { 320, 30 }, 0.35);
	s1.insetLeft = s1.insetRight = 10.f;
	s1.FillTrans();
	s1.callbackWhenBlockMoving = true;
	s1.onChanged = [&lbl1](double v) {
		lbl1.SetText(std::format("Inside Window 1: {:.2f}", v));
	};
	auto& b1 = c1->Make<xx::LabelButton>()->Init(z1 + 2, { 20, 160 }, 0, 18, "Ping");
	b1.onClicked = [&lbl1] { lbl1.SetText("Inside Window 1: Ping!"); };

	// Window B with a LogView inside
	auto& win2 = ui->Make<xx::Window>()->Init(20, { 600, 150 }, 0, { 440, 360 }, "Log Window");
	auto& c2 = win2.MakeContent<xx::Node>();
	auto z2 = win2.RefContent().z + 1;
	c2->Init(z2, {}, 0, 1, win2.RefContent().size);
	auto lv = c2->Make<xx::LogView>();
	lv->Init(z2 + 1, { 12, 12 }, 0, 1, { 390, 260 }, 200);
	for (int i = 0; i < 12; ++i) {
		lv->Text(std::format("[{:02d}] Window log line", i + 1), 16.f, 22.f);
	}

	auto& spawn = *ui->Make<xx::LabelButton>();
	spawn.screenAnchor = xx::ScreenAnchor::BottomLeft;
	spawn.Init(2, { 40, -96 }, 0, 20, "Spawn Window").onClicked = [this] {
		++winSeq;
		auto offset = float((winSeq % 5) * 32);
		auto& w = ui->Make<xx::Window>()->Init(30 + winSeq * 10, { 200 + offset, 180 + offset }, 0, { 320, 200 },
			std::format("Spawned #{}", winSeq));
		auto& content = w.MakeContent<xx::Node>();
		auto cz = w.RefContent().z + 1;
		content->Init(cz, {}, 0, 1, w.RefContent().size);
		content->Make<xx::Label>()->Init(cz + 1, { 16, 16 }, 0, 18).SetText(std::format("Dynamic window #{}", winSeq));
	};
}

void SceneUIWindow::Draw() {
	gg.DrawNode(ui);
}

void SceneUIWindow::OnResize(bool modeChanged_) {
	ui->Resize(gg.scale);
}
