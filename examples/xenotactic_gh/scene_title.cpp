#include "pch.h"
#include "scene_title.h"
#include "game.h"
#include <cmath>

namespace {
	constexpr xx::RGBA8 cCyan{ 120, 235, 250, 255 };
	constexpr xx::RGBA8 cPale{ 205, 235, 245, 255 };
	constexpr xx::RGBA8 cOrange{ 255, 190, 50, 255 };
	constexpr xx::RGBA8 cYellow{ 255, 215, 40, 255 };
	constexpr xx::RGBA8 cGray{ 120, 132, 140, 255 };
	constexpr xx::RGBA8 cDimGray{ 92, 102, 110, 255 };
}

void SceneTitle::GetMissionCardRect(int32_t idx, float& x, float& y, float& w, float& h) {
	w = 140.f;
	h = 113.f;
	int col = idx % 2;
	int row = idx / 2;
	x = (col == 0) ? 5.f : 348.f;
	y = 72.f + row * 140.f;
}

void SceneTitle::GetTitleButtonRect(int32_t idx, float& x, float& y, float& w, float& h) {
	w = 136.f;
	h = 20.f;
	x = 336.f - w * 0.5f;
	y = 295.f + idx * 26.f;
}

void SceneTitle::GetBackRect(float& x, float& y, float& w, float& h) {
	x = 14.f;
	y = 479.f;
	w = 110.f;
	h = 18.f;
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
	hoveredButton = -1;
	SyncTexts();
}

void SceneTitle::SyncTexts() {
	auto font = gg.uiDefaults.font;
	if (!font) return;
	auto s = gg.scale;
	auto toW = [&](float x, float y) { return gg.StageToWorld(x, y); };

	if (mode == Mode::Title) {
		txtVersion.SetEx(font, "v 1.13", toW(477.f, 236.f), 9.f * s, { 255, 220, 90, 255 }, { 0.f, 0.5f });
		static char const* labels[3]{ "START GAME", "HELP", "MORE GAMES" };
		for (int i = 0; i < 3; ++i) {
			float x, y, w, h;
			GetTitleButtonRect(i, x, y, w, h);
			btnTitle[i].SetEx(font, labels[i], toW(336.f, y + h * 0.5f), 11.f * s, cCyan, { 0.5f, 0.5f });
		}
	} else if (mode == Mode::Missions) {
		txtHeader.SetEx(font, "PLEASE SELECT YOUR MISSION.", toW(336.f, 22.f), 13.f * s, { 225, 250, 255, 255 }, { 0.5f, 0.5f });
		for (int i = 0; i < cMissionCount; ++i) {
			auto const& m = gg.missions[i];
			bool locked = !gg.IsMissionUnlocked(i);
			xx::RGBA8 c1 = locked ? cGray : cOrange;
			xx::RGBA8 c2 = locked ? cDimGray : cPale;
			float x, y, w, h;
			GetMissionCardRect(i, x, y, w, h);
			float tx = x + 137.f;
			txtInfo1[i].SetEx(font, std::format("MISSION {} : {}.", m.id, m.difficulty), toW(tx, y + 28.f), 9.f * s, c1, { 0.f, 0.5f });
			std::string line2 = (m.alienLines == 1)
				? "1 LINE OF ALIENS, LOTS OF MONEY."
				: std::format("{} LINES OF ALIENS.", m.alienLines);
			txtInfo2[i].SetEx(font, line2, toW(tx, y + 42.f), 9.f * s, c2, { 0.f, 0.5f });
			txtInfo3[i].SetEx(font, std::format("{} WAVES TO BEAT.", m.totalWaves), toW(tx, y + 60.f), 9.f * s, c2, { 0.f, 0.5f });
			if (locked) {
				txtLock[i][0].SetEx(font, "YOU MUST FINISH", toW(x + 74.f, y + 79.f), 8.5f * s, cYellow, { 0.5f, 0.5f });
				txtLock[i][1].SetEx(font, std::format("MISSION {}", m.id - 1), toW(x + 74.f, y + 91.f), 8.5f * s, cYellow, { 0.5f, 0.5f });
				txtLock[i][2].SetEx(font, "TO UNLOCK", toW(x + 74.f, y + 103.f), 8.5f * s, cYellow, { 0.5f, 0.5f });
			} else {
				for (auto& t : txtLock[i]) t.Clear();
			}
		}
		float bx, by, bw, bh;
		GetBackRect(bx, by, bw, bh);
		txtBack.SetEx(font, "<< BACK TO MAIN", toW(bx, by + bh * 0.5f), 10.f * s, cCyan, { 0.f, 0.5f });
	} else {
		txtHeader.Clear();
		float bx, by, bw, bh;
		GetBackRect(bx, by, bw, bh);
		txtBack.SetEx(font, "<< BACK TO MAIN", toW(bx, by + bh * 0.5f), 10.f * s, cCyan, { 0.f, 0.5f });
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

	auto mp = gg.WorldToStage(gg.mousePos);
	int32_t newHoverMission = -1;
	int32_t newHoverButton = -1;

	if (mode == Mode::Title) {
		for (int i = 0; i < 3; ++i) {
			float x, y, w, h;
			GetTitleButtonRect(i, x, y, w, h);
			if (mp.x >= x && mp.x <= x + w && mp.y >= y && mp.y <= y + h) { newHoverButton = i; break; }
		}
	} else if (mode == Mode::Missions) {
		for (int32_t i = 0; i < cMissionCount; ++i) {
			float x, y, w, h;
			GetMissionCardRect(i, x, y, w, h);
			if (mp.x >= x && mp.x <= x + w && mp.y >= y && mp.y <= y + h) { newHoverMission = i; break; }
		}
		float bx, by, bw, bh;
		GetBackRect(bx, by, bw, bh);
		if (mp.x >= bx && mp.x <= bx + bw && mp.y >= by && mp.y <= by + bh) newHoverButton = 3;
	} else {
		float bx, by, bw, bh;
		GetBackRect(bx, by, bw, bh);
		if (mp.x >= bx && mp.x <= bx + bw && mp.y >= by && mp.y <= by + bh) newHoverButton = 3;
	}

	if (newHoverMission != hoveredMission || newHoverButton != hoveredButton) {
		bool changedToHover = (newHoverMission >= 0 && newHoverMission != hoveredMission) ||
			(newHoverButton >= 0 && newHoverButton != hoveredButton);
		hoveredMission = newHoverMission;
		hoveredButton = newHoverButton;
		if (changedToHover) gg.PlaySfx(gg.assets.sndHover, 0.30f);
	}

	if (mouseLeftPressed) {
		if (mode == Mode::Title && hoveredButton >= 0) {
			gg.PlaySfx(gg.assets.sndClick, 0.80f);
			if (hoveredButton == 0) {
				SetMode(Mode::Missions);
			} else if (hoveredButton == 1) {
				SetMode(Mode::Help);
			} else {
				// MORE GAMES is an external link in the original; keep the click feedback only.
			}
		} else if (hoveredButton == 3) {
			gg.PlaySfx(gg.assets.sndClick, 0.70f);
			SetMode(Mode::Title);
		} else if (mode == Mode::Missions && hoveredMission >= 0) {
			if (gg.IsMissionUnlocked(hoveredMission)) {
				gg.PlaySfx(gg.assets.sndClick, 0.85f);
				gg.StartMission(hoveredMission);
			} else {
				gg.PlaySfx(gg.assets.sndError, 0.60f);
			}
		}
	}

	if (KeyJustPressed(GLFW_KEY_ESCAPE)) {
		if (mode != Mode::Title) {
			gg.PlaySfx(gg.assets.sndClick, 0.60f);
			SetMode(Mode::Title);
		}
	} else if ((KeyJustPressed(GLFW_KEY_ENTER) || KeyJustPressed(GLFW_KEY_SPACE)) && mode == Mode::Title) {
		gg.PlaySfx(gg.assets.sndClick, 0.85f);
		SetMode(Mode::Missions);
	}
}

void SceneTitle::DrawHoverFrame(float x, float y, float w, float h) {
	gg.DrawRectStage(x, y, w, h, { 20, 70, 95, 120 }, 3.f, 1.2f, { 110, 240, 255, 230 });
}

void SceneTitle::DrawLockIcon(float x, float y, xx::RGBA8 col) {
	// Simple padlock: shackle ring + body.
	gg.DrawRectStage(x + 3.f, y + 8.f, 11.f, 9.f, col, 1.f, 0.f);
	gg.DrawRingStage(x + 8.5f, y + 8.f, 4.6f, 0.72f, col, 0.f, 0.f);
	gg.DrawRectStage(x + 3.f, y + 8.f, 11.f, 9.f, col, 1.f, 1.f, { 40, 40, 20, 255 });
}

void SceneTitle::Draw() {
	gg.DrawRectStage(0.f, 0.f, Game::cStageW, Game::cStageH, { 0, 0, 0, 255 });

	if (mode == Mode::Title) {
		gg.DrawFrameStage(gg.assets.bgTitle, 0.f, 0.f);
		txtVersion.DrawCached();
		for (int i = 0; i < 3; ++i) {
			float x, y, w, h;
			GetTitleButtonRect(i, x, y, w, h);
			if (i == hoveredButton) DrawHoverFrame(x, y, w, h);
			btnTitle[i].DrawCached();
		}
	} else if (mode == Mode::Missions) {
		gg.DrawFrameStage(gg.assets.bgMenu, 0.f, 0.f);
		txtHeader.DrawCached();
		for (int32_t i = 0; i < cMissionCount; ++i) {
			float x, y, w, h;
			GetMissionCardRect(i, x, y, w, h);
			bool locked = !gg.IsMissionUnlocked(i);
			bool hov = (i == hoveredMission);
			auto& card = gg.assets.missionCards[i];
			if (card.tex) {
				gg.DrawFrameStage(card, x, y, { 0.f, 0.f }, { 1.f, 1.f });
			}
			if (hov) {
				xx::RGBA8 bc = locked ? xx::RGBA8{ 255, 90, 90, 220 } : xx::RGBA8{ 150, 245, 255, 240 };
				gg.DrawRectStage(x - 1.f, y - 1.f, w + 2.f, h + 2.f, { 0, 0, 0, 0 }, 0.f, 1.2f, bc);
			}
			txtInfo1[i].DrawCached();
			txtInfo2[i].DrawCached();
			txtInfo3[i].DrawCached();
			if (locked) {
				DrawLockIcon(x + 120.f, y + 74.f, cYellow);
				for (auto& t : txtLock[i]) t.DrawCached();
			}
		}
		// Row separators.
		gg.DrawRectStage(118.f, 196.f, 512.f, 1.f, { 70, 190, 225, 220 });
		gg.DrawRectStage(118.f, 336.f, 512.f, 1.f, { 70, 190, 225, 220 });

		float bx, by, bw, bh;
		GetBackRect(bx, by, bw, bh);
		if (hoveredButton == 3) DrawHoverFrame(bx - 4.f, by - 2.f, bw + 8.f, bh + 4.f);
		txtBack.DrawCached();
	} else {
		gg.DrawFrameStage(gg.assets.bgHelp, 0.f, 0.f);
		float bx, by, bw, bh;
		GetBackRect(bx, by, bw, bh);
		if (hoveredButton == 3) DrawHoverFrame(bx - 4.f, by - 2.f, bw + 8.f, bh + 4.f);
		txtBack.DrawCached();
	}
}
