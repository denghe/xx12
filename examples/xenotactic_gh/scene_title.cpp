#include "pch.h"
#include "scene_title.h"
#include "game.h"
#include <cmath>

void SceneTitle::GetMissionCardRect(int32_t idx, float& x, float& y, float& w, float& h) {
	// 3 cols x 2 rows centered on 672x504 menu background
	w = 140.f;
	h = 113.f;
	float gapX = 34.f;
	float gapY = 38.f;
	float totalW = 3 * w + 2 * gapX;
	float startX = (Game::cStageW - totalW) * 0.5f;
	float startY = 108.f;
	int col = idx % 3;
	int row = idx / 3;
	x = startX + col * (w + gapX);
	y = startY + row * (h + gapY);
}

void SceneTitle::Init() {
	mouseLeftPrev = bool(gg.mouse[GLFW_MOUSE_BUTTON_LEFT]);
	for (int i = 0; i <= GLFW_KEY_LAST; ++i) keyPrev[i] = bool(gg.keyboard[i]);
	gg.PlayBgm(gg.assets.bgmMenu, 0.35f);
	Mode initMode = (gg.autoStartScreen == 1) ? Mode::Missions : ((gg.autoStartScreen == 2) ? Mode::Help : Mode::Title);
	gg.autoStartScreen = 0;
	SetMode(initMode);
}

bool SceneTitle::KeyJustPressed(int key) {
	bool down = bool(gg.keyboard[key]);
	bool fired = down && !keyPrev[key];
	keyPrev[key] = down;
	return fired;
}

void SceneTitle::SetMode(Mode m) {
	mode = m;
	hoveredMission = -1;
	RebuildUI();
	SyncTexts();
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
		addBtn(336.f, 250.f, 176.f, 32.f, 14.f, "START GAME", [] {
			gg.PlaySfx(gg.assets.sndClick, 0.8f);
			gg.StartMission(0);
		});
		addBtn(336.f, 294.f, 176.f, 32.f, 14.f, "MISSIONS", [this] {
			gg.PlaySfx(gg.assets.sndClick, 0.8f);
			gg.delayUpdates.Emplace([this] { SetMode(Mode::Missions); });
		});
		addBtn(336.f, 338.f, 176.f, 32.f, 14.f, "HELP", [this] {
			gg.PlaySfx(gg.assets.sndClick, 0.8f);
			gg.delayUpdates.Emplace([this] { SetMode(Mode::Help); });
		});
		addBtn(596.f, 474.f, 118.f, 26.f, 11.f, gg.soundOn ? "SOUND: ON" : "SOUND: OFF", [this] {
			gg.ToggleSound();
			gg.PlaySfx(gg.assets.sndClick, 0.6f);
			gg.delayUpdates.Emplace([this] { RebuildUI(); });
		});
	} else if (mode == Mode::Missions) {
		addBtn(98.f, 466.f, 148.f, 28.f, 12.f, "<< BACK", [this] {
			gg.PlaySfx(gg.assets.sndClick, 0.7f);
			gg.delayUpdates.Emplace([this] { SetMode(Mode::Title); });
		});
		addBtn(584.f, 466.f, 120.f, 28.f, 11.f, gg.soundOn ? "SOUND: ON" : "SOUND: OFF", [this] {
			gg.ToggleSound();
			gg.PlaySfx(gg.assets.sndClick, 0.6f);
			gg.delayUpdates.Emplace([this] { RebuildUI(); });
		});
	} else if (mode == Mode::Help) {
		addBtn(98.f, 472.f, 148.f, 26.f, 12.f, "<< BACK", [this] {
			gg.PlaySfx(gg.assets.sndClick, 0.7f);
			gg.delayUpdates.Emplace([this] { SetMode(Mode::Title); });
		});
	}
	ui->FillTransRecursive();
}

void SceneTitle::SyncTexts() {
	auto s = gg.scale;
	auto font = gg.uiDefaults.font;
	if (!font) return;

	if (mode == Mode::Title) {
		txtHiScore.SetEx(font, std::format("HIGH SCORE: {}", gg.highScore),
			gg.StageToWorld(336.f, 384.f), 13.f * s, { 130, 225, 255, 255 }, { 0.5f, 0.5f });
	} else if (mode == Mode::Missions) {
		txtHeader.SetEx(font, "SELECT MISSION",
			gg.StageToWorld(336.f, 52.f), 26.f * s, { 145, 232, 255, 255 }, { 0.5f, 0.5f });
		int32_t idx = (hoveredMission >= 0) ? hoveredMission : 0;
		auto const& m = gg.missions[idx];
		std::string modeTag = m.endless ? "ENDLESS" : std::format("{} WAVES", m.totalWaves);
		std::string gateTag = m.dualGate ? "2 GATES" : "1 GATE";
		txtMissionTitle.SetEx(font, std::format("{} - {}", m.title, m.subtitle),
			gg.StageToWorld(336.f, 418.f), 15.f * s, { 255, 225, 110, 255 }, { 0.5f, 0.5f });
		txtMissionInfo.SetEx(font, std::format("GOLD: ${}   HP: {}   {}   {}", m.startGold, m.maxHealth, gateTag, modeTag),
			gg.StageToWorld(336.f, 439.f), 11.5f * s, { 175, 235, 255, 255 }, { 0.5f, 0.5f });
	}
}

void SceneTitle::OnResize(bool modeChanged_) {
	SceneBase::OnResize(modeChanged_);
	SyncTexts();
}

void SceneTitle::Update() {
	animTime += gg.delta;

	bool mouseLeftDown = bool(gg.mouse[GLFW_MOUSE_BUTTON_LEFT]);
	bool mouseLeftPressed = mouseLeftDown && !mouseLeftPrev;
	mouseLeftPrev = mouseLeftDown;

	if (mode == Mode::Missions) {
		auto mp = gg.WorldToStage(gg.mousePos);
		int32_t newHover = -1;
		for (int32_t i = 0; i < cCardCount; ++i) {
			float x, y, w, h;
			GetMissionCardRect(i, x, y, w, h);
			if (mp.x >= x && mp.x <= x + w && mp.y >= y && mp.y <= y + h) {
				newHover = i;
				break;
			}
		}
		if (newHover != hoveredMission) {
			hoveredMission = newHover;
			if (hoveredMission >= 0) gg.PlaySfx(gg.assets.sndHover, 0.35f);
			SyncTexts();
		}
		if (hoveredMission >= 0 && mouseLeftPressed) {
			int32_t target = hoveredMission;
			gg.PlaySfx(gg.assets.sndClick, 0.85f);
			gg.StartMission(target);
		}
	}

	if (KeyJustPressed(GLFW_KEY_ESCAPE)) {
		if (mode != Mode::Title) {
			gg.PlaySfx(gg.assets.sndClick, 0.6f);
			SetMode(Mode::Title);
		}
	} else if ((KeyJustPressed(GLFW_KEY_ENTER) || KeyJustPressed(GLFW_KEY_SPACE)) && mode == Mode::Title) {
		gg.PlaySfx(gg.assets.sndClick, 0.85f);
		gg.StartMission(0);
	}
}

void SceneTitle::Draw() {
	// Background fill outside stage bounds
	gg.DrawRectStage(0.f, 0.f, Game::cStageW, Game::cStageH, { 0, 0, 0, 255 });

	if (mode == Mode::Title) {
		gg.DrawFrameStage(gg.assets.bgTitle, 0.f, 0.f);
		// Subtle pulsing cyan scanline glow near center buttons
		float pulse = 0.5f + 0.5f * std::sin(animTime * 2.5f);
		uint8_t ga = uint8_t(16 + pulse * 18);
		gg.DrawRectStage(230.f, 226.f, 212.f, 138.f, { 12, 34, 52, 175 }, 8.f, 1.5f, { 64, 190, 240, uint8_t(110 + ga * 2) });
		txtHiScore.DrawCached();
	} else if (mode == Mode::Missions) {
		gg.DrawFrameStage(gg.assets.bgMenu, 0.f, 0.f);
		txtHeader.DrawCached();
		for (int32_t i = 0; i < cCardCount; ++i) {
			float x, y, w, h;
			GetMissionCardRect(i, x, y, w, h);
			bool hov = (i == hoveredMission);
			float lift = hov ? -2.f : 0.f;
			xx::RGBA8 borderCol = hov ? xx::RGBA8{ 110, 245, 255, 255 } : xx::RGBA8{ 52, 118, 152, 200 };
			gg.DrawRectStage(x - 3.f, y - 3.f + lift, w + 6.f, h + 6.f, { 8, 22, 34, 210 }, 5.f, hov ? 2.5f : 1.5f, borderCol);
			auto& card = gg.assets.missionCards[i];
			if (card.tex) {
				auto cs = card.Size();
				XY sc{ w / cs.x, h / cs.y };
				xx::RGBA8 col = hov ? xx::RGBA8{ 255, 255, 255, 255 } : xx::RGBA8{ 215, 228, 238, 255 };
				gg.DrawFrameStage(card, x, y + lift, { 0.f, 0.f }, sc, col);
			}
		}
		gg.DrawRectStage(140.f, 404.f, 392.f, 48.f, { 6, 18, 28, 200 }, 5.f, 1.f, { 64, 165, 210, 170 });
		txtMissionTitle.DrawCached();
		txtMissionInfo.DrawCached();
	} else if (mode == Mode::Help) {
		gg.DrawFrameStage(gg.assets.bgHelp, 0.f, 0.f);
	}

	if (ui) gg.DrawNode(ui);
}
