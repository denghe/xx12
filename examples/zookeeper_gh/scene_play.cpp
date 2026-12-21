#include "pch.h"
#include "game.h"
#include "scene_play.h"
#include "scene_title.h"

static void SetOverlayLines(std::vector<xx::BMText>& out, std::vector<std::string> const& lines, float cx, float startY, float lineStep, float fontSize, xx::RGBA8 col) {
	out.clear();
	out.reserve(lines.size());
	float y = startY;
	for (auto const& line : lines) {
		xx::BMText t;
		t.SetEx(gg.uiDefaults.font, line, Game::StageToWorld(cx, y), fontSize * gg.scale, col);
		out.push_back(std::move(t));
		y += lineStep;
	}
}

void ScenePlay::Init() {
	mouseDownPrev = bool(gg.mouse[GLFW_MOUSE_BUTTON_LEFT]);
	keyPrev.fill(false);
	StartNewGame();
}

int32_t ScenePlay::RandomKind() {
	int32_t maxK = ActiveAnimalCount();
	std::uniform_int_distribution<int32_t> dist(1, maxK);
	return dist(rng);
}

void ScenePlay::StartNewGame() {
	level = 1;
	lvupnum = level + 2;
	score = 0;
	chain = 0;
	std::fill(std::begin(vcheck), std::end(vcheck), 0);
	remainOne = 0;
	remainWarned = false;
	timerPct = 50.f;
	ftimeSec = std::max(5.f, 55.f - level * 5.f);
	lowTimeTick = 0.f;
	lowTimeWarn = false;
	hasSel = false;
	dragging = false;
	isBomSwap = false;
	state = State::Playing;
	stateTimer = 0.f;
	popups.clear();

	InitBoard(true);
	gg.PlayBgm(gg.assets.sndGame, 0.45f);
	RefreshHudTexts();
	RefreshOverlayTexts();
	RebuildUI();
}

void ScenePlay::InitBoard(bool dropIn) {
	int32_t tries = 0;
	do {
		for (int y = 0; y < N; ++y) {
			for (int x = 0; x < N; ++x) {
				int32_t k = 1;
				for (int attempt = 0; attempt < 20; ++attempt) {
					k = RandomKind();
					if (x >= 2 && board[y][x - 1].kind == k && board[y][x - 2].kind == k) continue;
					if (y >= 2 && board[y - 1][x].kind == k && board[y - 2][x].kind == k) continue;
					break;
				}
				auto& t = board[y][x];
				t.kind = k;
				t.ox = 0.f;
				t.oy = dropIn ? -float((N - y) * 34 + x * 6 + 40) : 0.f;
				t.fallSpeed = 240.f;
				t.blinkTimer = std::uniform_real_distribution<float>(1.f, 5.f)(rng);
				t.blinkDur = 0.f;
				t.mad = false;
				t.matched = false;
				t.vanishing = false;
			}
		}
		// Small chance to spawn a special manager/bomb tile (type 9) on level >= 2
		if (level >= 2 && std::uniform_int_distribution<int>(0, 2)(rng) == 0) {
			int bx = std::uniform_int_distribution<int>(1, N - 2)(rng);
			int by = std::uniform_int_distribution<int>(1, N - 2)(rng);
			board[by][bx].kind = 9;
		}
		++tries;
	} while (!HasValidMove() && tries < 20);

	if (dropIn) {
		state = State::Falling;
		gg.PlaySfx(gg.assets.sndFall, 0.5f);
	}
}

void ScenePlay::RebuildUI() {
	ui.Emplace()->InitRoot(gg.scale);
	auto addBtn = [&](float cx, float cy, float w, float h, float fontSize, std::string_view label, auto&& onClick) -> xx::LabelButton& {
		XY offset{ cx - Game::cStageW * 0.5f, cy - Game::cStageH * 0.5f };
		auto& btn = ui->Make<xx::LabelButton>()->SetScreenAnchor(xx::ScreenAnchor::Center).Init(1, offset, 0.5f, fontSize, { w, h }, label);
		btn.onClicked = std::forward<decltype(onClick)>(onClick);
		return btn;
	};

	// Bottom HUD buttons (shown unless modal hides/replaces interaction)
	if (state != State::GameOver && state != State::QuitConfirm) {
		addBtn(246.f, 344.f, 36.f, 20.f, 9.f, gg.soundOn ? "SND" : "OFF", [this] {
			gg.ToggleSound();
			gg.delayUpdates.Emplace([this] { RebuildUI(); });
		});
		addBtn(286.f, 344.f, 36.f, 20.f, 9.f, state == State::Paused ? "GO" : "PAU", [this] {
			gg.delayUpdates.Emplace([this] {
				if (state == State::Playing) {
					state = State::Paused;
					gg.PlaySfx(gg.assets.sndPiyo1, 0.7f);
					RefreshOverlayTexts();
					RebuildUI();
				} else if (state == State::Paused) {
					state = State::Playing;
					gg.PlaySfx(gg.assets.sndClick, 0.7f);
					RebuildUI();
				}
			});
		});
		addBtn(325.f, 344.f, 34.f, 20.f, 9.f, "END", [this] {
			gg.delayUpdates.Emplace([this] {
				state = State::QuitConfirm;
				gg.PlaySfx(gg.assets.sndVanish[1], 0.7f);
				RefreshOverlayTexts();
				RebuildUI();
			});
		});
	}

	// Modal overlay buttons
	if (state == State::Paused) {
		addBtn(175.f, 214.f, 160.f, 28.f, 13.f, "RESUME", [this] {
			gg.delayUpdates.Emplace([this] {
				state = State::Playing;
				gg.PlaySfx(gg.assets.sndClick, 0.7f);
				RebuildUI();
			});
		});
		addBtn(175.f, 250.f, 160.f, 28.f, 13.f, "TITLE", [] {
			gg.PlaySfx(gg.assets.sndClick, 0.7f);
			gg.SwitchScene<SceneTitle>();
		});
	} else if (state == State::QuitConfirm) {
		addBtn(175.f, 214.f, 160.f, 28.f, 13.f, "YES, QUIT", [] {
			gg.SwitchScene<SceneTitle>();
		});
		addBtn(175.f, 250.f, 160.f, 28.f, 13.f, "CANCEL", [this] {
			gg.delayUpdates.Emplace([this] {
				state = State::Playing;
				gg.PlaySfx(gg.assets.sndClick, 0.7f);
				RebuildUI();
			});
		});
	} else if (state == State::GameOver) {
		addBtn(175.f, 214.f, 160.f, 28.f, 13.f, "PLAY AGAIN", [this] {
			gg.delayUpdates.Emplace([this] { StartNewGame(); });
		});
		addBtn(175.f, 250.f, 160.f, 28.f, 13.f, "TITLE", [] {
			gg.SwitchScene<SceneTitle>();
		});
	}
}

void ScenePlay::RefreshHudTexts() {
	auto& fnt = gg.uiDefaults.font;
	auto sc = gg.scale;
	txtScore.SetEx(fnt, std::format("{:06d}", score), Game::StageToWorld(196.f, 22.f), 14.f * sc, xx::RGBA8_White, { 1.f, 0.5f });
	std::string lvStr = (level >= 10) ? std::format("LV {}", level) : std::format("LV {}", level);
	txtLevel.SetEx(fnt, lvStr, Game::StageToWorld(56.f, 22.f), 15.f * sc, { 255, 236, 120, 255 });

	int32_t cnt = ActiveAnimalCount();
	for (int i = 1; i <= 8; ++i) {
		if (i <= cnt) {
			int32_t rem = std::max(0, lvupnum - vcheck[i]);
			auto col = (rem == 0) ? xx::RGBA8{ 140, 255, 140, 255 } : (remainOne == i ? xx::RGBA8{ 255, 120, 120, 255 } : xx::RGBA8_White);
			std::string s = (level >= 10) ? std::format("{}", vcheck[i]) : std::format("{}", rem);
			txtQuota[i].SetEx(fnt, s, Game::StageToWorld(214.f + (i - 1) * 14.f, 34.f), 10.f * sc, col);
		}
	}

	txtBanner.SetEx(fnt, "NO MORE MOVES!", Game::StageToWorld(175.f, 191.f), 18.f * sc, { 255, 240, 100, 255 });
}

void ScenePlay::RefreshOverlayTexts() {
	auto& fnt = gg.uiDefaults.font;
	auto sc = gg.scale;
	if (state == State::Paused) {
		txtOverlayTitle.SetEx(fnt, "PAUSED", Game::StageToWorld(175.f, 130.f), 24.f * sc, { 255, 232, 92, 255 });
		SetOverlayLines(txtOverlayLines, { "Take a breather!" }, 175.f, 165.f, 18.f, 13.f, { 240, 240, 220, 255 });
	} else if (state == State::QuitConfirm) {
		txtOverlayTitle.SetEx(fnt, "QUIT GAME?", Game::StageToWorld(175.f, 130.f), 22.f * sc, { 255, 200, 100, 255 });
		SetOverlayLines(txtOverlayLines, { "Return to title screen?" }, 175.f, 165.f, 18.f, 12.f, { 240, 240, 220, 255 });
	} else if (state == State::GameOver) {
		txtOverlayTitle.SetEx(fnt, "TIME UP!", Game::StageToWorld(175.f, 114.f), 26.f * sc, { 255, 120, 100, 255 });
		SetOverlayLines(txtOverlayLines, {
			std::format("SCORE: {:06d}", score),
			std::format("BEST:  {:06d}", gg.highScore),
			std::format("LEVEL: {}", level),
		}, 175.f, 146.f, 18.f, 13.f, { 248, 248, 220, 255 });
	}
}

void ScenePlay::AddPopup(int32_t x, int32_t y, int32_t value, int32_t tier) {
	ScorePopup p;
	p.x = Game::cBoardX + (x + 0.5f) * Game::cCellSize;
	p.y = Game::cBoardY + (y + 0.5f) * Game::cCellSize;
	p.value = value;
	p.life = p.maxLife;
	if (tier >= 2) p.color = { 255, 130, 60, 255 };
	else if (tier == 1) p.color = { 255, 236, 90, 255 };
	else p.color = xx::RGBA8_White;
	float fs = (tier >= 2) ? 16.f : (tier == 1 ? 13.f : 11.f);
	p.text.SetEx(gg.uiDefaults.font, std::format("+{}", value), Game::StageToWorld(p.x, p.y), fs * gg.scale, p.color);
	popups.push_back(std::move(p));
}

bool ScenePlay::FindMatches(bool markOnly) {
	bool found = false;
	for (int y = 0; y < N; ++y)
		for (int x = 0; x < N; ++x)
			board[y][x].matched = false;

	// Horizontal runs
	for (int y = 0; y < N; ++y) {
		int x = 0;
		while (x < N) {
			int k = board[y][x].kind;
			if (k == 0 || k == 9) { ++x; continue; }
			int r = x + 1;
			while (r < N && board[y][r].kind == k) ++r;
			if (r - x >= 3) {
				found = true;
				for (int i = x; i < r; ++i) board[y][i].matched = true;
				if (!markOnly) {
					int len = r - x;
					int addScore = int(level * 10 * std::pow(2.0, len - 3) * std::pow(2.0, std::max(0, chain - 1)));
					if (addScore > 9999) addScore = 9999;
					score += addScore;
					vcheck[k] += len;
					int tier = addScore >= 1000 ? 2 : (addScore >= 100 ? 1 : 0);
					AddPopup((x + r - 1) / 2, y, addScore, tier);
				}
			}
			x = r;
		}
	}

	// Vertical runs
	for (int x = 0; x < N; ++x) {
		int y = 0;
		while (y < N) {
			int k = board[y][x].kind;
			if (k == 0 || k == 9) { ++y; continue; }
			int r = y + 1;
			while (r < N && board[r][x].kind == k) ++r;
			if (r - y >= 3) {
				found = true;
				for (int i = y; i < r; ++i) board[i][x].matched = true;
				if (!markOnly) {
					int len = r - y;
					int addScore = int(level * 10 * std::pow(2.0, len - 3) * std::pow(2.0, std::max(0, chain - 1)));
					if (addScore > 9999) addScore = 9999;
					score += addScore;
					vcheck[k] += len;
					int tier = addScore >= 1000 ? 2 : (addScore >= 100 ? 1 : 0);
					AddPopup(x, (y + r - 1) / 2, addScore, tier);
				}
			}
			y = r;
		}
	}

	return found;
}

bool ScenePlay::CheckSwapCreatesMatch(int32_t x1, int32_t y1, int32_t x2, int32_t y2) const {
	int32_t k1 = board[y1][x1].kind;
	int32_t k2 = board[y2][x2].kind;
	if (k1 == 0 || k2 == 0) return false;
	if (k1 == 9 || k2 == 9) return k1 != k2; // special tile always valid with any animal
	if (k1 == k2) return false;

	auto getK = [&](int x, int y) {
		if (x == x1 && y == y1) return k2;
		if (x == x2 && y == y2) return k1;
		return board[y][x].kind;
	};

	auto checkAt = [&](int cx, int cy) {
		int k = getK(cx, cy);
		if (k == 0 || k == 9) return false;
		int h = 1;
		for (int x = cx - 1; x >= 0 && getK(x, cy) == k; --x) ++h;
		for (int x = cx + 1; x < N && getK(x, cy) == k; ++x) ++h;
		if (h >= 3) return true;
		int v = 1;
		for (int y = cy - 1; y >= 0 && getK(cx, y) == k; --y) ++v;
		for (int y = cy + 1; y < N && getK(cx, y) == k; ++y) ++v;
		return v >= 3;
	};

	return checkAt(x1, y1) || checkAt(x2, y2);
}

bool ScenePlay::HasValidMove() const {
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			if (x + 1 < N && CheckSwapCreatesMatch(x, y, x + 1, y)) return true;
			if (y + 1 < N && CheckSwapCreatesMatch(x, y, x, y + 1)) return true;
		}
	}
	return false;
}

void ScenePlay::BeginSwap(int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	if (std::abs(x1 - x2) + std::abs(y1 - y2) != 1) return;
	hasSel = false;
	dragging = false;
	swapX1 = x1; swapY1 = y1;
	swapX2 = x2; swapY2 = y2;
	stateTimer = 0.f;
	state = State::Swapping;
	gg.PlaySfx(gg.assets.sndCatch, 0.7f);
}

void ScenePlay::TriggerVanishFromMatches() {
	int32_t vanishCount = 0;
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			if (board[y][x].matched) {
				board[y][x].vanishing = true;
				board[y][x].matched = false;
				++vanishCount;
			}
		}
	}
	if (vanishCount > 0) {
		// Original AS1: timeup(vanishnum * chainnum)
		timerPct = std::min(100.f, timerPct + float(vanishCount * std::max(1, chain)));
		int sIdx = std::min(3, std::max(0, chain - 1));
		gg.PlaySfx(gg.assets.sndVanish[sIdx], 0.8f);
		state = State::Vanishing;
		stateTimer = 0.24f;
		RefreshHudTexts();
	}
}

void ScenePlay::TriggerBomClear(int32_t targetKind) {
	int32_t count = 0;
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			if (board[y][x].kind == 9 || board[y][x].kind == targetKind) {
				board[y][x].vanishing = true;
				++count;
			}
		}
	}
	if (count > 0) {
		int32_t add = count * level * 10;
		score += add;
		vcheck[targetKind] += std::max(0, count - 1);
		timerPct = std::min(100.f, timerPct + float(count));
		AddPopup(swapX2, swapY2, add, add >= 1000 ? 2 : 1);
	}
	gg.PlaySfx(gg.assets.sndSpVanish, 0.9f);
	state = State::Vanishing;
	stateTimer = 0.34f;
	RefreshHudTexts();
}

void ScenePlay::ApplyGravityAndRefill() {
	for (int x = 0; x < N; ++x) {
		int writeY = N - 1;
		for (int y = N - 1; y >= 0; --y) {
			if (board[y][x].kind != 0) {
				if (writeY != y) {
					board[writeY][x] = board[y][x];
					board[writeY][x].oy = -float((writeY - y) * Game::cCellSize);
					board[writeY][x].fallSpeed = 240.f;
					board[y][x].kind = 0;
				}
				--writeY;
			}
		}
		int spawnIdx = 1;
		for (int y = writeY; y >= 0; --y) {
			auto& t = board[y][x];
			// Occasional special manager tile (rare, ~1.2% per new tile on level >= 2)
			if (level >= 2 && std::uniform_int_distribution<int>(0, 79)(rng) == 0) {
				t.kind = 9;
			} else {
				t.kind = RandomKind();
			}
			t.ox = 0.f;
			t.oy = -float((writeY + 1 - y + spawnIdx) * Game::cCellSize * 0.65f + 24.f);
			t.fallSpeed = 220.f;
			t.blinkTimer = std::uniform_real_distribution<float>(1.f, 5.f)(rng);
			t.blinkDur = 0.f;
			t.mad = false;
			t.matched = false;
			t.vanishing = false;
			++spawnIdx;
		}
	}
	state = State::Falling;
}

void ScenePlay::UpdateRemainAndLevelUp() {
	int32_t cnt = ActiveAnimalCount();
	int32_t remTypes = 0;
	int32_t lastPos = 0;
	for (int i = 1; i <= cnt; ++i) {
		if (vcheck[i] < lvupnum) {
			++remTypes;
			lastPos = i;
		}
	}
	if (level < 10 && remTypes == 1 && !remainWarned) {
		remainWarned = true;
		remainOne = lastPos;
		gg.PlaySfx(gg.assets.sndPiyo1, 0.8f);
	}
	if (level < 10 && remTypes == 0) {
		// Level Up!
		++level;
		lvupnum = level + 2;
		std::fill(std::begin(vcheck), std::end(vcheck), 0);
		remainOne = 0;
		remainWarned = false;
		timerPct = 50.f;
		ftimeSec = std::max(5.f, 55.f - level * 5.f);
		lowTimeWarn = false;
		lowTimeTick = 0.f;
		gg.PlaySfx(gg.assets.sndClear, 0.9f);
		state = State::LevelUpBanner;
		stateTimer = 1.4f;
		RefreshHudTexts();
		return;
	}
	RefreshHudTexts();
	if (!HasValidMove()) {
		gg.PlaySfx(gg.assets.sndBepBeep, 0.8f);
		state = State::NoMoreBanner;
		stateTimer = 1.2f;
	} else {
		state = State::Playing;
	}
}

void ScenePlay::EnterGameOver() {
	state = State::GameOver;
	gg.lastScore = score;
	gg.lastLevel = level;
	if (score > gg.highScore) {
		gg.highScore = score;
		gg.SaveHighScore();
	}
	gg.StopBgm();
	gg.PlaySfx(gg.assets.sndNoTime, 0.9f);
	RefreshOverlayTexts();
	RebuildUI();
}

bool ScenePlay::KeyPressed(int key) {
	bool down = bool(gg.keyboard[key]);
	bool pressed = down && !keyPrev[key];
	keyPrev[key] = down;
	return pressed;
}

bool ScenePlay::StageToCell(XY p, int32_t& outX, int32_t& outY) const {
	float lx = p.x - Game::cBoardX;
	float ly = p.y - Game::cBoardY;
	if (lx < 0.f || ly < 0.f || lx >= N * Game::cCellSize || ly >= N * Game::cCellSize) return false;
	outX = int32_t(lx / Game::cCellSize);
	outY = int32_t(ly / Game::cCellSize);
	return outX >= 0 && outX < N && outY >= 0 && outY < N;
}

void ScenePlay::OnResize(bool modeChanged_) {
	SceneBase::OnResize(modeChanged_);
	RefreshHudTexts();
	RefreshOverlayTexts();
}

void ScenePlay::Update() {
	float dt = gg.delta;
	animTime += dt;

	// Update popups
	for (size_t i = 0; i < popups.size(); ) {
		auto& p = popups[i];
		p.life -= dt;
		if (p.life <= 0.f) {
			popups.erase(popups.begin() + i);
		} else {
			p.y -= 28.f * dt;
			p.text.pos = Game::StageToWorld(p.x, p.y);
			uint8_t a = uint8_t(std::clamp(p.life / p.maxLife, 0.f, 1.f) * 255.f);
			p.text.color.a = a;
			p.text.SyncDraw();
			++i;
		}
	}

	// Update idle blink timers
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			auto& t = board[y][x];
			if (t.blinkDur > 0.f) t.blinkDur -= dt;
			else {
				t.blinkTimer -= dt;
				if (t.blinkTimer <= 0.f) {
					t.blinkDur = 0.14f;
					t.blinkTimer = std::uniform_real_distribution<float>(2.5f, 7.5f)(rng);
				}
			}
		}
	}

	// Hotkeys
	if (KeyPressed(GLFW_KEY_M)) {
		gg.ToggleSound();
		RebuildUI();
	}
	if (KeyPressed(GLFW_KEY_ESCAPE)) {
		gg.PlaySfx(gg.assets.sndClick, 0.7f);
		gg.SwitchScene<SceneTitle>();
		return;
	}
	if (KeyPressed(GLFW_KEY_P)) {
		if (state == State::Playing) {
			state = State::Paused;
			gg.PlaySfx(gg.assets.sndPiyo1, 0.7f);
			RefreshOverlayTexts();
			RebuildUI();
		} else if (state == State::Paused) {
			state = State::Playing;
			gg.PlaySfx(gg.assets.sndClick, 0.7f);
			RebuildUI();
		}
	}
	if (KeyPressed(GLFW_KEY_R) && state == State::GameOver) {
		StartNewGame();
		return;
	}

	auto mp = Game::WorldToStage(gg.mousePos);
	bool mouseDown = bool(gg.mouse[GLFW_MOUSE_BUTTON_LEFT]);
	bool clicked = mouseDown && !mouseDownPrev;
	bool released = !mouseDown && mouseDownPrev;
	mouseDownPrev = mouseDown;

	if (state == State::Paused || state == State::QuitConfirm || state == State::GameOver) {
		return;
	}

	// Countdown timer (ticks only during active play)
	if (state == State::Playing) {
		timerPct -= (100.f / ftimeSec) * dt;
		if (timerPct <= 15.f && timerPct > 0.f) {
			lowTimeWarn = true;
			lowTimeTick -= dt;
			if (lowTimeTick <= 0.f) {
				lowTimeTick = 0.45f;
				gg.PlaySfx(gg.assets.sndBounce, 0.55f);
			}
		} else {
			lowTimeWarn = false;
			lowTimeTick = 0.f;
		}
		if (timerPct <= 0.f) {
			timerPct = 0.f;
			EnterGameOver();
			return;
		}
	}

	// State machine
	switch (state) {
	case State::Playing: {
		if (clicked) {
			int32_t cx, cy;
			if (StageToCell(mp, cx, cy)) {
				if (hasSel) {
					if (cx == selX && cy == selY) {
						hasSel = false;
					} else if (std::abs(cx - selX) + std::abs(cy - selY) == 1) {
						BeginSwap(selX, selY, cx, cy);
					} else {
						selX = cx; selY = cy;
						dragging = true; dragX = cx; dragY = cy; dragStart = mp;
						gg.PlaySfx(gg.assets.sndSelect, 0.65f);
					}
				} else {
					hasSel = true; selX = cx; selY = cy;
					dragging = true; dragX = cx; dragY = cy; dragStart = mp;
					gg.PlaySfx(gg.assets.sndSelect, 0.65f);
				}
			}
		} else if (dragging && mouseDown) {
			float dx = mp.x - dragStart.x;
			float dy = mp.y - dragStart.y;
			if (std::abs(dx) > 14.f || std::abs(dy) > 14.f) {
				int nx = dragX, ny = dragY;
				if (std::abs(dx) > std::abs(dy)) nx += (dx > 0.f ? 1 : -1);
				else ny += (dy > 0.f ? 1 : -1);
				if (nx >= 0 && nx < N && ny >= 0 && ny < N) {
					BeginSwap(dragX, dragY, nx, ny);
				}
				dragging = false;
			}
		} else if (released) {
			dragging = false;
		}
		break;
	}

	case State::Swapping: {
		constexpr float dur = 0.14f;
		stateTimer += dt;
		float p = std::min(1.f, stateTimer / dur);
		float dx = (swapX2 - swapX1) * Game::cCellSize;
		float dy = (swapY2 - swapY1) * Game::cCellSize;
		board[swapY1][swapX1].ox = dx * p;
		board[swapY1][swapX1].oy = dy * p;
		board[swapY2][swapX2].ox = -dx * p;
		board[swapY2][swapX2].oy = -dy * p;
		if (p >= 1.f) {
			board[swapY1][swapX1].ox = board[swapY1][swapX1].oy = 0.f;
			board[swapY2][swapX2].ox = board[swapY2][swapX2].oy = 0.f;
			std::swap(board[swapY1][swapX1], board[swapY2][swapX2]);

			int k1 = board[swapY1][swapX1].kind;
			int k2 = board[swapY2][swapX2].kind;
			if (k1 == 9 && k2 >= 1 && k2 <= 8) {
				chain = 1;
				TriggerBomClear(k2);
			} else if (k2 == 9 && k1 >= 1 && k1 <= 8) {
				chain = 1;
				TriggerBomClear(k1);
			} else if (FindMatches(false)) {
				chain = 1;
				TriggerVanishFromMatches();
			} else {
				// Invalid swap -> bounce back
				std::swap(board[swapY1][swapX1], board[swapY2][swapX2]);
				board[swapY1][swapX1].mad = true;
				board[swapY2][swapX2].mad = true;
				gg.PlaySfx(gg.assets.sndBuu, 0.7f);
				stateTimer = 0.f;
				state = State::SwapBack;
			}
		}
		break;
	}

	case State::SwapBack: {
		constexpr float dur = 0.14f;
		stateTimer += dt;
		float p = 1.f - std::min(1.f, stateTimer / dur);
		float dx = (swapX2 - swapX1) * Game::cCellSize;
		float dy = (swapY2 - swapY1) * Game::cCellSize;
		board[swapY1][swapX1].ox = dx * p;
		board[swapY1][swapX1].oy = dy * p;
		board[swapY2][swapX2].ox = -dx * p;
		board[swapY2][swapX2].oy = -dy * p;
		if (p <= 0.f) {
			board[swapY1][swapX1].ox = board[swapY1][swapX1].oy = 0.f;
			board[swapY2][swapX2].ox = board[swapY2][swapX2].oy = 0.f;
			board[swapY1][swapX1].mad = false;
			board[swapY2][swapX2].mad = false;
			state = State::Playing;
		}
		break;
	}

	case State::Vanishing: {
		stateTimer -= dt;
		if (stateTimer <= 0.f) {
			for (int y = 0; y < N; ++y) {
				for (int x = 0; x < N; ++x) {
					if (board[y][x].vanishing) {
						board[y][x].kind = 0;
						board[y][x].vanishing = false;
					}
				}
			}
			ApplyGravityAndRefill();
		}
		break;
	}

	case State::Falling: {
		bool moving = false;
		for (int y = 0; y < N; ++y) {
			for (int x = 0; x < N; ++x) {
				auto& t = board[y][x];
				if (t.oy < 0.f) {
					t.fallSpeed += 1200.f * dt;
					t.oy += t.fallSpeed * dt;
					if (t.oy >= 0.f) t.oy = 0.f;
					else moving = true;
				}
			}
		}
		if (!moving) {
			gg.PlaySfx(gg.assets.sndFallEnd, 0.45f);
			if (FindMatches(false)) {
				++chain;
				TriggerVanishFromMatches();
			} else {
				chain = 0;
				UpdateRemainAndLevelUp();
			}
		}
		break;
	}

	case State::LevelUpBanner: {
		stateTimer -= dt;
		if (stateTimer <= 0.f) {
			gg.PlaySfx(gg.assets.sndBepBeep, 0.8f);
			InitBoard(true);
		}
		break;
	}

	case State::NoMoreBanner: {
		stateTimer -= dt;
		if (stateTimer <= 0.f) {
			InitBoard(true);
		}
		break;
	}

	default:
		break;
	}
}

void ScenePlay::Draw() {
	// Checkerboard background behind the 8x8 board
	gg.DrawFrameStage(gg.assets.bgGame, 0.f, 0.f);

	// Draw board tiles
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			auto& t = board[y][x];
			if (t.kind == 0) continue;

			float bx = Game::cBoardX + x * Game::cCellSize + t.ox;
			float by = Game::cBoardY + y * Game::cCellSize + t.oy;
			float cx = bx + Game::cCellSize * 0.5f;
			float cy = by + Game::cCellSize * 0.5f;

			// Selected tile highlight
			if (hasSel && selX == x && selY == y && state == State::Playing) {
				gg.DrawRectStage(bx + 1.f, by + 1.f, Game::cCellSize - 2.f, Game::cCellSize - 2.f, { 255, 235, 80, 120 }, 4.f, 2.f, { 255, 255, 160, 255 });
			}

			// Remain-one warning pulse
			float scale = 1.f;
			if (remainOne == t.kind && state == State::Playing) {
				scale = 1.f + std::sin(animTime * 10.f) * 0.08f;
				gg.DrawRectStage(bx + 1.f, by + 1.f, Game::cCellSize - 2.f, Game::cCellSize - 2.f, { 255, 90, 90, 90 }, 4.f, 1.f, { 255, 120, 120, 220 });
			}

			if (t.vanishing) {
				auto& vf = (t.kind == 9) ? gg.assets.bomVanish : gg.assets.vanish;
				gg.DrawFrameStage(vf, cx, cy, { 0.5f, 0.5f }, { scale, scale });
			} else if (t.kind == 9) {
				gg.DrawFrameStage(gg.assets.bomFace, cx, cy, { 0.5f, 0.5f }, { scale, scale });
				int iconIdx = int(animTime * 8.f) % 7;
				gg.DrawFrameStage(gg.assets.bomIcons[iconIdx], cx, cy, { 0.5f, 0.5f }, { scale, scale });
			} else if (t.kind >= 1 && t.kind <= 8) {
				xx::Frame* f = &gg.assets.animalNom[t.kind];
				if (t.mad) f = &gg.assets.animalMad[t.kind];
				else if (hasSel && selX == x && selY == y) f = &gg.assets.animalSup[t.kind];
				else if (t.blinkDur > 0.f) f = &gg.assets.animalBlink[t.kind];
				gg.DrawFrameStage(*f, cx, cy, { 0.5f, 0.5f }, { scale, scale });
			}
		}
	}

	// Olive frame mask over the board edges (so falling tiles clip cleanly!)
	gg.DrawFrameStage(gg.assets.frameGame, -1.f, -13.f);

	// Top HUD: Level badge
	gg.DrawRectStage(24.f, 10.f, 64.f, 24.f, { 84, 73, 41, 255 }, 4.f, 1.f, { 236, 240, 200, 255 });
	txtLevel.Draw();

	// Top HUD: Score panel
	gg.DrawFrameStage(gg.assets.scoreLabel, 104.f, 5.f);
	txtScore.Draw();

	// Top HUD: Animal quota checkers (1..7 or 1..8)
	int32_t cnt = ActiveAnimalCount();
	for (int i = 1; i <= cnt; ++i) {
		float ix = 214.f + (i - 1) * 14.f;
		bool done = (level < 10 && vcheck[i] >= lvupnum);
		auto& icon = done ? gg.assets.checkerOn[i] : gg.assets.checkerOff[i];
		gg.DrawFrameStage(icon, ix, 18.f, { 0.5f, 0.5f });
		txtQuota[i].Draw();
	}

	// Bottom HUD: Timer bar
	gg.DrawRectStage(38.f, 338.f, 182.f, 12.f, { 54, 46, 26, 255 }, 3.f, 1.f, { 216, 212, 160, 255 });
	float fillW = std::clamp(timerPct / 100.f, 0.f, 1.f) * 178.f;
	xx::RGBA8 barCol = lowTimeWarn ? xx::RGBA8{ 255, 40, 40, 255 } : xx::RGBA8{ 255, 153, 0, 255 };
	if (fillW > 0.5f) {
		gg.DrawRectStage(40.f, 340.f, fillW, 8.f, barCol, 2.f);
	}

	// Floating score popups
	for (auto const& p : popups) {
		p.text.DrawCached();
	}

	// Banners
	if (state == State::LevelUpBanner) {
		gg.DrawRectStage(30.f, 162.f, 290.f, 58.f, { 58, 48, 24, 220 }, 6.f, 2.f, { 255, 232, 100, 255 });
		gg.DrawFrameStage(gg.assets.levelUp, 175.f, 191.f, { 0.5f, 0.5f });
	} else if (state == State::NoMoreBanner) {
		gg.DrawRectStage(38.f, 166.f, 274.f, 50.f, { 58, 48, 24, 225 }, 6.f, 2.f, { 255, 220, 90, 255 });
		txtBanner.DrawCached();
	}

	// Modal overlays
	if (state == State::Paused || state == State::QuitConfirm || state == State::GameOver) {
		gg.DrawRectStage(38.f, 55.f, 274.f, 272.f, { 40, 34, 18, 220 }, 6.f, 2.f, { 232, 224, 150, 255 });
		txtOverlayTitle.DrawCached();
		for (auto const& l : txtOverlayLines) l.DrawCached();
	}

	SceneBase::Draw();
}
