#include "pch.h"
#include "game.h"
#include "scene_title.h"
#include "scene_play.h"

static void SetupText(xx::BMText& t, std::string_view str, float sx, float sy, float fontSize, xx::RGBA8 col, XY anchor = { 0.5f, 0.5f }) {
	t.SetFont(gg.uiDefaults.font);
	t.SetFontSize(fontSize * gg.scale);
	t.SetColor(col);
	t.pos = Game::StageToWorld(sx, sy);
	t.anchor = anchor;
	t.scale = 1.f;
	t.SetText(str);
	t.SyncDraw();
}

static void SetupLines(std::vector<xx::BMText>& out, std::initializer_list<char const*> lines, float cx, float startY, float lineStep, float fontSize, xx::RGBA8 col) {
	out.clear();
	out.reserve(lines.size());
	float y = startY;
	for (auto* line : lines) {
		if (line[0] != '\0') {
			xx::BMText t;
			SetupText(t, line, cx, y, fontSize, col);
			out.push_back(std::move(t));
		}
		y += lineStep;
	}
}

void SceneTitle::Init() {
	mode = Mode::Title;
	animTime = 0.f;
	gg.PlayBgm(gg.assets.sndOpening, 0.45f);
	RefreshTexts();
	RebuildUI();
}

void SceneTitle::RebuildUI() {
	ui.Emplace()->InitRoot(gg.scale);
	auto addBtn = [&](float cx, float cy, float w, float h, float fontSize, std::string_view label, auto&& onClick) -> xx::LabelButton& {
		XY offset{ cx - Game::cStageW * 0.5f, cy - Game::cStageH * 0.5f };
		auto& btn = ui->Make<xx::LabelButton>()->SetScreenAnchor(xx::ScreenAnchor::Center).Init(1, offset, 0.5f, fontSize, { w, h }, label);
		btn.onClicked = std::forward<decltype(onClick)>(onClick);
		return btn;
	};

	if (mode == Mode::Title) {
		addBtn(175.f, 165.f, 120.f, 26.f, 12.f, "GAME START", [] {
			gg.PlaySfx(gg.assets.sndPiyo1, 0.8f);
			gg.SwitchScene<ScenePlay>();
		});
		addBtn(175.f, 199.f, 120.f, 26.f, 12.f, "HOW TO PLAY", [this] { gg.delayUpdates.Emplace([this] { SetMode(Mode::HowTo); }); });
		addBtn(175.f, 233.f, 120.f, 26.f, 12.f, "STORY",       [this] { gg.delayUpdates.Emplace([this] { SetMode(Mode::Story); }); });
		addBtn(175.f, 267.f, 120.f, 26.f, 12.f, "CREDIT",      [this] { gg.delayUpdates.Emplace([this] { SetMode(Mode::Credit); }); });
		addBtn(295.f, 335.f, 78.f, 22.f, 10.f, gg.soundOn ? "SOUND: ON" : "SOUND: OFF", [this] {
			gg.ToggleSound();
			gg.delayUpdates.Emplace([this] { RebuildUI(); });
		});
	} else {
		addBtn(175.f, 323.f, 120.f, 26.f, 12.f, "BACK", [this] { gg.delayUpdates.Emplace([this] { SetMode(Mode::Title); }); });
	}
}

void SceneTitle::RefreshTexts() {
	SetupText(txtTitle, "ZOO KEEPER", 175.f, 52.f, 34.f, { 255, 232, 92, 255 });
	SetupText(txtSub, "MATCH 3 PUZZLE", 175.f, 82.f, 13.f, { 236, 240, 200, 255 });
	SetupText(txtHighScore, std::format("HIGH SCORE: {:06d}", gg.highScore), 175.f, 300.f, 13.f, { 255, 255, 200, 255 });

	if (mode == Mode::HowTo) {
		SetupText(txtInfoTitle, "HOW TO PLAY", 175.f, 44.f, 22.f, { 255, 232, 92, 255 });
		SetupLines(txtInfoLines, {
			"Click or drag two adjacent",
			"animals to swap them.",
			"",
			"Line up 3 or more of the",
			"same animal to capture!",
			"",
			"Clear the quota for every",
			"animal before time runs out.",
			"",
			"Swap the PINK SPECIAL tile",
			"with any animal to clear all",
			"of that animal on the board!",
			"",
			"Keys: P=Pause  M=Mute  R=Reset",
		}, 175.f, 82.f, 15.f, 12.f, { 244, 244, 220, 255 });
	} else if (mode == Mode::Story) {
		SetupText(txtInfoTitle, "STORY", 175.f, 44.f, 22.f, { 255, 232, 92, 255 });
		SetupLines(txtInfoLines, {
			"The zookeeper has been",
			"working hard all day long!",
			"",
			"Suddenly, all the animals",
			"got loose and mixed up",
			"around the entire zoo!",
			"",
			"Line up 3 or more matching",
			"animals to round them up",
			"and restore order before",
			"the closing bell rings!",
		}, 175.f, 92.f, 16.f, 12.f, { 244, 244, 220, 255 });
	} else if (mode == Mode::Credit) {
		SetupText(txtInfoTitle, "CREDIT", 175.f, 44.f, 22.f, { 255, 232, 92, 255 });
		SetupLines(txtInfoLines, {
			"Original Flash Game:",
			"ZOO KEEPER (SWF 5)",
			"",
			"C++ Port:",
			"xx12 DirectX 12 Engine",
			"",
			"Assets & audio faithfully",
			"extracted from the original",
			"zookeeper_gh.swf file.",
		}, 175.f, 102.f, 17.f, 12.f, { 244, 244, 220, 255 });
	}
}

void SceneTitle::SetMode(Mode m) {
	mode = m;
	gg.PlaySfx(gg.assets.sndClick, 0.8f);
	RefreshTexts();
	RebuildUI();
}

void SceneTitle::OnResize(bool modeChanged_) {
	SceneBase::OnResize(modeChanged_);
	RefreshTexts();
}

void SceneTitle::Update() {
	animTime += gg.delta;
}

void SceneTitle::Draw() {
	gg.DrawFrameStage(gg.assets.bgTitle, -1.f, -1.f);

	if (mode == Mode::Title) {
		gg.DrawRectStage(24.f, 22.f, 302.f, 76.f, { 68, 58, 30, 220 }, 8.f, 2.f, { 232, 224, 150, 255 });
		txtTitle.DrawCached();
		txtSub.DrawCached();

		for (int i = 1; i <= 8; ++i) {
			float x = 32.f + (i - 1) * 36.f;
			float bounce = std::abs(std::sin(animTime * 3.f + i * 0.6f)) * 5.f;
			bool blink = (std::fmod(animTime + i * 1.1f, 3.5f) < 0.14f);
			auto& f = blink ? gg.assets.animalBlink[i] : gg.assets.animalNom[i];
			gg.DrawFrameStage(f, x + 17.f, 122.f - bounce, { 0.5f, 0.5f });
		}

		txtHighScore.DrawCached();
	} else {
		gg.DrawRectStage(24.f, 22.f, 302.f, 274.f, { 58, 50, 26, 235 }, 8.f, 2.f, { 228, 220, 148, 255 });
		txtInfoTitle.DrawCached();
		for (auto const& l : txtInfoLines) l.DrawCached();
	}

	SceneBase::Draw();
}
