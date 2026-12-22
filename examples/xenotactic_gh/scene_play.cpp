#include "pch.h"
#include "scene_play.h"
#include "scene_title.h"
#include <cmath>
#include <queue>
#include <algorithm>

void ScenePlay::GetBuildSlotRect(int32_t idx, float& x, float& y, float& w, float& h) {
	// Right sidebar build slots: each brick cell measured from hud_overlay.png (53x52 bricks
	// at x 488/544/599 and y 33/91/152 in the overlay, drawn at cHudShiftY).
	static constexpr float cSlotX[3] = { 488.f, 544.f, 599.f };
	static constexpr float cSlotY[3] = { 33.f, 91.f, 152.f };
	w = 53.f;
	h = 52.f;
	int col = idx % 3;
	int row = idx / 3;
	x = cSlotX[col];
	y = cSlotY[row] + cHudShiftY;
}

void ScenePlay::GetHudButtonRect(int32_t idx, float& x, float& y, float& w, float& h) {
	// 0 = start/pause, 1 = send next wave, 2 = quit, 3 = mute (final screen coords)
	switch (idx) {
	case 0: x = 10.f; y = 478.f; w = 62.f; h = 26.f; break;
	case 1: x = 88.f; y = 478.f; w = 136.f; h = 26.f; break;
	case 2: x = 621.f; y = 14.f; w = 38.f; h = 26.f; break;
	default: x = 617.f; y = 483.f; w = 51.f; h = 21.f; break;
	}
}

bool ScenePlay::HitTestRect(XY p, float x, float y, float w, float h) {
	return p.x >= x && p.x <= x + w && p.y >= y && p.y <= y + h;
}

void ScenePlay::Init() {
	mouseLeftPrev = bool(gg.mouse[GLFW_MOUSE_BUTTON_LEFT]);
	mouseRightPrev = bool(gg.mouse[GLFW_MOUSE_BUTTON_RIGHT]);
	for (int i = 0; i <= GLFW_KEY_LAST; ++i) keyPrev[i] = bool(gg.keyboard[i]);
	mission = gg.missions[gg.currentMission];
	ResetGame();
	gg.PlayBgm(gg.assets.bgmMain, 0.30f);

	// Screenshot helpers (see main.cpp --debug-*).
	if (gg.debugPlaceC >= 0 && gg.debugPlaceR >= 0) {
		buildKind = (gg.debugSlot >= 0) ? TowerKind(gg.debugSlot) : TowerKind::Vulcan;
		TryPlaceTower(gg.debugPlaceC, gg.debugPlaceR);
		buildKind.reset();
		SelectTower(nextTowerId - 1);
	}
	if (gg.debugStartWave) {
		TriggerNextWave();
	}
}

bool ScenePlay::KeyJustPressed(int key) {
	bool down = bool(gg.keyboard[key]);
	bool fired = down && !keyPrev[key];
	keyPrev[key] = down;
	return fired;
}

void ScenePlay::ResetGame() {
	phase = Phase::Prep;
	paused = false;
	fastMode = false;
	gold = mission.startGold;
	health = mission.maxHealth;
	maxHealth = mission.maxHealth;
	score = 0;
	wave = 0;
	kills = 0;
	waveTimer = 0.f;
	spawnTimer = 0.f;
	nextTowerId = 1;
	nextEnemyId = 1;
	screenShake = 0.f;

	towers.clear();
	enemies.clear();
	projectiles.clear();
	effects.clear();
	floatTexts.clear();
	spawnQueue.clear();

	buildKind.reset();
	selectedTowerId = -1;
	hoverSlot = -1;
	hoverInGrid = false;
	hoverValid = false;

	for (auto& row : grid) row.fill(0);
	for (auto const& rc : mission.obstacles) {
		for (int32_t r = rc.r0; r <= rc.r1; ++r) {
			for (int32_t c = rc.c0; c <= rc.c1; ++c) {
				if (IsInsideGrid(c, r)) grid[r][c] = -1;
			}
		}
	}

	RecomputeFlowFields();
	lastGold = lastScore = lastWave = lastSec = lastHealth = -1;
	lastPhase = phase;
	hudDirty = true;
	sidebarDirty = true;

	SyncHudTexts();
	SyncSidebarTexts();
}

void ScenePlay::RebuildUI() {
	// The HUD buttons are baked into hud_overlay.png; nothing to rebuild.
	ui.Emplace()->InitRoot(gg.scale);
	ui->FillTransRecursive();
}

void ScenePlay::SpawnFloatText(XY pos, std::string const& s, xx::RGBA8 col) {
	if (!gg.uiDefaults.font || floatTexts.size() > 36) return;
	FloatText ft;
	ft.pos = pos;
	ft.duration = 0.85f;
	ft.baseColor = col;
	ft.text.SetEx(gg.uiDefaults.font, s, gg.StageToWorld(pos.x, pos.y), 10.f * gg.scale, col, { 0.5f, 0.5f });
	floatTexts.push_back(std::move(ft));
}

void ScenePlay::SyncHudTexts() {
	auto font = gg.uiDefaults.font;
	if (!font) return;
	auto s = gg.scale;
	int32_t sec = (phase == Phase::Playing) ? (int32_t)std::ceil(std::max(0.f, waveTimer)) : 1;

	if (health != lastHealth || hudDirty) {
		lastHealth = health;
		txtHealth.SetEx(font, std::format("{}", health),
			gg.StageToWorld(70.f, 26.5f), 9.5f * s, { 255, 224, 90, 255 }, { 0.f, 0.5f });
	}
	if (gold != lastGold || hudDirty) {
		lastGold = gold;
		txtGold.SetEx(font, std::format("${}", gold),
			gg.StageToWorld(240.f, 21.f + cHudShiftY), 9.f * s, { 255, 224, 90, 255 }, { 0.f, 0.5f });
	}
	if (score != lastScore || hudDirty) {
		lastScore = score;
		txtScore.SetEx(font, std::format("{}", score),
			gg.StageToWorld(379.f, 21.f + cHudShiftY), 9.f * s, { 255, 224, 90, 255 }, { 0.f, 0.5f });
	}
	if (sec != lastSec || phase != lastPhase || hudDirty) {
		lastSec = sec;
		lastPhase = phase;
		txtTime.SetEx(font, std::format("{}", sec),
			gg.StageToWorld(59.f, 445.f + cHudShiftY), 9.f * s, { 255, 224, 90, 255 }, { 0.f, 0.5f });
	}
	if (wave != lastWave || hudDirty) {
		lastWave = wave;
		txtLevel.SetEx(font, std::format("{}", wave),
			gg.StageToWorld(441.f, 449.f + cHudShiftY), 9.f * s, { 255, 224, 90, 255 }, { 0.f, 0.5f });
	}
	if (phase != lastPhase || hudDirty) {
		// The plate captions are not baked into the HUD art; draw them like the original.
		bool showPause = (phase == Phase::Playing);
		txtStartLabel.SetEx(font, showPause ? "PAUSE" : "START",
			gg.StageToWorld(45.f, 489.f), 10.f * s, { 120, 235, 250, 255 }, { 0.5f, 0.5f });
		txtSendLabel.SetEx(font, "SEND NEXT WAVE",
			gg.StageToWorld(162.f, 489.f), 10.f * s, { 120, 235, 250, 255 }, { 0.5f, 0.5f });
		// QUIT (top right) and MUTE (bottom right) captions are dynamic too.
		txtQuitLabel.SetEx(font, "QUIT", gg.StageToWorld(640.f, 28.f), 8.5f * s, { 0, 255, 255, 255 }, { 0.5f, 0.5f });
		txtMuteLabel.SetEx(font, "MUTE", gg.StageToWorld(643.f, 494.f), 8.5f * s, { 0, 255, 255, 255 }, { 0.5f, 0.5f });
	}
	hudDirty = false;
}

static void SplitLines(std::string_view src, std::array<std::string, 3>& out) {
	out[0].clear(); out[1].clear(); out[2].clear();
	int idx = 0;
	size_t start = 0;
	while (start <= src.size() && idx < 3) {
		auto nl = src.find('\n', start);
		auto piece = src.substr(start, (nl == std::string_view::npos) ? std::string_view::npos : nl - start);
		out[idx++] = piece;
		if (nl == std::string_view::npos) break;
		start = nl + 1;
	}
}

void ScenePlay::SyncSidebarTexts() {
	auto font = gg.uiDefaults.font;
	if (!font) return;
	auto s = gg.scale;

	std::optional<TowerKind> showKind;
	int32_t showLv = 0;
	bool isPlaced = false;

	if (auto* t = FindTowerById(selectedTowerId)) {
		showKind = t->kind;
		showLv = t->level;
		isPlaced = true;
	} else if (hoverSlot >= 0 && hoverSlot < (int32_t)TowerKind::Count) {
		showKind = (TowerKind)hoverSlot;
	} else if (buildKind.has_value()) {
		showKind = *buildKind;
	}

	if (!showKind.has_value()) {
		txtInfoTitle.Clear();
		txtInfoDesc1.Clear();
		txtInfoDesc2.Clear();
		txtInfoDesc3.Clear();
		txtInfoCost.Clear();
		txtInfoRange.Clear();
		txtInfoSpeed.Clear();
		txtInfoDamage.Clear();
		txtUpgCost.Clear();
		txtUpgRange.Clear();
		txtUpgSpeed.Clear();
		txtUpgDamage.Clear();
		txtUpgTitle.Clear();
		txtSellLabel.Clear();
		txtSellValue.Clear();
		txtUpgradeLabel.Clear();
		sidebarDirty = false;
		return;
	}

	auto const& def = gg.GetTowerDef(*showKind);
	auto const& cur = def.lv[showLv];

	std::string title = def.name;
	txtInfoTitle.SetEx(font, title, gg.StageToWorld(501.f, 228.f + cHudShiftY), 10.5f * s, { 120, 225, 240, 255 }, { 0.f, 0.5f });

	std::array<std::string, 3> lines;
	SplitLines(def.shortDesc, lines);
	txtInfoDesc1.SetEx(font, lines[0], gg.StageToWorld(501.f, 244.f + cHudShiftY), 8.5f * s, { 225, 232, 238, 255 }, { 0.f, 0.5f });
	if (!lines[1].empty()) txtInfoDesc2.SetEx(font, lines[1], gg.StageToWorld(501.f, 256.f + cHudShiftY), 8.5f * s, { 225, 232, 238, 255 }, { 0.f, 0.5f });
	else txtInfoDesc2.Clear();
	if (!lines[2].empty()) txtInfoDesc3.SetEx(font, lines[2], gg.StageToWorld(501.f, 268.f + cHudShiftY), 8.5f * s, { 225, 232, 238, 255 }, { 0.f, 0.5f });
	else txtInfoDesc3.Clear();

	// Values: the COST rows keep clear of the coin glyph baked at x 637..644, so their
	// numbers are right-aligned to 631 instead of the panel edge.
	txtInfoCost.SetEx(font, std::format("{}", cur.cost), gg.StageToWorld(631.f, 276.f + cHudShiftY), 9.5f * s, { 255, 230, 100, 255 }, { 1.f, 0.5f });
	txtInfoRange.SetEx(font, std::format("{}", (int)cur.range), gg.StageToWorld(643.f, 288.f + cHudShiftY), 9.5f * s, { 130, 165, 255, 255 }, { 1.f, 0.5f });
	txtInfoSpeed.SetEx(font, def.speedName, gg.StageToWorld(643.f, 300.f + cHudShiftY), 9.5f * s, { 235, 235, 235, 255 }, { 1.f, 0.5f });
	txtInfoDamage.SetEx(font, std::format("{}", (int)cur.damage), gg.StageToWorld(643.f, 311.f + cHudShiftY), 9.5f * s, { 255, 110, 110, 255 }, { 1.f, 0.5f });

	if (isPlaced) {
		auto* t = FindTowerById(selectedTowerId);
		int32_t refund = t ? (int32_t)(t->invested * 0.75f) : 0;
		txtSellLabel.SetEx(font, "SELL", gg.StageToWorld(497.f, 339.f), 9.5f * s, { 255, 255, 0, 255 }, { 0.f, 0.5f });
		txtSellValue.SetEx(font, std::format("{} $", refund), gg.StageToWorld(573.f, 339.f), 9.5f * s, { 255, 255, 0, 255 }, { 1.f, 0.5f });
	} else {
		txtSellLabel.Clear();
		txtSellValue.Clear();
	}

	if (isPlaced && def.kind != TowerKind::Wall && showLv < 4) {
		auto const& nxt = def.lv[showLv + 1];
		xx::RGBA8 uc = (gold >= nxt.cost) ? xx::RGBA8{ 255, 230, 100, 255 } : xx::RGBA8{ 255, 95, 95, 255 };
		txtUpgCost.SetEx(font, std::format("{}", nxt.cost), gg.StageToWorld(631.f, 398.f + cHudShiftY), 9.5f * s, uc, { 1.f, 0.5f });
		txtUpgRange.SetEx(font, std::format("{}", (int)nxt.range), gg.StageToWorld(643.f, 418.f + cHudShiftY), 9.5f * s, { 130, 165, 255, 255 }, { 1.f, 0.5f });
		txtUpgSpeed.SetEx(font, def.speedName, gg.StageToWorld(643.f, 430.f + cHudShiftY), 9.5f * s, { 235, 235, 235, 255 }, { 1.f, 0.5f });
		txtUpgDamage.SetEx(font, std::format("{}", (int)nxt.damage), gg.StageToWorld(643.f, 442.f + cHudShiftY), 9.5f * s, { 255, 110, 110, 255 }, { 1.f, 0.5f });
		txtUpgTitle.SetEx(font, std::format("{} {}", def.name, showLv + 2), gg.StageToWorld(501.f, 358.f), 10.5f * s, { 0, 255, 255, 255 }, { 0.f, 0.5f });
		txtUpgradeLabel.SetEx(font, "UPGRADE", gg.StageToWorld(533.f, 466.f), 9.5f * s, { 0, 240, 0, 255 }, { 0.5f, 0.5f });
	} else {
		txtUpgCost.Clear();
		txtUpgRange.Clear();
		txtUpgSpeed.Clear();
		txtUpgDamage.Clear();
		txtUpgTitle.Clear();
		txtUpgradeLabel.Clear();
	}

	sidebarDirty = false;
}

void ScenePlay::SyncOverlayTexts() {
	auto font = gg.uiDefaults.font;
	if (!font) return;
	auto s = gg.scale;
	if (phase == Phase::Victory) {
		txtOverlayTitle.SetEx(font, "MISSION COMPLETE", gg.StageToWorld(241.f, 200.f), 20.f * s, { 100, 255, 170, 255 }, { 0.5f, 0.5f });
		txtOverlayStats.SetEx(font, std::format("SCORE: {}", score),
			gg.StageToWorld(241.f, 240.f), 12.f * s, { 225, 245, 255, 255 }, { 0.5f, 0.5f });
	} else if (phase == Phase::GameOver) {
		txtOverlayTitle.SetEx(font, "LEVEL FAILED", gg.StageToWorld(241.f, 200.f), 20.f * s, { 255, 95, 95, 255 }, { 0.5f, 0.5f });
		txtOverlayStats.SetEx(font, std::format("WAVE {}   SCORE: {}", wave, score),
			gg.StageToWorld(241.f, 240.f), 12.f * s, { 225, 245, 255, 255 }, { 0.5f, 0.5f });
	} else {
		txtOverlayTitle.Clear();
		txtOverlayStats.Clear();
	}
}

void ScenePlay::OnResize(bool modeChanged_) {
	SceneBase::OnResize(modeChanged_);
	hudDirty = true;
	sidebarDirty = true;
	SyncHudTexts();
	SyncSidebarTexts();
	SyncOverlayTexts();
}

void ScenePlay::ComputeBfsTo(bool toBottom, std::array<std::array<int32_t, Game::cCols>, Game::cRows>& dist, int32_t blockC, int32_t blockR) const {
	for (auto& row : dist) row.fill(cInfDist);
	std::queue<std::pair<int32_t, int32_t>> q;

	auto isBlocked = [&](int32_t c, int32_t r) {
		if (!IsInsideGrid(c, r)) return true;
		if (grid[r][c] != 0) return true;
		if (blockC >= 0 && c >= blockC && c <= blockC + 1 && r >= blockR && r <= blockR + 1) return true;
		return false;
	};

	if (toBottom) {
		for (int32_t c = Game::cGateTBCol0; c <= Game::cGateTBCol1; ++c) {
			if (!isBlocked(c, Game::cRows - 1)) {
				dist[Game::cRows - 1][c] = 0;
				q.push({ c, Game::cRows - 1 });
			}
		}
	} else {
		for (int32_t r = Game::cGateLRRow0; r <= Game::cGateLRRow1; ++r) {
			if (!isBlocked(Game::cCols - 1, r)) {
				dist[r][Game::cCols - 1] = 0;
				q.push({ Game::cCols - 1, r });
			}
		}
	}

	static constexpr int32_t dx[4]{ 1, -1, 0, 0 };
	static constexpr int32_t dy[4]{ 0, 0, 1, -1 };
	while (!q.empty()) {
		auto [cx, cy] = q.front();
		q.pop();
		int32_t nd = dist[cy][cx] + 1;
		for (int i = 0; i < 4; ++i) {
			int32_t nx = cx + dx[i];
			int32_t ny = cy + dy[i];
			if (!isBlocked(nx, ny) && nd < dist[ny][nx]) {
				dist[ny][nx] = nd;
				q.push({ nx, ny });
			}
		}
	}
}

void ScenePlay::RecomputeFlowFields() {
	ComputeBfsTo(false, distRight);
	if (mission.dualGate) {
		ComputeBfsTo(true, distBottom);
	}
}

bool ScenePlay::CanPlaceTowerAt(int32_t c, int32_t r, TowerKind kind) const {
	if (gold < gg.GetTowerDef(kind).lv[0].cost) return false;
	if (c < 0 || r < 0 || c + 1 >= Game::cCols || r + 1 >= Game::cRows) return false;

	// Check 2x2 sub-cell occupancy
	for (int32_t dr = 0; dr < 2; ++dr) {
		for (int32_t dc = 0; dc < 2; ++dc) {
			int32_t cc = c + dc, rr = r + dr;
			if (grid[rr][cc] != 0) return false;
			// Keep immediate gate spawn/exit strip unobstructed for clarity
			if (cc == 0 && rr >= Game::cGateLRRow0 && rr <= Game::cGateLRRow1) return false;
			if (cc == Game::cCols - 1 && rr >= Game::cGateLRRow0 && rr <= Game::cGateLRRow1) return false;
			if (mission.dualGate) {
				if (rr == 0 && cc >= Game::cGateTBCol0 && cc <= Game::cGateTBCol1) return false;
				if (rr == Game::cRows - 1 && cc >= Game::cGateTBCol0 && cc <= Game::cGateTBCol1) return false;
			}
		}
	}

	// Don't place directly on top of a ground enemy
	for (auto const& e : enemies) {
		if (e.isAir) continue;
		int32_t ec = (int32_t)((e.pos.x - Game::cGridX) / Game::cSubCell);
		int32_t er = (int32_t)((e.pos.y - Game::cGridY) / Game::cSubCell);
		if (ec >= c && ec <= c + 1 && er >= r && er <= r + 1) return false;
	}

	// Validate path remains open for L->R gate
	std::array<std::array<int32_t, Game::cCols>, Game::cRows> tmpR{};
	ComputeBfsTo(false, tmpR, c, r);
	bool lrOk = false;
	for (int32_t tr = Game::cGateLRRow0; tr <= Game::cGateLRRow1; ++tr) {
		if (tmpR[tr][0] < cInfDist) { lrOk = true; break; }
	}
	if (!lrOk) return false;

	// Ensure all active ground L->R enemies still have a path
	for (auto const& e : enemies) {
		if (e.isAir || e.fromTop) continue;
		int32_t ec = std::clamp((int32_t)((e.pos.x - Game::cGridX) / Game::cSubCell), 0, Game::cCols - 1);
		int32_t er = std::clamp((int32_t)((e.pos.y - Game::cGridY) / Game::cSubCell), 0, Game::cRows - 1);
		if (tmpR[er][ec] >= cInfDist) return false;
	}

	// Validate T->B gate on dual-gate missions
	if (mission.dualGate) {
		std::array<std::array<int32_t, Game::cCols>, Game::cRows> tmpB{};
		ComputeBfsTo(true, tmpB, c, r);
		bool tbOk = false;
		for (int32_t tc = Game::cGateTBCol0; tc <= Game::cGateTBCol1; ++tc) {
			if (tmpB[0][tc] < cInfDist) { tbOk = true; break; }
		}
		if (!tbOk) return false;

		for (auto const& e : enemies) {
			if (e.isAir || !e.fromTop) continue;
			int32_t ec = std::clamp((int32_t)((e.pos.x - Game::cGridX) / Game::cSubCell), 0, Game::cCols - 1);
			int32_t er = std::clamp((int32_t)((e.pos.y - Game::cGridY) / Game::cSubCell), 0, Game::cRows - 1);
			if (tmpB[er][ec] >= cInfDist) return false;
		}
	}

	return true;
}

ScenePlay::Tower* ScenePlay::FindTowerById(int32_t id) {
	if (id <= 0) return nullptr;
	for (auto& t : towers) if (t.id == id) return &t;
	return nullptr;
}

ScenePlay::Tower const* ScenePlay::FindTowerById(int32_t id) const {
	if (id <= 0) return nullptr;
	for (auto const& t : towers) if (t.id == id) return &t;
	return nullptr;
}

ScenePlay::Enemy* ScenePlay::FindEnemyById(int32_t id) {
	if (id <= 0) return nullptr;
	for (auto& e : enemies) if (e.id == id) return &e;
	return nullptr;
}

void ScenePlay::SelectTower(int32_t id) {
	selectedTowerId = id;
	if (id > 0) buildKind.reset();
	sidebarDirty = true;
	RebuildUI();
	SyncSidebarTexts();
}

void ScenePlay::TryPlaceTower(int32_t c, int32_t r) {
	if (!buildKind.has_value()) return;
	auto kind = *buildKind;
	if (!CanPlaceTowerAt(c, r, kind)) {
		gg.PlaySfx(gg.assets.sndError, 0.7f);
		return;
	}
	int32_t cost = gg.GetTowerDef(kind).lv[0].cost;
	gold -= cost;

	Tower t;
	t.id = nextTowerId++;
	t.kind = kind;
	t.c = c;
	t.r = r;
	t.invested = cost;
	towers.push_back(t);
	for (int32_t dr = 0; dr < 2; ++dr) {
		for (int32_t dc = 0; dc < 2; ++dc) {
			grid[r + dr][c + dc] = t.id;
		}
	}
	RecomputeFlowFields();
	gg.PlaySfx(gg.assets.sndBuild, 0.8f);
	SpawnFloatText(t.Center(), std::format("-${}", cost), { 255, 220, 120, 255 });
	hudDirty = true;
	sidebarDirty = true;
}

void ScenePlay::SellSelected() {
	for (size_t i = 0; i < towers.size(); ++i) {
		if (towers[i].id == selectedTowerId) {
			int32_t refund = (int32_t)(towers[i].invested * 0.75f);
			XY pos = towers[i].Center();
			for (int32_t dr = 0; dr < 2; ++dr) {
				for (int32_t dc = 0; dc < 2; ++dc) {
					grid[towers[i].r + dr][towers[i].c + dc] = 0;
				}
			}
			towers.erase(towers.begin() + (ptrdiff_t)i);
			gold += refund;
			selectedTowerId = -1;
			RecomputeFlowFields();
			gg.PlaySfx(gg.assets.sndSell, 0.75f);
			SpawnFloatText(pos, std::format("+${}", refund), { 120, 255, 160, 255 });
			hudDirty = true;
			sidebarDirty = true;
			RebuildUI();
			SyncSidebarTexts();
			return;
		}
	}
}

void ScenePlay::UpgradeSelected() {
	auto* t = FindTowerById(selectedTowerId);
	if (!t || t->kind == TowerKind::Wall || t->level >= 4) return;
	int32_t cost = gg.GetTowerDef(t->kind).lv[t->level + 1].cost;
	if (gold < cost) {
		gg.PlaySfx(gg.assets.sndError, 0.7f);
		return;
	}
	gold -= cost;
	t->level++;
	t->invested += cost;
	gg.PlaySfx(gg.assets.sndBuild, 0.85f);
	SpawnFloatText(t->Center(), std::format("LV.{}", t->level + 1), { 120, 255, 220, 255 });
	hudDirty = true;
	sidebarDirty = true;
	RebuildUI();
	SyncSidebarTexts();
}

void ScenePlay::QueueWave(int32_t w) {
	int32_t eType = (w - 1) % 14;
	bool isAirWave = (w % 6 == 0);
	bool isBossWave = (w % 10 == 0);
	bool isSwarmWave = (!isAirWave && !isBossWave && (w % 4 == 2));

	float baseHp = 22.f * std::pow(1.23f, (float)(w - 1)) * mission.hpMult;
	int32_t count = isBossWave ? 2 : (isSwarmWave ? 18 : (isAirWave ? 8 : 11));
	int32_t baseReward = std::max(2, 2 + (w / 4));

	for (int32_t i = 0; i < count; ++i) {
		SpawnItem it;
		it.fromTop = mission.dualGate && ((i % 2) == 1);
		if (isAirWave) {
			it.type = 14;
			it.isAir = true;
			it.hp = baseHp * 1.15f;
			it.speed = 46.f + std::min(22.f, w * 0.5f);
			it.reward = baseReward + 2;
			it.scoreVal = 18 * w;
			it.lifeCost = 1;
			it.scale = 1.05f;
		} else if (isBossWave) {
			it.type = (w >= 20) ? 13 : 12;
			it.isBoss = true;
			it.hp = baseHp * 7.2f;
			it.speed = 29.f + std::min(12.f, w * 0.2f);
			it.reward = baseReward * 6;
			it.scoreVal = 80 * w;
			it.lifeCost = 3;
			it.scale = 1.38f;
		} else if (isSwarmWave) {
			it.type = (w % 8 == 2) ? 1 : eType;
			it.hp = baseHp * 0.65f;
			it.speed = 62.f + std::min(28.f, w * 0.6f);
			it.reward = std::max(1, baseReward - 1);
			it.scoreVal = 10 * w;
			it.lifeCost = 1;
			it.scale = 0.90f;
		} else {
			it.type = eType;
			it.hp = baseHp;
			it.speed = 42.f + std::min(22.f, w * 0.45f);
			it.reward = baseReward;
			it.scoreVal = 12 * w;
			it.lifeCost = 1;
			it.scale = 1.0f;
		}
		spawnQueue.push_back(it);
	}
	spawnTimer = 0.05f;
}

void ScenePlay::TriggerNextWave() {
	if (phase == Phase::Victory || phase == Phase::GameOver) return;
	if (wave >= mission.totalWaves) return;

	phase = Phase::Playing;
	wave++;
	QueueWave(wave);
	waveTimer = 39.f;
	gg.PlaySfx(gg.assets.sndWave, 0.7f);
	hudDirty = true;
}

void ScenePlay::HandleMouse() {
	auto mp = gg.WorldToStage(gg.mousePos);

	bool mouseLeftDown = bool(gg.mouse[GLFW_MOUSE_BUTTON_LEFT]);
	bool mouseLeftPressed = mouseLeftDown && !mouseLeftPrev;
	mouseLeftPrev = mouseLeftDown;

	bool mouseRightDown = bool(gg.mouse[GLFW_MOUSE_BUTTON_RIGHT]);
	bool mouseRightPressed = mouseRightDown && !mouseRightPrev;
	mouseRightPrev = mouseRightDown;

	if (mouseRightPressed) {
		buildKind.reset();
		SelectTower(-1);
		return;
	}

	if (phase == Phase::Victory || phase == Phase::GameOver) {
		if (mouseLeftPressed) {
			// Any click returns to the mission list.
			gg.PlaySfx(gg.assets.sndClick, 0.75f);
			gg.autoStartScreen = 1;
			gg.SwitchScene<SceneTitle>();
		}
		return;
	}

	// HUD buttons (baked into the overlay).
	float bx, by, bw, bh;
	GetHudButtonRect(0, bx, by, bw, bh);
	hoverStart = HitTestRect(mp, bx, by, bw, bh);
	GetHudButtonRect(1, bx, by, bw, bh);
	hoverSend = HitTestRect(mp, bx, by, bw, bh);
	GetHudButtonRect(2, bx, by, bw, bh);
	hoverQuit = HitTestRect(mp, bx, by, bw, bh);
	GetHudButtonRect(3, bx, by, bw, bh);
	hoverMute = HitTestRect(mp, bx, by, bw, bh);

	// Hover right-sidebar build slots
	int32_t newSlot = -1;
	for (int32_t i = 0; i < (int32_t)TowerKind::Count; ++i) {
		float x, y, w, h;
		GetBuildSlotRect(i, x, y, w, h);
		if (HitTestRect(mp, x, y, w, h)) {
			newSlot = i;
			break;
		}
	}
	if (newSlot != hoverSlot) {
		hoverSlot = newSlot;
		if (hoverSlot >= 0) gg.PlaySfx(gg.assets.sndHover, 0.3f);
		sidebarDirty = true;
	}

	// Grid hover coordinates (snap 2x2 footprint centered on cursor)
	hoverInGrid = (mp.x >= Game::cGridX && mp.x < Game::cGridX + Game::cCols * Game::cSubCell &&
	               mp.y >= Game::cGridY && mp.y < Game::cGridY + Game::cRows * Game::cSubCell);
	if (hoverInGrid) {
		hoverC = std::clamp((int32_t)std::floor((mp.x - Game::cGridX) / Game::cSubCell - 0.5f), 0, Game::cCols - 2);
		hoverR = std::clamp((int32_t)std::floor((mp.y - Game::cGridY) / Game::cSubCell - 0.5f), 0, Game::cRows - 2);
		hoverValid = buildKind.has_value() ? CanPlaceTowerAt(hoverC, hoverR, *buildKind) : false;
	} else {
		hoverValid = false;
	}

	if (!mouseLeftPressed) return;

	// HUD: start / pause.
	if (hoverStart) {
		if (phase == Phase::Prep) {
			gg.PlaySfx(gg.assets.sndClick, 0.8f);
			TriggerNextWave();
		} else {
			paused = !paused;
			gg.PlaySfx(gg.assets.sndClick, 0.7f);
		}
		return;
	}
	// HUD: send next wave.
	if (hoverSend) {
		if (phase == Phase::Playing && wave < mission.totalWaves) {
			gg.PlaySfx(gg.assets.sndClick, 0.8f);
			TriggerNextWave();
		}
		return;
	}
	// HUD: quit back to the mission list.
	if (hoverQuit) {
		gg.PlaySfx(gg.assets.sndClick, 0.7f);
		gg.SwitchScene<SceneTitle>();
		return;
	}
	// HUD: mute.
	if (hoverMute) {
		gg.ToggleSound();
		gg.PlaySfx(gg.assets.sndClick, 0.6f);
		return;
	}

	// Click on build slot?
	if (hoverSlot >= 0) {
		gg.PlaySfx(gg.assets.sndClick, 0.7f);
		auto k = (TowerKind)hoverSlot;
		if (buildKind.has_value() && *buildKind == k) {
			buildKind.reset();
		} else {
			buildKind = k;
			SelectTower(-1);
		}
		sidebarDirty = true;
		return;
	}

	// Close button of the info panel.
	if (HitTestRect(mp, 640.f, 220.f + cHudShiftY, 16.f, 16.f)) {
		gg.PlaySfx(gg.assets.sndClick, 0.65f);
		buildKind.reset();
		SelectTower(-1);
		return;
	}

	// Sidebar panel: SELL / UPGRADE plate buttons for the selected tower.
	if (auto* sel = FindTowerById(selectedTowerId)) {
		if (HitTestRect(mp, 490.f, 328.f, 95.f, 20.f)) {
			gg.PlaySfx(gg.assets.sndClick, 0.7f);
			SellSelected();
			return;
		}
		if (sel->kind != TowerKind::Wall && sel->level < 4 && HitTestRect(mp, 490.f, 457.f, 95.f, 20.f)) {
			UpgradeSelected();
			return;
		}
	}

	// Click inside playfield grid
	if (hoverInGrid) {
		int32_t cellC = std::clamp((int32_t)((mp.x - Game::cGridX) / Game::cSubCell), 0, Game::cCols - 1);
		int32_t cellR = std::clamp((int32_t)((mp.y - Game::cGridY) / Game::cSubCell), 0, Game::cRows - 1);
		int32_t hitTid = grid[cellR][cellC];
		if (buildKind.has_value()) {
			if (hitTid > 0) {
				SelectTower(hitTid);
				gg.PlaySfx(gg.assets.sndClick, 0.65f);
			} else {
				TryPlaceTower(hoverC, hoverR);
			}
		} else {
			if (hitTid > 0) {
				SelectTower(hitTid);
				gg.PlaySfx(gg.assets.sndClick, 0.65f);
			} else if (selectedTowerId > 0) {
				SelectTower(-1);
			}
		}
	}
}

void ScenePlay::HandleKeys() {
	if (KeyJustPressed(GLFW_KEY_ESCAPE)) {
		if (buildKind.has_value() || selectedTowerId > 0) {
			buildKind.reset();
			SelectTower(-1);
		} else {
			paused = !paused;
		}
	}
	for (int i = 0; i < 7; ++i) {
		if (KeyJustPressed(GLFW_KEY_1 + i)) {
			buildKind = (TowerKind)i;
			SelectTower(-1);
			gg.PlaySfx(gg.assets.sndClick, 0.65f);
		}
	}
	if (KeyJustPressed(GLFW_KEY_SPACE)) {
		TriggerNextWave();
	}
	if (KeyJustPressed(GLFW_KEY_U)) {
		UpgradeSelected();
	}
	if (KeyJustPressed(GLFW_KEY_S) || KeyJustPressed(GLFW_KEY_DELETE) || KeyJustPressed(GLFW_KEY_BACKSPACE)) {
		SellSelected();
	}
	if (KeyJustPressed(GLFW_KEY_F)) {
		fastMode = !fastMode;
	}
	if (KeyJustPressed(GLFW_KEY_P)) {
		paused = !paused;
	}
	if (KeyJustPressed(GLFW_KEY_M)) {
		gg.ToggleSound();
	}
}

void ScenePlay::StepSpawning(float dt) {
	if (phase != Phase::Playing) return;
	if (!spawnQueue.empty()) {
		spawnTimer -= dt;
		if (spawnTimer <= 0.f) {
			auto it = spawnQueue.front();
			spawnQueue.erase(spawnQueue.begin());
			spawnTimer = it.isBoss ? 1.45f : (it.isAir ? 0.65f : 0.42f);

			Enemy e;
			e.id = nextEnemyId++;
			e.type = it.type;
			e.isAir = it.isAir;
			e.isBoss = it.isBoss;
			e.fromTop = it.fromTop;
			e.hp = e.maxHp = it.hp;
			e.baseSpeed = it.speed;
			e.reward = it.reward;
			e.scoreVal = it.scoreVal;
			e.lifeCost = it.lifeCost;
			e.visualScale = it.scale;

			// Pick open cell on spawn gate edge
			if (e.fromTop) {
				int32_t col = Game::cGateTBCol0 + (e.id % (Game::cGateTBCol1 - Game::cGateTBCol0 + 1));
				if (!e.isAir && distBottom[0][col] >= cInfDist) {
					for (int32_t tc = Game::cGateTBCol0; tc <= Game::cGateTBCol1; ++tc) {
						if (distBottom[0][tc] < cInfDist) { col = tc; break; }
					}
				}
				e.pos = { Game::cGridX + (col + 0.5f) * Game::cSubCell, Game::cGridY + 0.5f * Game::cSubCell };
				e.angle = 3.14159265f * 0.5f;
			} else {
				int32_t row = Game::cGateLRRow0 + (e.id % (Game::cGateLRRow1 - Game::cGateLRRow0 + 1));
				if (!e.isAir && distRight[row][0] >= cInfDist) {
					for (int32_t tr = Game::cGateLRRow0; tr <= Game::cGateLRRow1; ++tr) {
						if (distRight[tr][0] < cInfDist) { row = tr; break; }
					}
				}
				e.pos = { Game::cGridX + 0.5f * Game::cSubCell, Game::cGridY + (row + 0.5f) * Game::cSubCell };
				e.angle = 0.f;
			}
			enemies.push_back(e);
		}
	} else {
		// Check wave victory if all spawned & cleared
		if (wave >= mission.totalWaves && enemies.empty()) {
			phase = Phase::Victory;
			score += health * 150 + gold * 2;
			if (score > gg.highScore) { gg.highScore = score; gg.SaveHighScore(); }
			gg.UnlockNextMission();
			hudDirty = true;
			SyncHudTexts();
			SyncOverlayTexts();
			return;
		}
		// Auto countdown to next wave
		waveTimer -= dt;
		if (waveTimer <= 0.f && wave < mission.totalWaves) {
			TriggerNextWave();
		}
	}
}

void ScenePlay::StepEnemies(float dt) {
	static constexpr int32_t dx[4]{ 1, -1, 0, 0 };
	static constexpr int32_t dy[4]{ 0, 0, 1, -1 };

	for (size_t i = 0; i < enemies.size(); ) {
		auto& e = enemies[i];
		e.animTimer += dt * (e.slowTimer > 0.f ? 5.f : 9.f);
		if (e.hitFlash > 0.f) e.hitFlash = std::max(0.f, e.hitFlash - dt * 5.f);
		if (e.slowTimer > 0.f) {
			e.slowTimer -= dt;
			if (e.slowTimer <= 0.f) e.slowMult = 1.f;
		}

		float spd = e.baseSpeed * e.slowMult;
		bool escaped = false;

		if (e.isAir) {
			float tx = e.fromTop ? e.pos.x : (Game::cGridX + Game::cCols * Game::cSubCell + 10.f);
			float ty = e.fromTop ? (Game::cGridY + Game::cRows * Game::cSubCell + 10.f) : e.pos.y;
			float vx = tx - e.pos.x;
			float vy = ty - e.pos.y;
			float len = std::sqrt(vx * vx + vy * vy);
			if (len <= spd * dt + 4.f) {
				escaped = true;
			} else {
				e.pos.x += (vx / len) * spd * dt;
				e.pos.y += (vy / len) * spd * dt;
				e.angle = std::atan2(vy, vx);
			}
		} else {
			auto const& field = e.fromTop ? distBottom : distRight;
			int32_t c = std::clamp((int32_t)((e.pos.x - Game::cGridX) / Game::cSubCell), 0, Game::cCols - 1);
			int32_t r = std::clamp((int32_t)((e.pos.y - Game::cGridY) / Game::cSubCell), 0, Game::cRows - 1);

			if (field[r][c] == 0) {
				// Exit past border
				e.pos.x += (e.fromTop ? 0.f : 1.f) * spd * dt;
				e.pos.y += (e.fromTop ? 1.f : 0.f) * spd * dt;
				if ((!e.fromTop && e.pos.x > Game::cGridX + Game::cCols * Game::cSubCell + 4.f) ||
				    (e.fromTop && e.pos.y > Game::cGridY + Game::cRows * Game::cSubCell + 4.f)) {
					escaped = true;
				}
			} else {
				int32_t bestD = field[r][c];
				int32_t bc = c, br = r;
				for (int d = 0; d < 4; ++d) {
					int32_t nc = c + dx[d], nr = r + dy[d];
					if (IsInsideGrid(nc, nr) && field[nr][nc] < bestD) {
						bestD = field[nr][nc];
						bc = nc; br = nr;
					}
				}
				XY target{ Game::cGridX + (bc + 0.5f) * Game::cSubCell, Game::cGridY + (br + 0.5f) * Game::cSubCell };
				float vx = target.x - e.pos.x;
				float vy = target.y - e.pos.y;
				float len = std::sqrt(vx * vx + vy * vy);
				if (len > 0.5f) {
					float step = std::min(len, spd * dt);
					e.pos.x += (vx / len) * step;
					e.pos.y += (vy / len) * step;
					e.angle = std::atan2(vy, vx);
				}
			}
		}

		if (escaped) {
			health = std::max(0, health - e.lifeCost);
			screenShake = 0.22f;
			gg.PlaySfx(gg.assets.sndHitBase, 0.85f);
			hudDirty = true;
			enemies.erase(enemies.begin() + (ptrdiff_t)i);
			if (health <= 0) {
				phase = Phase::GameOver;
				if (score > gg.highScore) { gg.highScore = score; gg.SaveHighScore(); }
				SyncHudTexts();
				SyncOverlayTexts();
				RebuildUI();
				return;
			}
			continue;
		}
		++i;
	}
}

void ScenePlay::DamageEnemy(Enemy& e, float dmg) {
	e.hp -= dmg;
	e.hitFlash = 1.f;
}

void ScenePlay::ApplyAreaDamage(XY center, float radius, float dmg, bool hitsAir, float slowFactor, float slowDur) {
	float r2 = radius * radius;
	for (auto& e : enemies) {
		if (e.isAir && !hitsAir) continue;
		if (e.hp <= 0.f) continue;
		float dx = e.pos.x - center.x;
		float dy = e.pos.y - center.y;
		if (dx * dx + dy * dy <= r2) {
			DamageEnemy(e, dmg);
			if (slowDur > 0.f && !e.isAir) {
				e.slowMult = std::min(e.slowMult, slowFactor);
				e.slowTimer = std::max(e.slowTimer, slowDur);
			}
		}
	}
}

void ScenePlay::StepTowers(float dt) {
	for (auto& t : towers) {
		if (t.kind == TowerKind::Wall) continue;
		auto const& def = gg.GetTowerDef(t.kind);
		auto const& st = def.lv[t.level];

		if (t.muzzleTimer > 0.f) t.muzzleTimer = std::max(0.f, t.muzzleTimer - dt);
		if (t.pulseAlpha > 0.f) {
			t.pulseRing += dt * st.range * 2.4f;
			t.pulseAlpha = std::max(0.f, t.pulseAlpha - dt * 2.2f);
		}
		if (t.kind == TowerKind::Freeze) {
			t.fanAnim += dt * 10.f;
		}
		if (t.cooldown > 0.f) {
			t.cooldown -= dt;
			if (t.cooldown > 0.f) continue;
		}

		XY tc = t.Center();
		float r2 = st.range * st.range;

		// Pick closest-to-exit enemy in range (classic TD targeting!)
		int32_t bestIdx = -1;
		int32_t bestDist = cInfDist;
		float bestSq = r2 + 1.f;
		for (size_t i = 0; i < enemies.size(); ++i) {
			auto const& e = enemies[i];
			if (e.hp <= 0.f) continue;
			if (e.isAir && !def.hitsAir) continue;
			if (!e.isAir && !def.hitsGround) continue;
			float dx = e.pos.x - tc.x;
			float dy = e.pos.y - tc.y;
			float d2 = dx * dx + dy * dy;
			if (d2 > r2) continue;

			int32_t ed = cInfDist - 1;
			if (!e.isAir) {
				int32_t ec = std::clamp((int32_t)((e.pos.x - Game::cGridX) / Game::cSubCell), 0, Game::cCols - 1);
				int32_t er = std::clamp((int32_t)((e.pos.y - Game::cGridY) / Game::cSubCell), 0, Game::cRows - 1);
				ed = (e.fromTop ? distBottom : distRight)[er][ec];
			} else {
				ed = (int32_t)(e.fromTop ? (Game::cStageH - e.pos.y) : (Game::cStageW - e.pos.x)) / 4;
			}
			if (ed < bestDist || (ed == bestDist && d2 < bestSq)) {
				bestDist = ed;
				bestSq = d2;
				bestIdx = (int32_t)i;
			}
		}

		if (bestIdx < 0) continue;
		auto& target = enemies[bestIdx];
		t.angle = std::atan2(target.pos.y - tc.y, target.pos.x - tc.x);
		t.cooldown = st.fireDelay;

		if (t.kind == TowerKind::Vulcan) {
			t.muzzleTimer = 0.08f;
			Projectile p;
			p.kind = Projectile::Kind::Bullet;
			p.pos = { tc.x + std::cos(t.angle) * 12.f, tc.y + std::sin(t.angle) * 12.f };
			p.speed = 360.f;
			p.angle = t.angle;
			p.damage = st.damage;
			p.targetId = target.id;
			p.lastTargetPos = target.pos;
			projectiles.push_back(p);
			if (sfxCooldownVulcan <= 0.f) {
				gg.PlaySfx(gg.assets.sndVulcan, 0.32f);
				sfxCooldownVulcan = 0.09f;
			}
		} else if (t.kind == TowerKind::Plasma) {
			Projectile p;
			p.kind = Projectile::Kind::Plasma;
			p.pos = tc;
			p.speed = 210.f;
			p.angle = t.angle;
			p.damage = st.damage;
			p.splash = st.splash;
			p.targetId = target.id;
			p.lastTargetPos = target.pos;
			projectiles.push_back(p);
			gg.PlaySfx(gg.assets.sndPlasma, 0.45f);
		} else if (t.kind == TowerKind::Sam || t.kind == TowerKind::Dca) {
			Projectile p;
			p.kind = (t.kind == TowerKind::Dca) ? Projectile::Kind::AaMissile : Projectile::Kind::Missile;
			p.pos = { tc.x + std::cos(t.angle) * 10.f, tc.y + std::sin(t.angle) * 10.f };
			p.speed = (t.kind == TowerKind::Dca) ? 280.f : 230.f;
			p.angle = t.angle;
			p.damage = st.damage;
			p.splash = st.splash;
			p.targetId = target.id;
			p.lastTargetPos = target.pos;
			projectiles.push_back(p);
			gg.PlaySfx(gg.assets.sndMissile, 0.40f);
		} else if (t.kind == TowerKind::Freeze) {
			t.pulseRing = 12.f;
			t.pulseAlpha = 0.9f;
			ApplyAreaDamage(tc, st.range, st.damage, false, st.slowFactor, st.slowDur);
			Effect fx;
			fx.kind = Effect::Kind::Ice;
			fx.pos = tc;
			fx.duration = 0.35f;
			fx.scale = st.range / 36.f;
			effects.push_back(fx);
			gg.PlaySfx(gg.assets.sndFreeze, 0.32f);
		} else if (t.kind == TowerKind::Sonic) {
			t.pulseRing = 10.f;
			t.pulseAlpha = 1.0f;
			ApplyAreaDamage(tc, st.range, st.damage, false);
			Effect fx;
			fx.kind = Effect::Kind::Sonic;
			fx.pos = tc;
			fx.duration = 0.50f;
			fx.scale = st.range / 36.f;
			effects.push_back(fx);
			gg.PlaySfx(gg.assets.sndSonic, 0.48f);
		}
	}
}

void ScenePlay::StepProjectiles(float dt) {
	for (size_t i = 0; i < projectiles.size(); ) {
		auto& p = projectiles[i];
		p.life -= dt;
		if (p.life <= 0.f) {
			projectiles.erase(projectiles.begin() + (ptrdiff_t)i);
			continue;
		}
		if (auto* tgt = FindEnemyById(p.targetId)) {
			p.lastTargetPos = tgt->pos;
		}
		float dx = p.lastTargetPos.x - p.pos.x;
		float dy = p.lastTargetPos.y - p.pos.y;
		float dist = std::sqrt(dx * dx + dy * dy);
		float step = p.speed * dt;

		if (p.kind == Projectile::Kind::Missile || p.kind == Projectile::Kind::AaMissile) {
			p.smokeTimer -= dt;
			if (p.smokeTimer <= 0.f) {
				p.smokeTimer = 0.05f;
				Effect fx;
				fx.kind = Effect::Kind::Smoke;
				fx.pos = p.pos;
				fx.duration = 0.28f;
				fx.scale = 0.55f;
				effects.push_back(fx);
			}
		}

		if (dist <= step + 6.f) {
			if (p.kind == Projectile::Kind::Bullet) {
				if (auto* tgt = FindEnemyById(p.targetId)) DamageEnemy(*tgt, p.damage);
			} else if (p.kind == Projectile::Kind::Plasma) {
				ApplyAreaDamage(p.lastTargetPos, p.splash, p.damage, false);
				Effect fx;
				fx.kind = Effect::Kind::Sonic;
				fx.pos = p.lastTargetPos;
				fx.duration = 0.36f;
				fx.scale = 0.72f;
				effects.push_back(fx);
				if (sfxCooldownBoom <= 0.f) {
					gg.PlaySfx(gg.assets.sndBoom, 0.35f);
					sfxCooldownBoom = 0.14f;
				}
			} else {
				ApplyAreaDamage(p.lastTargetPos, p.splash, p.damage, true);
				Effect fx;
				fx.kind = Effect::Kind::Boom;
				fx.pos = p.lastTargetPos;
				fx.duration = 0.38f;
				fx.scale = (p.kind == Projectile::Kind::AaMissile) ? 0.85f : 1.05f;
				effects.push_back(fx);
				if (sfxCooldownBoom <= 0.f) {
					gg.PlaySfx(gg.assets.sndBoom, 0.42f);
					sfxCooldownBoom = 0.12f;
				}
			}
			projectiles.erase(projectiles.begin() + (ptrdiff_t)i);
			continue;
		}
		p.angle = std::atan2(dy, dx);
		p.pos.x += (dx / dist) * step;
		p.pos.y += (dy / dist) * step;
		++i;
	}

	// Sweep dead enemies
	for (size_t i = 0; i < enemies.size(); ) {
		auto& e = enemies[i];
		if (e.hp <= 0.f) {
			gold += e.reward;
			score += e.scoreVal;
			kills++;
			hudDirty = true;

			Effect fx;
			fx.kind = e.isAir ? Effect::Kind::Boom : Effect::Kind::Blood;
			fx.pos = e.pos;
			fx.duration = e.isAir ? 0.45f : 0.75f;
			fx.scale = e.isBoss ? 1.45f : 0.75f;
			effects.push_back(fx);

			SpawnFloatText({ e.pos.x, e.pos.y - 6.f }, std::format("+${}", e.reward), { 255, 225, 90, 255 });
			if (sfxCooldownSplat <= 0.f) {
				gg.PlaySfx(e.isAir ? gg.assets.sndBoom : gg.assets.sndSplat, 0.40f);
				sfxCooldownSplat = 0.10f;
			}
			enemies.erase(enemies.begin() + (ptrdiff_t)i);
			continue;
		}
		++i;
	}
}

void ScenePlay::StepEffects(float dt) {
	for (size_t i = 0; i < effects.size(); ) {
		effects[i].age += dt;
		if (effects[i].age >= effects[i].duration) {
			effects.erase(effects.begin() + (ptrdiff_t)i);
		} else {
			++i;
		}
	}
	for (size_t i = 0; i < floatTexts.size(); ) {
		auto& ft = floatTexts[i];
		ft.age += dt;
		ft.pos.y -= 18.f * dt;
		if (ft.age >= ft.duration) {
			floatTexts.erase(floatTexts.begin() + (ptrdiff_t)i);
		} else {
			float a = 1.f - ft.age / ft.duration;
			ft.text.pos = gg.StageToWorld(ft.pos.x, ft.pos.y);
			ft.text.SyncDraw(std::clamp(a, 0.f, 1.f));
			++i;
		}
	}
}

void ScenePlay::StepSim(float dt) {
	sfxCooldownVulcan = std::max(0.f, sfxCooldownVulcan - dt);
	sfxCooldownBoom = std::max(0.f, sfxCooldownBoom - dt);
	sfxCooldownSplat = std::max(0.f, sfxCooldownSplat - dt);

	StepSpawning(dt);
	if (phase == Phase::Victory || phase == Phase::GameOver) return;
	StepEnemies(dt);
	if (phase == Phase::Victory || phase == Phase::GameOver) return;
	StepTowers(dt);
	StepProjectiles(dt);
	StepEffects(dt);
}

void ScenePlay::Update() {
	animClock += gg.delta;
	if (screenShake > 0.f) screenShake = std::max(0.f, screenShake - gg.delta);

	HandleKeys();
	HandleMouse();

	// Screenshot helper: force a selected tower type and a hover cell.
	if (gg.debugSlot >= 0) {
		buildKind = (TowerKind)gg.debugSlot;
		hoverSlot = gg.debugSlot;
		if (gg.debugHoverX >= 0.f) {
			hoverInGrid = true;
			hoverC = std::clamp((int32_t)std::floor((gg.debugHoverX - Game::cGridX) / Game::cSubCell - 0.5f), 0, Game::cCols - 2);
			hoverR = std::clamp((int32_t)std::floor((gg.debugHoverY - Game::cGridY) / Game::cSubCell - 0.5f), 0, Game::cRows - 2);
			hoverValid = CanPlaceTowerAt(hoverC, hoverR, *buildKind);
		}
		sidebarDirty = true;
	}

	if (!paused && (phase == Phase::Prep || phase == Phase::Playing)) {
		float simDt = std::min(gg.delta, 0.05f) * (fastMode ? 2.f : 1.f);
		StepSim(simDt);
	}

	if (hudDirty || phase == Phase::Playing) SyncHudTexts();
	if (sidebarDirty) SyncSidebarTexts();
}

void ScenePlay::DrawTowerSprite(Tower const& t) {
	XY c = t.Center();
	switch (t.kind) {
	case TowerKind::Wall:
		gg.DrawFrameStage(gg.assets.wall, c.x, c.y, { 0.5f, 0.5f });
		break;
	case TowerKind::Vulcan:
		gg.DrawFrameStage(gg.assets.vulcanBase, c.x, c.y, { 0.5f, 0.5f });
		gg.DrawFrameStage(gg.assets.vulcanGun, c.x, c.y, { 0.5f, 0.5f }, { 1.f, 1.f }, xx::RGBA8_White, t.angle + 3.14159265f * 0.5f);
		if (t.muzzleTimer > 0.f) {
			float mx = c.x + std::cos(t.angle) * 18.f;
			float my = c.y + std::sin(t.angle) * 18.f;
			gg.DrawFrameStage(gg.assets.muzzleFlash, mx, my, { 0.5f, 0.5f }, { 0.65f, 0.65f }, xx::RGBA8_White, t.angle);
		}
		break;
	case TowerKind::Plasma:
		gg.DrawFrameStage(gg.assets.plasma, c.x, c.y, { 0.5f, 0.5f }, { 1.f, 1.f }, xx::RGBA8_White, t.angle + 3.14159265f * 0.5f);
		break;
	case TowerKind::Sam:
		gg.DrawFrameStage(gg.assets.sam, c.x, c.y, { 0.5f, 0.5f }, { 1.f, 1.f }, xx::RGBA8_White, t.angle + 3.14159265f * 0.5f);
		break;
	case TowerKind::Dca:
		gg.DrawFrameStage(gg.assets.dca, c.x, c.y, { 0.5f, 0.5f }, { 1.f, 1.f }, xx::RGBA8_White, t.angle + 3.14159265f * 0.5f);
		break;
	case TowerKind::Freeze: {
		gg.DrawFrameStage(gg.assets.vulcanBase, c.x, c.y, { 0.5f, 0.5f }, { 1.f, 1.f }, { 150, 225, 255, 255 });
		int fi = ((int)t.fanAnim) % 7;
		gg.DrawFrameStage(gg.assets.fans[fi], c.x, c.y, { 0.5f, 0.5f }, { 0.88f, 0.88f }, { 130, 235, 255, 255 });
		break;
	}
	case TowerKind::Sonic:
		gg.DrawFrameStage(gg.assets.sonic, c.x, c.y, { 0.5f, 0.5f });
		break;
	default: break;
	}

	// Expanding Freeze / Sonic ring FX
	if (t.pulseAlpha > 0.f) {
		uint8_t a = uint8_t(std::clamp(t.pulseAlpha, 0.f, 1.f) * 210);
		xx::RGBA8 rc = (t.kind == TowerKind::Freeze) ? xx::RGBA8{ 110, 220, 255, a } : xx::RGBA8{ 120, 255, 195, a };
		gg.DrawRingStage(c.x, c.y, t.pulseRing, 0.86f, rc, 0.f, 0.08f * t.pulseAlpha);
	}
}

void ScenePlay::Draw() {
	// Outer backdrop
	gg.DrawRectStage(0.f, 0.f, Game::cStageW, Game::cStageH, { 0, 0, 0, 255 });

	// 1. Arena map background (the original places it 10px below the stage top)
	gg.DrawFrameStage(gg.assets.maps[mission.mapIdx], 0.f, 10.f, { 0.f, 0.f }, { 1.f, 1.f }, mission.tint);

	// 2. Blood decals (under towers/enemies)
	for (auto const& fx : effects) {
		if (fx.kind != Effect::Kind::Blood) continue;
		float u = std::clamp(fx.age / fx.duration, 0.f, 1.f);
		int fi = std::min(11, (int)(u * 12.f));
		uint8_t a = uint8_t((1.f - u * 0.65f) * 255);
		gg.DrawFrameStage(gg.assets.bloodFx[fi], fx.pos.x, fx.pos.y, { 0.5f, 0.5f }, { fx.scale, fx.scale }, { 255, 255, 255, a });
	}

	// 3. Dashed range ring for the selected tower
	if (auto* sel = FindTowerById(selectedTowerId)) {
		XY c = sel->Center();
		float rng = gg.GetTowerDef(sel->kind).lv[sel->level].range;
		if (rng > 0.f) {
			gg.DrawRingStage(c.x, c.y, rng, 0.985f, { 255, 70, 70, 200 }, 24.f, 0.f);
		}
		gg.DrawRectStage(c.x - 16.f, c.y - 16.f, 32.f, 32.f, { 0, 0, 0, 0 }, 0.f, 1.f, { 110, 245, 255, 220 });
	}

	// 4. Towers
	for (auto const& t : towers) DrawTowerSprite(t);

	// 5. Ground enemies + green HP bars
	for (auto const& e : enemies) {
		if (e.isAir) continue;
		auto& frames = gg.assets.enemies[e.type];
		int fi = ((int)e.animTimer) % (int)frames.size();
		xx::RGBA8 col = (e.slowTimer > 0.f) ? xx::RGBA8{ 130, 215, 255, 255 } : xx::RGBA8_White;
		xx::RGBA8 add = (e.hitFlash > 0.f) ? xx::RGBA8{ 180, 120, 120, 255 } : xx::RGBA8{};
		gg.DrawFrameStage(frames[fi], e.pos.x, e.pos.y, { 0.5f, 0.5f }, { e.visualScale, e.visualScale }, col, e.angle, add);

		// HP bar is always visible in the original, drawn above the alien.
		{
			float bw = e.isBoss ? 36.f : 28.f;
			float ratio = std::clamp(e.hp / e.maxHp, 0.f, 1.f);
			float bx = e.pos.x - bw * 0.5f;
			float by = e.pos.y - (e.isBoss ? 24.f : 19.f);
			gg.DrawRectStage(bx - 1.f, by - 1.f, bw + 2.f, 6.f, { 8, 12, 10, 235 });
			gg.DrawRectStage(bx, by, bw * ratio, 4.f, { 70, 255, 60, 255 });
		}
	}

	// 6. Air enemies (above towers with soft shadow)
	for (auto const& e : enemies) {
		if (!e.isAir) continue;
		auto& frames = gg.assets.enemies[e.type];
		int fi = ((int)e.animTimer) % (int)frames.size();
		gg.DrawFrameStage(frames[fi], e.pos.x + 6.f, e.pos.y + 8.f, { 0.5f, 0.5f }, { e.visualScale * 0.9f, e.visualScale * 0.9f }, { 0, 0, 0, 110 }, e.angle);
		xx::RGBA8 add = (e.hitFlash > 0.f) ? xx::RGBA8{ 180, 120, 120, 255 } : xx::RGBA8{};
		gg.DrawFrameStage(frames[fi], e.pos.x, e.pos.y, { 0.5f, 0.5f }, { e.visualScale, e.visualScale }, xx::RGBA8_White, e.angle, add);
		{
			float bw = 28.f;
			float ratio = std::clamp(e.hp / e.maxHp, 0.f, 1.f);
			gg.DrawRectStage(e.pos.x - bw * 0.5f - 1.f, e.pos.y - 21.f, bw + 2.f, 6.f, { 8, 12, 10, 235 });
			gg.DrawRectStage(e.pos.x - bw * 0.5f, e.pos.y - 20.f, bw * ratio, 4.f, { 70, 255, 60, 255 });
		}
	}

	// 7. Projectiles
	for (auto const& p : projectiles) {
		if (p.kind == Projectile::Kind::Bullet) {
			float tx = p.pos.x - std::cos(p.angle) * 7.f;
			float ty = p.pos.y - std::sin(p.angle) * 7.f;
			gg.DrawLineStage(tx, ty, p.pos.x, p.pos.y, 2.f, { 255, 235, 130, 255 });
		} else if (p.kind == Projectile::Kind::Plasma) {
			int fi = ((int)(animClock * 16.f)) % 2;
			gg.DrawFrameStage(gg.assets.plasmaBalls[fi], p.pos.x, p.pos.y, { 0.5f, 0.5f }, { 0.36f, 0.36f });
		} else {
			gg.DrawFrameStage(gg.assets.missile, p.pos.x, p.pos.y, { 0.5f, 0.5f }, { 0.95f, 0.95f }, xx::RGBA8_White, p.angle);
		}
	}

	// 8. Explosions / Sonic / Ice / Smoke FX
	for (auto const& fx : effects) {
		float u = std::clamp(fx.age / fx.duration, 0.f, 1.f);
		if (fx.kind == Effect::Kind::Boom) {
			int fi = std::min(9, (int)(u * 10.f));
			gg.DrawFrameStage(gg.assets.boomFx[fi], fx.pos.x, fx.pos.y, { 0.5f, 0.5f }, { fx.scale, fx.scale });
		} else if (fx.kind == Effect::Kind::Sonic) {
			int fi = std::min(11, (int)(u * 12.f));
			gg.DrawFrameStage(gg.assets.sonicFx[fi], fx.pos.x, fx.pos.y, { 0.5f, 0.5f }, { fx.scale, fx.scale });
		} else if (fx.kind == Effect::Kind::Ice) {
			int fi = std::min(2, (int)(u * 3.f));
			uint8_t a = uint8_t((1.f - u) * 200);
			gg.DrawFrameStage(gg.assets.iceFx[fi], fx.pos.x, fx.pos.y, { 0.5f, 0.5f }, { fx.scale, fx.scale }, { 150, 235, 255, a });
		} else if (fx.kind == Effect::Kind::Smoke) {
			uint8_t a = uint8_t((1.f - u) * 120);
			gg.DrawRectStage(fx.pos.x - 3.f, fx.pos.y - 3.f, 6.f, 6.f, { 210, 210, 210, a }, 3.f);
		}
	}

	// 9. Build ghost preview: 32x32 green cell + red dashed range circle
	if (buildKind.has_value() && hoverInGrid) {
		float gx = Game::cGridX + hoverC * Game::cSubCell;
		float gy = Game::cGridY + hoverR * Game::cSubCell;
		float cx = gx + 16.f;
		float cy = gy + 16.f;
		xx::RGBA8 fillCol = hoverValid ? xx::RGBA8{ 40, 255, 90, 110 } : xx::RGBA8{ 255, 55, 55, 115 };
		float rng = gg.GetTowerDef(*buildKind).lv[0].range;
		if (rng > 0.f) {
			gg.DrawRingStage(cx, cy, rng, 0.985f, { 255, 70, 70, 210 }, 24.f, 0.f);
		}
		gg.DrawRectStage(gx, gy, 32.f, 32.f, fillCol, 0.f);
	}

	// 10. Floating gold / level texts
	for (auto const& ft : floatTexts) {
		ft.text.DrawCached();
	}

	// 11. HUD frame overlay (drawn 10px lower, matching the original stage)
	gg.DrawFrameStage(gg.assets.hudOverlay, 0.f, cHudShiftY);
	// The START / SEND NEXT WAVE plate strip inside the extracted overlay is already at its
	// final position, so redraw that strip unshifted to keep the captions visible.
	{
		xx::Frame strip(gg.assets.hudOverlay.tex, 0, 470, 480, 34, { 0.f, 0.f });
		gg.DrawFrameStage(strip, 0.f, 470.f);
	}

	// 11b. Plate captions (START / PAUSE / SEND NEXT WAVE / QUIT / MUTE)
	txtStartLabel.DrawCached();
	txtSendLabel.DrawCached();
	txtQuitLabel.DrawCached();
	txtMuteLabel.DrawCached();

	// 12. Health bar: reuse the segment strip baked into the HUD overlay (20 segments)
	{
		float hpRatio = (maxHealth > 0) ? std::clamp((float)health / (float)maxHealth, 0.f, 1.f) : 0.f;
		if (hpRatio < 1.f) {
			xx::Frame emptyBar(gg.assets.hudOverlay.tex, 69, 13, 118, 16, { 0.f, 0.f });
			gg.DrawFrameStage(emptyBar, 69.f, 13.f + cHudShiftY, { 0.f, 0.f }, { 1.f, 1.f }, { 58, 78, 72, 255 });
		}
		int32_t hpW = (int32_t)std::round(118.f * hpRatio);
		if (hpW > 0) {
			xx::Frame fullBar(gg.assets.hudOverlay.tex, 69, 13, hpW, 16, { 0.f, 0.f });
			gg.DrawFrameStage(fullBar, 69.f, 13.f + cHudShiftY);
		}
	}

	// 13. Build slot hover focus: cyan frame snapped to the slot rect (no fill so the baked
	//     slot art stays readable).
	if (hoverSlot >= 0 && hoverSlot < (int32_t)TowerKind::Count) {
		float x, y, w, h;
		GetBuildSlotRect(hoverSlot, x, y, w, h);
		gg.DrawRectStage(x, y, w, h, { 0, 0, 0, 0 }, 0.f, 1.5f, { 110, 235, 255, 235 });
	}

	// 14. Hud buttons hover feedback (subtle brightness frame)
	{
		float x, y, w, h;
		if (hoverStart) { GetHudButtonRect(0, x, y, w, h); gg.DrawRectStage(x, y, w, h, { 120, 220, 255, 26 }, 0.f, 1.f, { 90, 200, 240, 140 }); }
		if (hoverSend) { GetHudButtonRect(1, x, y, w, h); gg.DrawRectStage(x, y, w, h, { 120, 220, 255, 26 }, 0.f, 1.f, { 90, 200, 240, 140 }); }
		if (hoverQuit) { GetHudButtonRect(2, x, y, w, h); gg.DrawRectStage(x, y, w, h, { 120, 220, 255, 26 }, 0.f, 1.f, { 90, 200, 240, 140 }); }
		if (hoverMute) { GetHudButtonRect(3, x, y, w, h); gg.DrawRectStage(x, y, w, h, { 120, 220, 255, 26 }, 0.f, 1.f, { 90, 200, 240, 140 }); }
	}

	// 15. Cached HUD & sidebar text
	txtHealth.DrawCached();
	txtGold.DrawCached();
	txtScore.DrawCached();
	txtTime.DrawCached();
	txtLevel.DrawCached();
	txtInfoTitle.DrawCached();
	txtInfoDesc1.DrawCached();
	txtInfoDesc2.DrawCached();
	txtInfoDesc3.DrawCached();
	txtInfoCost.DrawCached();
	txtInfoRange.DrawCached();
	txtInfoSpeed.DrawCached();
	txtInfoDamage.DrawCached();
	txtUpgCost.DrawCached();
	txtUpgRange.DrawCached();
	txtUpgSpeed.DrawCached();
	txtUpgDamage.DrawCached();
	txtUpgTitle.DrawCached();
	txtSellLabel.DrawCached();
	txtSellValue.DrawCached();
	txtUpgradeLabel.DrawCached();

	// 16. Victory / Game Over overlay
	if (phase == Phase::Victory || phase == Phase::GameOver) {
		gg.DrawRectStage(17.f, 73.f, 432.f, 368.f, { 0, 0, 0, 170 });
		xx::RGBA8 oc = (phase == Phase::Victory) ? xx::RGBA8{ 90, 255, 160, 240 } : xx::RGBA8{ 255, 90, 90, 240 };
		gg.DrawRectStage(86.f, 168.f, 310.f, 166.f, { 10, 24, 38, 235 }, 6.f, 1.5f, oc);
		txtOverlayTitle.DrawCached();
		txtOverlayStats.DrawCached();
	}
}
