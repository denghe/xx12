#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_ui_views.h"

void SceneUIViews::Init() {
	ui.Emplace()->InitRoot(gg.scale);

	ui->Make<xx::Label>()->Init(1, { 40, 30 }, 0, 32).SetText("UI Views: ScrollView / LogView / ColorPicker");
	auto& escHint = *ui->Make<xx::Label>();
	escHint.screenAnchor = xx::ScreenAnchor::BottomLeft;
	escHint.Init(1, { 40, -36 }, 0, 16).SetText("Esc: Back to Main Menu");

	auto& back = *ui->Make<xx::LabelButton>();
	back.screenAnchor = xx::ScreenAnchor::TopRight;
	back.Init(2, { -40, 30 }, { 1, 0 }, 20, "Back").onClicked = [] { gg.SwitchScene<SceneMenu>(); };

	// 5. ScrollView
	ui->Make<xx::Label>()->Init(1, { 40, 96 }, 0, 22).SetText("5. ScrollView");
	auto& sv = *ui->Make<xx::ScrollView>();
	sv.Init(2, { 40, 130 }, 0, 1, { 340, 280 }, { 560, 720 });
	sv.SetVerticalScrollBarEnabled(true, 14.f);
	sv.SetHorizontalScrollBarEnabled(true, 14.f);
	auto& content = sv.MakeContent<xx::Node>();
	content->Init(0, {}, 0, 1, { 560, 720 });
	for (int i = 0; i < 16; ++i) {
		auto& row = content->Make<xx::Label>()->Init(1, { 16.f, 16.f + i * 42.f }, 0, 20);
		row.SetText(std::format("ScrollView Row {:02d}  —  drag or use wheel to scroll", i + 1));
	}

	// 6. LogView
	ui->Make<xx::Label>()->Init(1, { 430, 96 }, 0, 22).SetText("6. LogView");
	auto lv = ui->Make<xx::LogView>();
	lv->Init(2, { 430, 130 }, 0, 1, { 420, 280 }, 500);
	logView = lv;
	for (int i = 0; i < 20; ++i) {
		lv->Text(std::format("[{:03d}] Initial log entry", ++logSeq), 18.f, 24.f);
	}

	auto& addOne = ui->Make<xx::LabelButton>()->Init(2, { 430, 424 }, 0, 18, "Add Log");
	addOne.onClicked = [this] {
		if (auto l = logView.Lock()) l->Text(std::format("[{:03d}] Added a log line", ++logSeq), 18.f, 24.f);
	};

	auto& addMany = ui->Make<xx::LabelButton>()->Init(2, { 540, 424 }, 0, 18, "Add 20");
	addMany.onClicked = [this] {
		if (auto l = logView.Lock()) {
			for (int i = 0; i < 20; ++i) l->Text(std::format("[{:03d}] Batch log entry", ++logSeq), 18.f, 24.f);
		}
	};

	auto& clearLogs = ui->Make<xx::LabelButton>()->Init(2, { 640, 424 }, 0, 18, "Clear");
	clearLogs.onClicked = [this] {
		if (auto l = logView.Lock()) l->Clear();
	};

	// 7. ColorPicker
	ui->Make<xx::Label>()->Init(1, { 40, 450 }, 0, 22).SetText("7. ColorPicker");
	colorLabel = ui->Make<xx::Label>();
	colorLabel->Init(1, { 430, 500 }, 0, 20).SetText("Color: #64B4FFFF");

	auto& cp = ui->Make<xx::ColorPicker>()->Init(2, { 40, 484 }, 0, { 340, 220 }, xx::RGBA8{ 100, 180, 255, 255 }, true);
	cp.callbackWhenDragging = true;
	cp.onChanged = [this](xx::RGBA8 c) {
		if (auto l = colorLabel.Lock()) {
			l->SetText(std::format("Color: #{} ({}, {}, {}, {})", xx::ColorPicker::ToHex(c, true), c.r, c.g, c.b, c.a));
		}
	};
}

void SceneUIViews::Draw() {
	gg.DrawNode(ui);
}

void SceneUIViews::OnResize(bool modeChanged_) {
	ui->Resize(gg.scale);
}
