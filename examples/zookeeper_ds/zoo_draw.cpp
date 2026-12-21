#include "pch.h"
#include "zoo_scene.h"
#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// ---------------------------------------------------------------------------
// low level draw helpers (logical 350x360 stage coordinates -> window pixels)
// ---------------------------------------------------------------------------

void ZooScene::DrawTex(xx::Texture* t, float x, float y, float sx, float sy, xx::RGBA8 color) {
	if (!t) return;
	float w = float(t->size.x) * sx;
	float h = float(t->size.y) * sy;
	if (w <= 0.f || h <= 0.f) return;
	float s = gg.scale;
	xx::UVRect uv = t->Rect();
	gg.Quad().Draw(t, uv, xx::XY{ x + w * 0.5f, y + h * 0.5f } * s, 0.5f, xx::XY{ sx * s, sy * s }, 0.f, 1.f, color);
}

void ZooScene::DrawSubTex(xx::Texture* t, int srcX, int srcY, int srcW, int srcH, float x, float y) {
	if (!t || srcW <= 0 || srcH <= 0) return;
	if (srcX < 0) { srcW += srcX; x -= srcX; srcX = 0; }
	if (srcY < 0) { srcH += srcY; y -= srcY; srcY = 0; }
	if (srcX + srcW > int(t->size.x)) srcW = int(t->size.x) - srcX;
	if (srcY + srcH > int(t->size.y)) srcH = int(t->size.y) - srcY;
	if (srcW <= 0 || srcH <= 0) return;
	float s = gg.scale;
	xx::UVRect uv{ uint16_t(srcX), uint16_t(srcY), uint16_t(srcW), uint16_t(srcH) };
	gg.Quad().Draw(t, uv, xx::XY{ x + srcW * 0.5f, y + srcH * 0.5f } * s, 0.5f, xx::XY{ s, s }, 0.f, 1.f, xx::RGBA8_White);
}

void ZooScene::DrawBtn(xx::Shared<xx::Texture> const tex[3], float x, float y, bool hover) {
	int idx = hover ? (mouseDown ? 2 : 1) : 0;
	DrawTex(tex[idx].pointer, x, y);
}

void ZooScene::DrawDigits(xx::Texture* atlas, int cellW, int cellH, int pitch, int count, long long value, float x, float y) {
	if (!atlas) return;
	if (value < 0) value = 0;
	int digits[16]{};
	int n = 0;
	if (count > 0) {
		n = count;
		long long v = value;
		for (int i = n - 1; i >= 0; --i) {
			digits[i] = int(v % 10);
			v /= 10;
		}
	} else {
		long long v = value;
		do {
			digits[n++] = int(v % 10);
			v /= 10;
		} while (v > 0 && n < 16);
		for (int i = 0; i < n / 2; ++i) std::swap(digits[i], digits[n - 1 - i]);
	}
	float s = gg.scale;
	for (int i = 0; i < n; ++i) {
		int d = digits[i];
		xx::UVRect uv{ uint16_t(d * cellW), 0, uint16_t(cellW), uint16_t(cellH) };
		float dx = x + i * float(pitch);
		gg.Quad().Draw(atlas, uv, xx::XY{ dx + cellW * 0.5f, y + cellH * 0.5f } * s, 0.5f, xx::XY{ s, s }, 0.f, 1.f, xx::RGBA8_White);
	}
}

void ZooScene::DrawTinyNumber(int value, float cx, float y) {
	if (value < 0) value = 0;
	if (value > 99) value = 99;
	int ds[2]{};
	int n = 0;
	if (value >= 10) {
		ds[n++] = value / 10;
		ds[n++] = value % 10;
	} else {
		ds[n++] = value;
	}
	int ws[2]{};
	int total = 0;
	for (int i = 0; i < n; ++i) {
		auto t = A.tiny[ds[i]].pointer;
		ws[i] = t ? int(t->size.x) : 6;
		total += ws[i];
	}
	total -= (n - 1);
	float x = std::floor(cx - float(total) * 0.5f + 0.5f);
	for (int i = 0; i < n; ++i) {
		auto t = A.tiny[ds[i]].pointer;
		if (t) DrawTex(t, x, y);
		x += float(ws[i] - 1);
	}
}

void ZooScene::DrawLvupNeed(int value, float px, float py, float sc, xx::RGBA8 color) {
	// The '-' bar (char 416) persists on every frame of the lvupnumview sprite.
	if (A.tiny_dash) DrawTex(A.tiny_dash.pointer, px - 5.5f * sc, py + 3.f * sc, sc, sc, color);
	if (value <= 0) return;
	if (value >= 100) {
		if (A.tiny_inf) DrawTex(A.tiny_inf.pointer, px, py, sc, sc, color);
		return;
	}
	if (value == 20) {
		if (A.tiny_20) DrawTex(A.tiny_20.pointer, px, py, sc, sc, color);
		return;
	}
	int ds[2]{};
	int n = 0;
	if (value >= 10) {
		ds[n++] = value / 10;
		ds[n++] = value % 10;
	} else {
		ds[n++] = value;
	}
	float x = px;
	for (int i = 0; i < n; ++i) {
		auto t = A.tiny[ds[i]].pointer;
		if (t) {
			DrawTex(t, x, py, sc, sc, color);
			x += float(int(t->size.x) - 1) * sc;
		}
	}
}

// ---------------------------------------------------------------------------
// title / pages / story / hiscore
// ---------------------------------------------------------------------------

void ZooScene::DrawTitle() {
	DrawTex(A.title_bg.pointer, -1.f, -1.f);
	DrawTex(A.title_paper.pointer, 14.f, 9.f);
	DrawTex(A.title_logo.pointer, 50.f, 31.f);
	// sliding animal marquee clipped to the mask rect (stage 20..329 x 235..340)
	// stripX is sprite 80's local _x inside sprite 81: starts at 446.5, -1 per tick, wraps to 476 at <= -26.
	{
		float stageX = 29.5f + stripX - 446.5f; // PNG top-left on stage
		int srcX0 = std::max(0, int(std::ceil(20.f - stageX)));
		int srcX1 = std::min(995, int(std::floor(329.f - stageX)));
		if (srcX1 > srcX0) DrawSubTex(A.title_strip.pointer, srcX0, 0, srcX1 - srcX0, 97, stageX + float(srcX0), 241.5f);
	}
	DrawBtn(A.btn_start, 76.f, 142.f, Rect{ 76, 142, 173, 20 }.Has(mouse.x, mouse.y));
	DrawBtn(A.btn_howto, 76.f, 166.f, Rect{ 76, 166, 197, 20 }.Has(mouse.x, mouse.y));
	DrawBtn(A.btn_story, 76.f, 191.f, Rect{ 76, 191, 99, 20 }.Has(mouse.x, mouse.y));
	DrawBtn(A.btn_hiscore, 75.f, 216.f, Rect{ 75, 216, 138, 20 }.Has(mouse.x, mouse.y));
	DrawTex(A.btn_credit_up.pointer, 259.5f, 329.f);
}

void ZooScene::DrawStory() {
	static int const kFrames[5] = { 3, 8, 13, 18, 23 };
	int ph = std::clamp(storyPhase, 0, 4);
	DrawTex(A.story[kFrames[ph]].pointer, -64.f, -1.f);
}

// ---------------------------------------------------------------------------
// game screen
// ---------------------------------------------------------------------------

void ZooScene::DrawCells() {
	for (int gy = 0; gy < 8; ++gy) {
		for (int gx = 0; gx < 8; ++gx) {
			Cell const& c = cells[gy][gx];
			float x = c.x, y = c.y;
			if (c.face != Face::Empty) {
				if (c.mychara == 9) {
					if (c.face == Face::Orange) {
						DrawTex(A.special_vanish.pointer, x, y);
					} else {
						DrawTex(A.special_tile.pointer, x, y);
						DrawTex(A.koma[std::clamp(komaFrame, 1, 7)].pointer, x + 3.f, y + 4.f);
					}
				} else {
					int a = std::clamp(c.mychara, 1, 8);
					switch (c.face) {
					case Face::Nom: DrawTex(A.face[a][kNom].pointer, x, y); break;
					case Face::Sup: DrawTex(A.face[a][kSup].pointer, x, y); break;
					case Face::Blink: DrawTex(A.face[a][kBlink].pointer, x, y); break;
					case Face::Mad: DrawTex(A.face[a][kMad].pointer, x, y); break;
					case Face::Rays: DrawTex(A.rays[a].pointer, x, y); break;
					default: break;
					}
				}
			}
			if (c.focus) DrawTex(A.focus_corners.pointer, x - 1.f, y - 1.f);
		}
	}
}

void ZooScene::DrawPopups() {
	for (auto const& p : popups) {
		if (!p.alive) continue;
		int n = (p.score >= 1000) ? 4 : (p.score >= 100 ? 3 : 2);
		int v = std::min(p.score, 9999);
		int ds[4]{};
		for (int i = n - 1; i >= 0; --i) {
			ds[i] = v % 10;
			v /= 10;
		}
		for (int i = 0; i < n; ++i) {
			auto t = A.pop[ds[i]].pointer;
			if (!t) continue;
			float px = p.x + (float(i) - float(n - 1) * 0.5f) * 8.6f - 5.5f;
			DrawTex(t, px, p.y - 7.f);
		}
	}
}

void ZooScene::DrawHudTop() {
	DrawTex(A.hud_scorebox.pointer, 104.f, 5.f);
	DrawDigits(A.digits_white.pointer, 14, 15, 14, 6, std::min(score, 999999), 121.f, 18.f);
	DrawTex(A.hud_logo.pointer, 14.5f, 5.f);
	DrawDigits(A.digits_brown.pointer, 10, 14, 9, 0, level, 251.f, 3.f);
	static float const kCheckerX[9] = { 0, 207.f, 221.f, 234.f, 248.f, 261.f, 274.f, 289.f, 302.f };
	static float const kCheckerY[9] = { 0, 15.5f, 15.5f, 15.5f, 15.5f, 15.5f, 16.f, 16.f, 16.f };
	static float const kCnumX[9] = { 0, 214.f, 228.f, 241.f, 254.5f, 268.f, 282.f, 295.5f, 308.5f };
	for (int i = 1; i <= 8; ++i) {
		if (!checkerVisible[i]) continue;
		auto t = checkerDim[i] ? A.checker_dim[i].pointer : A.checker_col[i].pointer;
		DrawTex(t, kCheckerX[i], kCheckerY[i]);
	}
	for (int i = 1; i <= 8; ++i) {
		if (!checkerVisible[i]) continue;
		DrawTinyNumber(cnumVal[i], kCnumX[i], 29.f);
	}
	if (lvupViewMode == 0) DrawLvupNeed(lvupnum, 308.f, 20.f);
	else DrawLvupNeed(level >= 10 ? 100 : lvupnum, 321.f, 20.f);
}

void ZooScene::DrawTimerBar() {
	DrawTex(A.hud_time.pointer, 18.5f, 345.f);
	if (gageDanger == 0) {
		DrawTex(A.bar_bg.pointer, 55.f, 345.f);
	} else {
		bool light = ((dangerFlashTick / 3) % 2) == 0;
		DrawTex((light ? A.bar_light : A.bar_bg).pointer, 55.f, 345.f);
	}
	float sx = std::clamp(gageXScale, 0.f, 100.f) / 100.f;
	if (sx > 0.f) DrawTex((gageDanger ? A.bar_red : A.bar_yellow).pointer, 55.f, 345.f, sx, 1.f);
}

void ZooScene::DrawHudBottom() {
	auto drawOne = [&](xx::Shared<xx::Texture> const tex[3], float x, float y, float w, float h) {
		bool hv = Rect{ x, y, w, h }.Has(mouse.x, mouse.y);
		int idx = hv ? (mouseDown ? 2 : 1) : 0;
		DrawTex(tex[idx].pointer, x, y);
	};
	drawOne(A.hud_sound, 268.f, 341.5f, 16.f, 15.f);
	drawOne(A.hud_pause, 284.f, 341.5f, 25.f, 15.f);
	drawOne(A.hud_quit, 312.f, 341.5f, 19.f, 15.f);
}

void ZooScene::DrawGameOver() {
	DrawTex(A.go_bubble.pointer, 109.f, 69.f);
	DrawTex(A.go_zookeeper.pointer, 35.f, 109.5f);
	int af = (goArmTick % 10) + 1;
	DrawTex(A.go_arm[std::clamp(af, 1, 10)].pointer, 161.f, 73.f);
	DrawTex(A.go_boss.pointer, 179.f, 106.f, 2.f, 2.f);
	// big score (edit text "score" at 32px pitch) then "点" is part of go_zookeeper art
	DrawDigits(A.digits_go.pointer, 32, 36, 32, 6, std::min(score, 999999), 113.f, 266.f);
	DrawBtn(A.go_retry, 24.5f, 315.f, Rect{ 24.5f, 315, 55, 15 }.Has(mouse.x, mouse.y));
	DrawBtn(A.go_submit, 118.5f, 315.f, Rect{ 118.5f, 315, 113, 15 }.Has(mouse.x, mouse.y));
	DrawBtn(A.go_title, 271.f, 315.f, Rect{ 271, 315, 51, 15 }.Has(mouse.x, mouse.y));
}

void ZooScene::DrawGame() {
	DrawTex(A.board_bg.pointer, 5.f, 7.f);
	if (st != State::GameOverScreen) {
		DrawCells();
		DrawPopups();
	}
	DrawTex(A.game_frame.pointer, -1.f, -13.f);
	DrawHudTop();
	if (st == State::GameOverScreen) {
		DrawGameOver();
		return;
	}
	DrawTimerBar();
	DrawHudBottom();
	if (st == State::GamePause) {
		int pi = std::clamp(pauseIndex, 1, 7);
		DrawTex(A.pause_anim[pi].pointer, 7.f, 53.f);
		DrawTex(A.pause_active.pointer, 284.f, 341.5f);
	} else if (st == State::GameLevelUp) {
		DrawTex(A.lvlup_banner.pointer, 37.f, 154.f);
	} else if (st == State::GameLvupView) {
		DrawTex(A.lvlup_level.pointer, 80.f, 145.f);
		int ln = std::clamp(level, 1, 10);
		DrawTex(A.lvlup_num[ln].pointer, 243.5f, 145.5f);
		// animal row: colored checkers at 2x + needed count at 4x (load clip actions of sprites 482 / 483)
		if (level < 7) {
			static float const xs[7] = { 0, 25, 50, 75, 98, 121, 148 };
			for (int i = 1; i <= 7; ++i) DrawTex(A.checker_col[i].pointer, 68.5f + xs[i - 1], 193.5f, 2.f, 2.f);
			DrawLvupNeed(lvupnum, 261.5f, 194.5f, 4.f, xx::RGBA8{ 84, 68, 41, 255 });
		} else {
			static float const xs[8] = { 0, 25, 50, 75, 98, 121, 148, 171 };
			for (int i = 1; i <= 8; ++i) DrawTex(A.checker_col[i].pointer, 62.f + xs[i - 1], 194.f, 2.f, 2.f);
			DrawLvupNeed(level >= 10 ? 100 : lvupnum, 278.f, 195.f, 4.f, xx::RGBA8{ 84, 68, 41, 255 });
		}
	} else if (st == State::GameQuit) {
		int qi = std::clamp(quitTick, 1, 13);
		DrawTex(A.quit_anim[qi].pointer, -2.f, -13.f);
	}
}

// ---------------------------------------------------------------------------
// scene draw entry
// ---------------------------------------------------------------------------

void ZooScene::Draw() {
	switch (st) {
	case State::Opening: {
		float t = float(stTime);
		float a = 1.f;
		if (t < 0.5f) a = t / 0.5f;
		else if (t > 3.4f) a = std::max(0.f, 1.f - (t - 3.4f) / 0.6f);
		if (a > 0.f && t < 4.2f) {
			uint8_t al = uint8_t(std::clamp(a, 0.f, 1.f) * 255.f);
			DrawTex(A.robot_logo.pointer, 108.f, 77.f, 1.f, 1.f, xx::RGBA8{ 255, 255, 255, al });
		}
		break;
	}
	case State::Title:
		DrawTitle();
		break;
	case State::Howto1:
		DrawTex(A.page_howto1.pointer, 0.f, 0.f);
		break;
	case State::Howto2:
		DrawTex(A.page_howto2.pointer, 0.f, 0.f);
		break;
	case State::Story:
		DrawStory();
		break;
	case State::Credit:
		DrawTex(A.page_credit.pointer, 0.f, 0.f);
		break;
	case State::HiScore:
		DrawTex(A.title_bg.pointer, -1.f, -1.f);
		DrawTex(A.title_paper.pointer, 14.f, 9.f);
		break;
	case State::GameOverScreen:
		DrawGame();
		break;
	default:
		if (int(st) >= int(State::GameLvupView) && int(st) <= int(State::GameOverBom) && st != State::GameOverScreen) DrawGame();
		else if (st == State::GameOverScreen) DrawGame();
		break;
	}
	SceneBase::Draw();
}
