#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_ui_basic.h"

void SceneUIBasic::Init() {
	ui.Emplace()->InitRoot(gg.scale);

	ui->Make<xx::Label>()->Init(1, { 40, 30 }, 0, 32).SetText("UI Basic: LabelButton / TextInput / Slider / DropDownList");
	auto& escHint = *ui->Make<xx::Label>();
	escHint.screenAnchor = xx::ScreenAnchor::BottomLeft;
	escHint.Init(1, { 40, -36 }, 0, 16).SetText("Esc: Back to Main Menu");

	// Back button
	auto& back = *ui->Make<xx::LabelButton>();
	back.screenAnchor = xx::ScreenAnchor::TopRight;
	back.Init(2, { -40, 30 }, { 1, 0 }, 20, "Back").onClicked = [] { gg.SwitchScene<SceneMenu>(); };

	// 1. LabelButton
	ui->Make<xx::Label>()->Init(1, { 40, 100 }, 0, 22).SetText("1. LabelButton");
	statusLabel = ui->Make<xx::Label>();
	statusLabel->Init(1, { 420, 148 }, { 0, 0.5f }, 20).SetText("Clicks: 0");

	auto& btn1 = ui->Make<xx::LabelButton>()->Init(2, { 40, 132 }, 0, 20, "Click Me");
	btn1.onClicked = [this] {
		++clicks;
		if (auto l = statusLabel.Lock()) l->SetText(std::format("Clicks: {}", clicks));
	};

	auto& btn2 = ui->Make<xx::LabelButton>()->Init(2, { 180, 132 }, 0, 20, { 140, 44 }, "Fixed Size");
	btn2.onClicked = [this] {
		clicks += 10;
		if (auto l = statusLabel.Lock()) l->SetText(std::format("Clicks: {}", clicks));
	};

	auto& btnDisabled = ui->Make<xx::LabelButton>()->Init(2, { 330, 132 }, 0, 20, "Off");
	btnDisabled.enabled = false;

	// 2. TextInput
	ui->Make<xx::Label>()->Init(1, { 40, 220 }, 0, 22).SetText("2. TextInput");
	inputLabel = ui->Make<xx::Label>();
	inputLabel->Init(1, { 420, 272 }, { 0, 0.5f }, 20).SetText("Value: ");

	auto& ti = ui->Make<xx::TextInput>()->Init(2, { 40, 252 }, 0, { 350, 40 }, 22);
	ti.SetPlaceholder("Type text here...");
	ti.onChanged = [this](std::string const& s) {
		if (auto l = inputLabel.Lock()) l->SetText("Value: " + s);
	};

	auto& tiReadOnly = ui->Make<xx::TextInput>()->Init(2, { 40, 304 }, 0, { 350, 40 }, 20);
	tiReadOnly.readOnly = true;
	tiReadOnly.SetText("Read-only TextInput");

	// 3. Slider
	ui->Make<xx::Label>()->Init(1, { 40, 390 }, 0, 22).SetText("3. Slider");
	sliderLabel = ui->Make<xx::Label>();
	sliderLabel->Init(1, { 420, 442 }, { 0, 0.5f }, 20).SetText("Slider: 0.50");

	auto& s1 = ui->Make<xx::Slider>()->Init(2, { 40, 426 }, 0, { 350, 32 }, 0.5);
	s1.insetLeft = s1.insetRight = 10.f;
	s1.FillTrans();
	s1.callbackWhenBlockMoving = true;
	s1.onChanged = [this](double v) {
		if (auto l = sliderLabel.Lock()) l->SetText(std::format("Slider: {:.2f}", v));
	};

	auto& s0 = ui->Make<xx::Slider>()->Init(2, { 40, 470 }, 0, { 350, 32 }, 0.0);
	s0.insetLeft = s0.insetRight = 10.f;
	s0.FillTrans();
	s0.callbackWhenBlockMoving = true;
	s0.onChanged = [this](double v) {
		if (auto l = sliderLabel.Lock()) l->SetText(std::format("Slider(0): {:.2f}", v));
	};

	// 4. DropDownList
	ui->Make<xx::Label>()->Init(1, { 40, 540 }, 0, 22).SetText("4. DropDownList");
	ddLabel = ui->Make<xx::Label>();
	ddLabel->Init(1, { 420, 594 }, { 0, 0.5f }, 20).SetText("Selected: 0 (Alpha)");

	auto& dd = ui->Make<xx::DropDownList>()->InitBegin(3, { 40, 574 }, 0, { 300, 40 });
	dd.items.Emplace(U"Alpha");
	dd.items.Emplace(U"Beta");
	dd.items.Emplace(U"Gamma");
	dd.items.Emplace(U"Delta");
	dd.items.Emplace(U"Epsilon");
	dd.items.Emplace(U"Zeta");
	dd.InitEnd(0);
	dd.onSelectedIndexChanged = [this, &dd](int32_t idx) {
		if (auto l = ddLabel.Lock()) {
			l->SetText(std::format("Selected: {} ({} items)", idx, dd.items.len));
		}
	};
}

void SceneUIBasic::Draw() {
	gg.DrawNode(ui);
}

void SceneUIBasic::OnResize(bool modeChanged_) {
	ui->Resize(gg.scale);
}
