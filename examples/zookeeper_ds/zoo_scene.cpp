#include "pch.h"
#include "zoo_scene.h"
#include "game.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <shellapi.h>

// ---------------------------------------------------------------------------
// setup / flow
// ---------------------------------------------------------------------------

void ZooScene::Init() {
	A.Load();
	ui.Emplace()->InitRoot(gg.scale);
	LoadHiScores();

	for (int gy = 0; gy < 8; ++gy) {
		for (int gx = 0; gx < 8; ++gx) {
			cells[gy][gx] = {};
			cells[gy][gx].x = kCellX0 + gx * kCellStep;
			cells[gy][gx].y = kCellY0 + gy * kCellStep;
		}
	}
	rng = gg.seed ? gg.seed : 0x12345678u;
	musicOn = true;
	GoTitle();
	if (!gg.startState.empty()) ApplyDebug(gg.startState);
}

void ZooScene::ClearUi() {
	if (ui) ui->Clear();
	msgLabel.Reset();
	hiScorePanelBuilt = false;
}

void ZooScene::BeginState(State s) {
	st = s;
	stTime = 0.0;
	if (gg.tour) Log(std::format("state -> {}", int(s)));
}

void ZooScene::PlayBgm(std::string_view name) {
	StopBgm();
	if (!musicOn) return;
	xx::Shared<xx::SoundSource> src;
	if (name == "Snd_opening") src = A.snd_Snd_opening;
	else if (name == "snd_game") src = A.snd_snd_game;
	if (!src) return;
	gg.PlayMusic(src, 0.5f, 0.f, 1.f, true);
	bgmPlaying = true;
	if (gg.tour || gg.autoplay) Log(std::format("PlayBgm {} handle={}", name, gg.sound.bgm.h));
}

void ZooScene::StopBgm() {
	if (bgmPlaying) {
		gg.sound.StopBGM();
		bgmPlaying = false;
	}
}

void ZooScene::Sfx(xx::Shared<xx::SoundSource> const& s, float vol, float pan, float speed) {
	if (!s) return;
	auto h = gg.PlayAudio(s, vol, pan, speed);
	if (gg.tour || gg.autoplay) Log(std::format("Sfx handle={} voices={}", h, gg.GetActiveVoiceCount()));
}

void ZooScene::GoTitle() {
	Log("GoTitle");
	ClearUi();
	StopBgm();
	storyPhase = 0;
	storyTimer = 0.0;
	stripX = 446.5f;
	BeginState(State::Title);
	PlayBgm("Snd_opening");
}

void ZooScene::StartGame() {
	ClearUi();
	// frame 89 initialisation
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			board[y][x] = 0;
			board2[y][x] = 0;
		}
	}
	for (int i = 0; i < 9; ++i) {
		vcheck[i] = 0;
		checkerDim[i] = 1;
		checkerVisible[i] = (i >= 1 && i <= 7) ? 1 : 0;
		cnumVal[i] = 0;
	}
	score = 0;
	level = 1;
	lvupnum = level + 2;
	chainnum = 0;
	shiftNum = 0;
	shiftTime = 1;
	swapPhase = 0;
	fallingnum = 0;
	moveCount = 0;
	vanishnum = 0;
	bomboardnum = 0;
	bomnum = 0;
	remainNum = 0;
	remainCheck = 0;
	remainOne = 0;
	remainpos = 0;
	changeCheck = 0;
	gmode = 0;
	sx1 = sy1 = sx2 = sy2 = 0;
	lvupViewMode = 0;
	komaRunning = true;
	komaTick = 0;
	komaFrame = 1;
	addTick = 0;
	bomPhase = 0;
	goTicks = 0;
	quitTick = 0;
	for (auto& p : popups) p.alive = false;
	for (int gy = 0; gy < 8; ++gy) {
		for (int gx = 0; gx < 8; ++gx) {
			Cell& c = cells[gy][gx];
			c = {};
			c.x = kCellX0 + gx * kCellStep;
			c.y = kCellY0 + gy * kCellStep;
			c.face = Face::Empty;
			c.selSeq = -1;
		}
	}
	TimerReset();
	PlayBgm("snd_game");
	EnterLvupView();
}

void ZooScene::EnterLvupView() {
	BeginState(State::GameLvupView);
	lvupTicks = 0;
	Sfx(A.snd_bepbeep);
	for (int i = 1; i <= 8; ++i) vcheck[i] = 0;
	remainNum = (level < 7) ? 7 : 8;
	remainCheck = 0;
	remainOne = 0;
	remainpos = 0;
	for (int i = 1; i <= 7; ++i) {
		checkerDim[i] = 1;
		cnumVal[i] = 0;
	}
	checkerVisible[8] = (level >= 7) ? 1 : 0;
	checkerDim[8] = 1;
	cnumVal[8] = 0;
	lvupViewMode = (level >= 7) ? 1 : 0;
	Log(std::format("EnterLvupView level={} lvupnum={} score={} remain={}", level, lvupnum, score, remainNum));
}

void ZooScene::EnterNewBoard() {
	Log(std::format("NewBoard level={} bomboardnum={}", level, bomboardnum));
	BeginState(State::GameNewBoard);
	bomboardnum = 0;
	int n = (level < 7) ? 7 : 8;
	for (int i = 0; i < 8; ++i) {
		for (int j = 0; j < 8; ++j) {
			int checky = 0, checkx = 0;
			int theNum = Rnd1(n);
			if (!bomboardnum) {
				int sprndnum = Rnd1(300);
				if (sprndnum == 9) {
					bomboardnum = 1;
					theNum = 9;
				}
			}
			if (i >= 2 && board[i - 1][j] == board[i - 2][j]) checky = board[i - 1][j];
			if (j >= 2 && board[i][j - 1] == board[i][j - 2]) checkx = board[i][j - 1];
			if (theNum == checky || theNum == checkx) {
				int nxtNum = theNum;
				while (nxtNum == checky || nxtNum == checkx) nxtNum = Rnd1(n);
				theNum = nxtNum;
			}
			board[i][j] = theNum;
		}
	}
	fallingnum = 0;
	for (int x = 0; x < 8; ++x) {
		for (int y = 7; y >= 0; --y) {
			Cell& c = cells[y][x];
			c.y = (kCellY0 + y * kCellStep) - 238.f;
			CellResetForChange(c, y, x);
			CellFall(c);
			++fallingnum;
		}
	}
	Sfx(A.snd_fallSnd);
}

void ZooScene::EnterWait() {
	BeginState(State::GameWait);
	gmode = 1;
	TimerStart();
	if (gg.autoplay) {
		std::string bd;
		for (int y = 0; y < 8; ++y) {
			for (int x = 0; x < 8; ++x) bd += char('0' + std::clamp(board[y][x], 0, 9));
			bd += '|';
		}
		Log(std::format("EnterWait score={} level={} lvupnum={} xwidth={:.1f} board={}", score, level, lvupnum, xwidth, bd));
	} else {
		Log(std::format("EnterWait score={} level={} lvupnum={} xwidth={:.1f}", score, level, lvupnum, xwidth));
	}
}

// ---------------------------------------------------------------------------
// timer (mirrors the timer movieclip's reset / gageChange / enterFrame)
// ---------------------------------------------------------------------------

void ZooScene::TimerReset() {
	xwidth = 50.f;
	gageXScale = 50.f;
	gmode = 0;
	noTimeCheck = 0;
	gageDanger = 0;
	dangerFlashTick = 0;
	rmpix = 0.0;
	ftimeMs = float((55 - level * 5) * 1000);
	if (ftimeMs < 1000.f) ftimeMs = 1000.f;
}

void ZooScene::TimerStart() {
	gmode = 1;
	rTimeMs = double(gg.time) * 1000.0;
}

void ZooScene::TimerStop() {
	gmode = 0;
}

void ZooScene::GageChange(float num) {
	xwidth += num;
	if (xwidth <= 0.f) xwidth = 0.f;
	else if (xwidth >= 100.f) xwidth = 100.f;
	if (xwidth <= 15.f) {
		if (noTimeCheck % 7 == 0) Sfx(A.snd_bounce);
		if (noTimeCheck == 0) gageDanger = 1;
		++noTimeCheck;
	} else if (xwidth > 15.f && noTimeCheck >= 1) {
		noTimeCheck = 0;
		gageDanger = 0;
	}
	gageXScale = xwidth;
	if (xwidth <= 0.f) {
		TriggerGameOver();
	}
}

void ZooScene::UpdateTimerDrain(double nowMs) {
	if (gmode != 1) return;
	double addpix = 100.0 * (nowMs - rTimeMs) / double(ftimeMs) + rmpix;
	if (addpix >= 1.0) {
		int movepix = int(std::floor(addpix));
		GageChange(float(-movepix));
		rmpix = addpix - double(movepix);
		rTimeMs = nowMs;
	}
}

void ZooScene::TriggerGameOver() {
	Log(std::format("GameOver trigger score={} level={}", score, level));
	StopBgm();
	BeginState(State::GameOverShake);
	gmode = 0;
	Sfx(A.snd_bomsnd);
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) CellShake(cells[y][x]);
	}
	goTicks = 0;
}

void ZooScene::EnterPause() {
	Log("Pause");
	TimerStop();
	if (musicOn) StopBgm();
	pauseIndex = Rnd(7) + 1;
	BeginState(State::GamePause);
}

void ZooScene::ResumeFromPause() {
	Log("Resume");
	BeginState(State::GameWait);
	if (musicOn) PlayBgm("snd_game");
	TimerStart();
}

void ZooScene::EnterQuit() {
	Log("Quit");
	TimerStop();
	if (musicOn) StopBgm();
	Sfx(A.snd_vanish2);
	quitTick = 1;
	BeginState(State::GameQuit);
}

void ZooScene::EnterFall() {
	BeginState(State::GameFall);
	fallEndPlayed = false;
	fallingnum = 0;
	int n = (level < 7) ? 7 : 8;
	for (int x = 0; x < 8; ++x) {
		for (int y = 7; y >= 0; --y) {
			if (board[y][x] == 0) {
				for (int k = y; k > 0; --k) board[k][x] = board[k - 1][x];
				board[0][x] = Rnd1(n);
				if (!bomboardnum) {
					int sprndnum = Rnd1(300);
					if (sprndnum == 9) {
						bomboardnum = 1;
						board[0][x] = 9;
					}
				}
				for (int k = y; k >= 0; --k) cells[k][x].y -= 34.f;
				++y; // re-check same row
			}
		}
		for (int y = 7; y >= 0; --y) {
			CellResetForChange(cells[y][x], y, x);
			CellFall(cells[y][x]);
			++fallingnum;
		}
	}
}

void ZooScene::EnterVanish() {
	BeginState(State::GameVanish);
	moveCount = 0;
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			if (board2[y][x] != 0) {
				++moveCount;
				CellVanish(cells[y][x]);
				board[y][x] = 0;
			}
		}
	}
	Log(std::format("Vanish cells={} chainnum={}", moveCount, chainnum));
}

void ZooScene::EnterAddScore() {
	BeginState(State::GameAddScore);
	addTick = 0;
	vanishnum = 0;
	// horizontal runs
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 6; ++x) {
			if (board2[y][x] == 0) continue;
			int k = 1;
			while (x + k < 8 && board2[y][x + k] == board2[y][x]) ++k;
			--k;
			if (k >= 2) {
				int len = k + 1;
				vanishnum += len;
				int addscore = level * 10 * (1 << (k - 2)) * (1 << (chainnum - 1));
				if (addscore > 9999) addscore = 9999;
				score += addscore;
				vcheck[board2[y][x]] += len;
				AddPopup(cells[y][x].x + k * 34.f / 2.f + 17.f, cells[y][x].y + 17.f, addscore);
				x += k;
			}
		}
	}
	// vertical runs
	for (int x = 0; x < 8; ++x) {
		for (int y = 0; y < 6; ++y) {
			if (board2[y][x] == 0) continue;
			int k = 1;
			while (y + k < 8 && board2[y + k][x] == board2[y][x]) ++k;
			--k;
			if (k >= 2) {
				int len = k + 1;
				vanishnum += len;
				int addscore = level * 10 * (1 << (k - 2)) * (1 << (chainnum - 1));
				if (addscore > 9999) addscore = 9999;
				score += addscore;
				vcheck[board2[y][x]] += len;
				AddPopup(cells[y][x].x + 17.f, cells[y][x].y + k * 34.f / 2.f + 17.f, addscore);
				y += k;
			}
		}
	}
	Log(std::format("AddScore chain={} vanishnum={} score={} vcheck=[{},{},{},{},{},{},{},{}]", chainnum, vanishnum, score, vcheck[1], vcheck[2], vcheck[3], vcheck[4], vcheck[5], vcheck[6], vcheck[7], vcheck[8]));
}

void ZooScene::EnterNoMoreCheck() {
	BeginState(State::GameNoMoreCheck);
}

void ZooScene::EnterLevelUp() {
	BeginState(State::GameLevelUp);
	++level;
	lvupnum = level + 2;
	Log(std::format("LevelUp -> level={} lvupnum={} score={}", level, lvupnum, score));
	TimerReset();
	fallingnum = 0;
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			++fallingnum;
			CellAllFall(cells[y][x]);
		}
	}
	Sfx(A.snd_clearSnd);
}

void ZooScene::ApplyCountersAndRemain() {
	if (level < 7) {
		remainNum = 7;
		for (int i = 1; i <= 7; ++i) {
			cnumVal[i] = vcheck[i];
			if (vcheck[i] >= lvupnum) {
				--remainNum;
				checkerDim[i] = 0;
			} else {
				remainpos = i;
			}
		}
	} else if (level < 10) {
		remainNum = 8;
		for (int i = 1; i <= 8; ++i) {
			cnumVal[i] = vcheck[i];
			if (vcheck[i] >= lvupnum) {
				--remainNum;
				checkerDim[i] = 0;
			} else {
				remainpos = i;
			}
		}
	} else {
		for (int i = 1; i <= 8; ++i) {
			cnumVal[i] = vcheck[i];
			if (vcheck[i] >= lvupnum) checkerDim[i] = 0;
		}
	}
	if (remainNum == 1 && !remainCheck) {
		Sfx(A.snd_PIYO1);
		remainCheck = 1;
		remainOne = remainpos;
		for (int y = 0; y < 8; ++y) {
			for (int x = 0; x < 8; ++x) CellResetForChange(cells[y][x], y, x);
		}
	}
	Log(std::format("Counters remain={} remainCheck={} remainOne={} cnum=[{},{},{},{},{},{},{},{}]", remainNum, remainCheck, remainOne, cnumVal[1], cnumVal[2], cnumVal[3], cnumVal[4], cnumVal[5], cnumVal[6], cnumVal[7], cnumVal[8]));
}

void ZooScene::AddPopup(float x, float y, int val) {
	for (auto& p : popups) {
		if (!p.alive) {
			p.alive = true;
			p.x = x;
			p.y = y;
			p.score = val;
			p.ticks = 6;
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// board logic
// ---------------------------------------------------------------------------

void ZooScene::CellResetForChange(Cell& c, int gy, int gx) {
	c.anim = Anim::None;
	c.t = 0;
	c.phase = 0;
	c.blinkTicks = 0;
	c.selSeq = -1;
	c.mychara = board[gy][gx];
	if (c.mychara == 0) {
		c.face = Face::Empty;
	} else if (c.mychara == 9) {
		c.face = Face::Nom;
		komaRunning = true;
		komaTick = 0;
		komaFrame = 1;
	} else if (remainCheck && c.mychara == remainOne) {
		c.face = Face::Mad;
	} else {
		c.face = Face::Nom;
	}
}

void ZooScene::CellFall(Cell& c) {
	c.anim = Anim::Fall;
	c.t = 0;
	c.phase = 0;
	c.stepnum = 5.f;
}

void ZooScene::CellXShift(Cell& c, int dir) {
	c.dir = dir;
	c.stepnum = 5.f;
	c.anim = Anim::XShift;
	c.phase = 0;
	c.t = 0;
}

void ZooScene::CellYShift(Cell& c, int dir) {
	c.dir = dir;
	c.stepnum = 5.f;
	c.anim = Anim::YShift;
	c.phase = 0;
	c.t = 0;
}

void ZooScene::CellVanish(Cell& c) {
	c.anim = Anim::Vanish;
	c.t = 0;
	c.phase = 0;
	c.selSeq = -1;
	c.blinkTicks = 0;
	if (c.mychara == 9) {
		c.face = Face::Nom; // pink tile stays; orange pattern appears at rays phase
	} else {
		c.face = Face::Sup;
	}
}

void ZooScene::CellBom(Cell& c) {
	c.anim = Anim::Bom;
	c.t = 0;
	c.movex = -40.f + float(Rnd1(80));
	c.movey = -40.f + float(Rnd1(80));
}

void ZooScene::CellShake(Cell& c) {
	c.anim = Anim::Shake;
	c.t = 0;
	c.dir = (Rnd(2) == 0) ? 1 : -1;
}

void ZooScene::CellAllFall(Cell& c) {
	c.anim = Anim::AllFall;
	c.t = 0;
	c.phase = 0;
	c.stepnum = 5.f;
	c.face = Face::Sup;
	c.selSeq = -1;
	c.blinkTicks = 0;
}

void ZooScene::CellNoMoreFall(Cell& c) {
	c.anim = Anim::NoMoreFall;
	c.t = 0;
	c.phase = 0;
	c.stepnum = 5.f;
	c.selSeq = -1;
	c.blinkTicks = 0;
}

void ZooScene::CellTick(Cell& c, int gy, int gx) {
	float homeY = kCellY0 + gy * kCellStep;
	float homeX = kCellX0 + gx * kCellStep;
	c.endpos = homeY + 238.f; // keep endpos in sync for AllFall / NoMoreFall

	if (c.selSeq >= 0) {
		++c.selSeq;
		if (c.selSeq == 2) c.face = Face::Nom;
		else if (c.selSeq == 7) {
			c.face = Face::Rays;
			c.selSeq = -1;
		}
	}
	if (c.blinkTicks > 0) {
		--c.blinkTicks;
		if (c.blinkTicks == 0 && c.face == Face::Blink) c.face = Face::Nom;
	}
	switch (c.anim) {
	case Anim::None:
		break;
	case Anim::Fall:
		if (c.phase == 0) {
			c.nxtY = c.y + c.stepnum;
			c.phase = 1;
		} else {
			if (c.nxtY >= homeY) {
				c.y = homeY;
				--fallingnum;
				c.anim = Anim::None;
				c.phase = 0;
				if (c.stepnum > 5.f && !(remainCheck && c.mychara == remainOne)) {
					c.face = Face::Blink;
					c.blinkTicks = 3;
				} else {
					c.face = Face::Nom;
					c.blinkTicks = 0;
				}
			} else {
				c.y = c.nxtY;
				c.stepnum += 8.f;
				c.phase = 0;
			}
		}
		break;
	case Anim::AllFall:
	case Anim::NoMoreFall:
		if (c.phase == 0) {
			c.nxtY = c.y + c.stepnum;
			c.phase = 1;
		} else {
			if (c.nxtY >= c.endpos) {
				--fallingnum;
				c.y = homeY;
				c.face = Face::Empty;
				c.anim = Anim::None;
				c.phase = 0;
				c.blinkTicks = 0;
			} else {
				c.y = c.nxtY;
				c.stepnum += 4.f;
				c.phase = 0;
			}
		}
		break;
	case Anim::XShift:
		if (c.phase == 0) {
			c.x += c.stepnum * float(c.dir);
			c.phase = 1;
		} else {
			bool done = (c.dir < 0) ? (c.x <= homeX) : (c.x >= homeX);
			if (done) {
				c.x = homeX;
				--shiftNum;
				c.anim = Anim::None;
				c.phase = 0;
				if (c.face != Face::Mad) c.face = Face::Nom;
				c.blinkTicks = 0;
			} else {
				c.stepnum += 1.f;
				c.phase = 0;
			}
		}
		break;
	case Anim::YShift:
		if (c.phase == 0) {
			c.y += c.stepnum * float(c.dir);
			c.phase = 1;
		} else {
			bool done = (c.dir < 0) ? (c.y <= homeY) : (c.y >= homeY);
			if (done) {
				c.y = homeY;
				--shiftNum;
				c.anim = Anim::None;
				c.phase = 0;
				if (c.face != Face::Mad) c.face = Face::Nom;
				c.blinkTicks = 0;
			} else {
				c.stepnum += 1.f;
				c.phase = 0;
			}
		}
		break;
	case Anim::Vanish:
		++c.t;
		if (c.t == 6) {
			--moveCount;
			c.face = (c.mychara == 9) ? Face::Orange : Face::Rays;
		} else if (c.t >= 10) {
			c.anim = Anim::None;
			c.t = 0;
			c.face = Face::Nom;
		}
		break;
	case Anim::Bom:
		++c.t;
		if ((c.t % 2) == 0) {
			c.x += c.movex;
			c.y += c.movey;
		}
		break;
	case Anim::Shake:
		++c.t;
		if (c.t % 3 == 1) c.x += 3.f * float(c.dir);
		else if (c.t % 3 == 2) c.x -= 3.f * float(c.dir);
		break;
	}
}

bool ZooScene::VanishCheck() {
	for (int i = 0; i < 8; ++i)
		for (int j = 0; j < 8; ++j) board2[i][j] = 0;
	int vnum = 0;
	// horizontal runs
	for (int y = 0; y < 8; ++y) {
		int x = 0;
		while (x < 6) {
			if (board[y][x + 1] == board[y][x]) {
				int k = 2;
				while (x + k < 8 && board[y][x + k] == board[y][x]) ++k;
				if (k > 2) {
					++vnum;
					for (int i = x; i < x + k; ++i) board2[y][i] = board[y][x];
					x += k - 1;
				}
			}
			++x;
		}
	}
	// vertical runs
	for (int x = 0; x < 8; ++x) {
		int y = 0;
		while (y < 6) {
			if (board[y + 1][x] == board[y][x]) {
				int k = 2;
				while (y + k < 8 && board[y + k][x] == board[y][x]) ++k;
				if (k > 2) {
					++vnum;
					for (int i = y; i < y + k; ++i) board2[i][x] = board[y][x];
					y += k - 1;
				}
			}
			++y;
		}
	}
	return vnum > 0;
}

bool ZooScene::CanMoveCheck() {
	int cannum = 0;
	for (int y = 0; y < 8 && !cannum; ++y) {
		for (int x = 0; x < 8 && !cannum; ++x) {
			int theNum = board[y][x];
			if (At(y, x + 1) == theNum) {
				if (At(y + 1, x + 2) == theNum) { ++cannum; break; }
				if (At(y, x + 3) == theNum) { ++cannum; break; }
				if (At(y - 1, x + 2) == theNum) { ++cannum; break; }
				if (At(y + 1, x - 1) == theNum) { ++cannum; break; }
				if (At(y, x - 2) == theNum) { ++cannum; break; }
				if (At(y - 1, x - 1) == theNum) { ++cannum; break; }
			}
			if (At(y, x + 2) == theNum) {
				if (At(y + 1, x + 1) == theNum) { ++cannum; break; }
				if (At(y - 1, x + 1) == theNum) { ++cannum; break; }
			}
			if (At(y + 1, x) == theNum) {
				if (At(y + 2, x - 1) == theNum) { ++cannum; break; }
				if (At(y + 3, x) == theNum) { ++cannum; break; }
				if (At(y + 2, x + 1) == theNum) { ++cannum; break; }
				if (At(y - 1, x - 1) == theNum) { ++cannum; break; }
				if (At(y - 2, x) == theNum) { ++cannum; break; }
				if (At(y - 1, x + 1) == theNum) { ++cannum; break; }
			}
			if (At(y + 2, x) == theNum) {
				if (At(y + 1, x + 1) == theNum) { ++cannum; break; }
				if (At(y + 1, x - 1) == theNum) { ++cannum; break; }
			}
		}
	}
	return cannum != 0;
}

void ZooScene::DoSwapLogic() {
	gmode = 0;
	shiftNum = 0;
	changeCheck = 0;
	int tempnum = board[sy1][sx1];
	board[sy1][sx1] = board[sy2][sx2];
	board[sy2][sx2] = tempnum;
	Cell& c1 = cells[sy1][sx1];
	Cell& c2 = cells[sy2][sx2];
	CellResetForChange(c1, sy1, sx1);
	CellResetForChange(c2, sy2, sx2);
	std::swap(c1.x, c2.x);
	std::swap(c1.y, c2.y);
	if (sy1 == sy2) {
		if (sx2 < sx1) {
			CellXShift(c1, 1);
			CellXShift(c2, -1);
		} else {
			CellXShift(c1, -1);
			CellXShift(c2, 1);
		}
		shiftNum += 2;
	} else if (sy2 < sy1) {
		CellYShift(c1, 1);
		CellYShift(c2, -1);
		shiftNum += 2;
	} else {
		CellYShift(c1, -1);
		CellYShift(c2, 1);
		shiftNum += 2;
	}
	if (shiftTime == 0 && VanishCheck()) {
		TimerStop();
		changeCheck = 1;
	}
}

void ZooScene::StartBomSequence() {
	Log(std::format("Bomb bomnum={}", bomnum));
	BeginState(State::GameBom);
	TimerStop();
	bomPhase = 0;
	Sfx(A.snd_catch1);
}

// ---------------------------------------------------------------------------
// tick logic
// ---------------------------------------------------------------------------

void ZooScene::TickCells() {
	for (int gy = 0; gy < 8; ++gy) {
		for (int gx = 0; gx < 8; ++gx) CellTick(cells[gy][gx], gy, gx);
	}
	for (auto& p : popups) {
		if (p.alive) {
			--p.ticks;
			if (p.ticks <= 0) p.alive = false;
		}
	}
}

void ZooScene::TickGame() {
	switch (st) {
	case State::GameLvupView:
		++lvupTicks;
		if (lvupTicks >= 17) EnterNewBoard();
		break;
	case State::GameLevelUp:
		if (fallingnum == 0) EnterLvupView();
		break;
	case State::GameNewBoard:
		if (fallingnum == 0) {
			Sfx(A.snd_fallend);
			EnterNoMoreCheck();
		}
		break;
	case State::GameNoMoreCheck:
		if (remainNum <= 0) {
			EnterLevelUp();
		} else if (!CanMoveCheck()) {
			Sfx(A.snd_pyoyon);
			fallingnum = 0;
			for (int y = 0; y < 8; ++y) {
				for (int x = 0; x < 8; ++x) {
					++fallingnum;
					CellNoMoreFall(cells[y][x]);
				}
			}
			Sfx(A.snd_fallSnd);
			BeginState(State::GameNoMoreFall);
		} else {
			EnterWait();
		}
		break;
	case State::GameNoMoreFall:
		if (fallingnum == 0) EnterNewBoard();
		break;
	case State::GameWait:
		break;
	case State::GameSwap:
		if (swapPhase == 0) {
			swapPhase = 1;
			DoSwapLogic();
		} else if (shiftNum == 0) {
			if (shiftTime == 0) {
				if (changeCheck) {
					Sfx(A.snd_vanish3);
					chainnum = 0;
					EnterVanish();
				} else {
					shiftTime = 1;
					DoSwapLogic();
				}
			} else {
				EnterWait();
			}
		}
		break;
	case State::GameFall:
		if (fallingnum == 0) {
			if (!fallEndPlayed) {
				fallEndPlayed = true;
				Sfx(A.snd_fallend);
			} else {
				if (VanishCheck()) EnterVanish();
				else EnterNoMoreCheck();
			}
		}
		break;
	case State::GameVanish:
		if (moveCount == 0) {
			++chainnum;
			EnterAddScore();
		}
		break;
	case State::GameAddScore:
		if (addTick == 1) {
			if (chainnum == 1) Sfx(A.snd_PIPO1);
			else if (chainnum == 2) Sfx(A.snd_up1);
			else if (chainnum == 3) Sfx(A.snd_up2);
			else if (chainnum == 4) Sfx(A.snd_up3);
			else Sfx(A.snd_up4);
		} else if (addTick == 4) {
			GageChange(float(vanishnum * chainnum));
			ApplyCountersAndRemain();
		} else if (addTick >= 5) {
			EnterFall();
			return;
		}
		++addTick;
		break;
	case State::GameBom:
		if (bomPhase == 0) {
			moveCount = 0;
			for (int y = 0; y < 8; ++y) {
				for (int x = 0; x < 8; ++x) {
					if (board[y][x] == 9 || board[y][x] == bomnum) {
						++moveCount;
						CellVanish(cells[y][x]);
						board[y][x] = 0;
					}
				}
			}
			Sfx(A.snd_spvanish);
			bomPhase = 1;
		} else if (bomPhase == 1) {
			if (moveCount == 0) {
				vanishnum = 0;
				for (int y = 0; y < 8; ++y) {
					for (int x = 0; x < 8; ++x) {
						if (board[y][x] == 0) {
							vcheck[bomnum] += 1;
							int addscore = level * 10;
							score += addscore;
							++vanishnum;
							AddPopup(cells[y][x].x + 17.f, cells[y][x].y + 17.f, addscore);
						}
					}
				}
				Sfx(A.snd_vanish3);
				bomPhase = 2;
			}
		} else if (bomPhase == 2) {
			GageChange(float(vanishnum));
			bomPhase = 3;
		} else if (bomPhase == 3) {
			ApplyCountersAndRemain();
			bomPhase = 4;
		} else {
			chainnum = 0;
			EnterFall();
		}
		break;
	case State::GamePause:
		break;
	case State::GameQuit:
		++quitTick;
		if (quitTick > 13) GoTitle();
		break;
	case State::GameOverShake:
		++goTicks;
		if (goTicks >= 8) {
			BeginState(State::GameOverBom);
			goTicks = 0;
			Sfx(A.snd_buu);
			for (int y = 0; y < 8; ++y) {
				for (int x = 0; x < 8; ++x) CellBom(cells[y][x]);
			}
		}
		break;
	case State::GameOverBom:
		++goTicks;
		if (goTicks >= 12) {
			BeginState(State::GameOverScreen);
			goArmTick = 0;
			ClearUi();
			goRnum = Rnd(3);
			int bucket = (level <= 1) ? 0 : (level >= 10 ? 9 : level - 1);
			goText = kGoTexts[goRnum][bucket];
			Log(std::format("GameOverScreen bucket={} rnum={} score={} text={}", bucket, goRnum, score, goText));
			auto& lsp = ui->Make<xx::Label>();
			lsp->screenAnchor = xx::ScreenAnchor::None;
			lsp->Init(5, { 210.f, 82.f }, { 0.5f, 0.5f }, 11.5f, xx::RGBA8{ 255, 255, 255, 255 }).SetText(goText);
			msgLabel = lsp;
		}
		break;
	case State::GameOverScreen:
		++goArmTick;
		break;
	default:
		break;
	}
}

void ZooScene::Tick() {
	++dangerFlashTick;
	if (st == State::GamePause) return;
	bool inGame = (int(st) >= int(State::GameLvupView) && int(st) <= int(State::GameOverScreen));
	if (inGame) {
		if (komaRunning) {
			++komaTick;
			komaFrame = (komaTick % 7) + 1;
		}
		TickCells();
		TickGame();
	} else if (st == State::Title) {
		stripX -= 1.f;
		if (stripX <= -26.f) stripX = 476.f;
	}
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------

void ZooScene::OpenUrl(char const* url) {
	wchar_t wurl[512]{};
	if (MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 512) > 0) {
		ShellExecuteW(nullptr, L"open", wurl, nullptr, nullptr, SW_SHOWNORMAL);
	}
}

void ZooScene::HandleGamePlayClick(float px, float py) {
	// HUD buttons
	if (Rect{ 268, 341.5f, 16, 15 }.Has(px, py)) {
		if (musicOn) {
			musicOn = false;
			StopBgm();
		} else {
			musicOn = true;
			if (st == State::GamePause) {
				// paused: music stays stopped until resume
			} else {
				PlayBgm("snd_game");
			}
		}
		return;
	}
	if (Rect{ 284, 341.5f, 25, 15 }.Has(px, py)) {
		if (gmode == 1 && st == State::GameWait) {
			Sfx(A.snd_PIYO1);
			EnterPause();
		}
		return;
	}
	if (Rect{ 312, 341.5f, 19, 15 }.Has(px, py)) {
		EnterQuit();
		return;
	}
	// board cell
	if (px < kCellX0 || px >= kCellX0 + 8 * kCellStep || py < kCellY0 || py >= kCellY0 + 8 * kCellStep) return;
	int gx = int((px - kCellX0) / kCellStep);
	int gy = int((py - kCellY0) / kCellStep);
	if (gx < 0 || gx > 7 || gy < 0 || gy > 7) return;
	if (gmode == 1) {
		Cell& c = cells[gy][gx];
		if (c.mychara == 9) {
			komaRunning = false;
			bomnum = komaFrame;
			bomboardnum = 0;
			StartBomSequence();
		} else if (c.mychara != 0) {
			Sfx(A.snd_catch1);
			c.focus = true;
			c.selSeq = 0;
			c.face = Face::Blink;
			c.blinkTicks = 0;
			sy1 = gy;
			sx1 = gx;
			gmode = 2;
		}
	} else if (gmode == 2) {
		bool adjacent = (std::abs(sy1 - gy) == 1 && sx1 == gx) || (std::abs(sx1 - gx) == 1 && sy1 == gy);
		if (adjacent) {
			Sfx(A.snd_catch);
			Cell& c1 = cells[sy1][sx1];
			c1.focus = false;
			c1.face = Face::Nom;
			c1.selSeq = -1;
			c1.blinkTicks = 0;
			sy2 = gy;
			sx2 = gx;
			shiftTime = 0;
			swapPhase = 0;
			BeginState(State::GameSwap);
		} else if (sy1 == gy && sx1 == gx) {
			Sfx(A.snd_click);
			Cell& c1 = cells[sy1][sx1];
			c1.focus = false;
			c1.face = Face::Nom;
			c1.selSeq = -1;
			c1.blinkTicks = 0;
			gmode = 1;
		} else {
			Sfx(A.snd_beep);
		}
	}
}

int ZooScene::ComputeHoverKey() const {
	float px = mouse.x, py = mouse.y;
	switch (st) {
	case State::Title:
		if (Rect{ 76, 142, 173, 20 }.Has(px, py)) return 1;
		if (Rect{ 76, 166, 197, 20 }.Has(px, py)) return 2;
		if (Rect{ 76, 191, 99, 20 }.Has(px, py)) return 3;
		if (Rect{ 75, 216, 138, 20 }.Has(px, py)) return 4;
		if (Rect{ 259.5f, 329, 69, 15 }.Has(px, py)) return 5;
		break;
	case State::Howto1:
		return Rect{ 297.5f, 325, 27, 16 }.Has(px, py) ? 1 : 0;
	case State::Howto2:
		return Rect{ 276.5f, 328, 51, 15 }.Has(px, py) ? 1 : 0;
	case State::Credit:
		if (Rect{ 276.5f, 328, 51, 15 }.Has(px, py)) return 1;
		if (Rect{ 93, 217, 172, 14 }.Has(px, py)) return 2;
		break;
	case State::Story:
		return Rect{ 293.5f, 339.5f, 51, 15 }.Has(px, py) ? 1 : 0;
	case State::GameOverScreen:
		if (Rect{ 24.5f, 315, 55, 15 }.Has(px, py)) return 21;
		if (Rect{ 118.5f, 315, 113, 15 }.Has(px, py)) return 22;
		if (Rect{ 271, 315, 51, 15 }.Has(px, py)) return 23;
		break;
	default:
		if (int(st) >= int(State::GameLvupView) && int(st) <= int(State::GameOverBom)) {
			if (st == State::GamePause || st == State::GameQuit) break;
			if (Rect{ 268, 341.5f, 16, 15 }.Has(px, py)) return 10;
			if (Rect{ 284, 341.5f, 25, 15 }.Has(px, py)) return 11;
			if (Rect{ 312, 341.5f, 19, 15 }.Has(px, py)) return 12;
		}
		break;
	}
	return 0;
}

void ZooScene::HandleClick(float px, float py) {
	switch (st) {
	case State::Opening:
		GoTitle();
		return;
	case State::Title:
		if (Rect{ 76, 142, 173, 20 }.Has(px, py)) { Sfx(A.snd_vanish3); StartGame(); }
		else if (Rect{ 76, 166, 197, 20 }.Has(px, py)) { Sfx(A.snd_vanish3); ClearUi(); StopBgm(); BeginState(State::Howto1); }
		else if (Rect{ 76, 191, 99, 20 }.Has(px, py)) { Sfx(A.snd_vanish3); ClearUi(); StopBgm(); storyPhase = 0; storyTimer = 0.0; BeginState(State::Story); }
		else if (Rect{ 75, 216, 138, 20 }.Has(px, py)) { Sfx(A.snd_vanish3); EnterHiScore(State::Title); }
		else if (Rect{ 259.5f, 329, 69, 15 }.Has(px, py)) { Sfx(A.snd_vanish3); ClearUi(); StopBgm(); BeginState(State::Credit); }
		return;
	case State::Howto1:
		if (Rect{ 297.5f, 325, 27, 16 }.Has(px, py)) { Sfx(A.snd_vanish3); BeginState(State::Howto2); }
		return;
	case State::Howto2:
		if (Rect{ 276.5f, 328, 51, 15 }.Has(px, py)) { Sfx(A.snd_vanish3); GoTitle(); }
		return;
	case State::Story:
		if (Rect{ 293.5f, 339.5f, 51, 15 }.Has(px, py)) {
			Sfx(A.snd_vanish3);
			GoTitle();
		} else {
			++storyPhase;
			storyTimer = 0.0;
			if (storyPhase >= 5) GoTitle();
			else if (storyPhase == 2) Sfx(A.snd_bounce);
		}
		return;
	case State::Credit:
		if (Rect{ 276.5f, 328, 51, 15 }.Has(px, py)) { Sfx(A.snd_vanish3); GoTitle(); }
		else if (Rect{ 93, 217, 172, 14 }.Has(px, py)) { Sfx(A.snd_vanish3); OpenUrl("http://kiteretsu.robot.co.jp/"); }
		return;
	case State::HiScore:
		return;
	case State::GameWait:
		HandleGamePlayClick(px, py);
		return;
	case State::GamePause:
		ResumeFromPause();
		return;
	case State::GameOverScreen:
		if (Rect{ 24.5f, 315, 55, 15 }.Has(px, py)) { Sfx(A.snd_vanish3); StartGame(); }
		else if (Rect{ 118.5f, 315, 113, 15 }.Has(px, py)) { Sfx(A.snd_vanish3); SubmitHiScore(score); EnterHiScore(State::Title); }
		else if (Rect{ 271, 315, 51, 15 }.Has(px, py)) { Sfx(A.snd_vanish3); GoTitle(); }
		return;
	default:
		return;
	}
}

void ZooScene::Update() {
	++frameCount;
	mouse.x = gg.mousePos.x / gg.scale;
	mouse.y = gg.mousePos.y / gg.scale;
	if (gg.debugMouseX >= 0.f) {
		mouse.x = gg.debugMouseX;
		mouse.y = gg.debugMouseY;
	}
	mouseDown = bool(gg.mouse[GLFW_MOUSE_BUTTON_LEFT]);
	bool clicked = mouseDown && !prevDown;
	bool esc = bool(gg.keyboard[GLFW_KEY_ESCAPE]);
	bool escPressed = esc && !prevEsc;
	bool enter = bool(gg.keyboard[GLFW_KEY_ENTER]);
	bool enterPressed = enter && !prevEnter;
	bool space = bool(gg.keyboard[GLFW_KEY_SPACE]);
	bool spacePressed = space && !prevSpace;
	prevDown = mouseDown;
	prevEsc = esc;
	prevEnter = enter;
	prevSpace = space;

	hoverKeyCur = ComputeHoverKey();
	if (hoverKeyCur != hoverKeyPrev && hoverKeyCur != 0) Sfx(A.snd_select);
	hoverKeyPrev = hoverKeyCur;

	stTime += double(gg.delta);

	switch (st) {
	case State::Opening:
		if (stTime >= 4.2 || clicked || spacePressed || enterPressed) GoTitle();
		break;
	case State::Story:
		storyTimer += double(gg.delta);
		if (storyTimer >= 4.0) {
			storyTimer = 0.0;
			++storyPhase;
			if (storyPhase >= 5) GoTitle();
			else if (storyPhase == 2) Sfx(A.snd_bounce);
		}
		break;
	case State::GameWait:
		UpdateTimerDrain(double(gg.time) * 1000.0);
		break;
	default:
		break;
	}

	if (clicked && st != State::HiScore) HandleClick(mouse.x, mouse.y);

	if (escPressed) {
		switch (st) {
		case State::Title: gg.running = false; break;
		case State::Howto1:
		case State::Howto2:
		case State::Story:
		case State::Credit: GoTitle(); break;
		case State::HiScore: GoTitle(); break;
		case State::GameWait: if (gmode == 1) EnterPause(); break;
		case State::GamePause: ResumeFromPause(); break;
		default: break;
		}
	}
	if (st == State::HiScore && enterPressed) GoTitle();
	if (st == State::GamePause && (spacePressed || enterPressed)) ResumeFromPause();
	if (gg.tour) Tour();
	else if (gg.autoplay) AutoPlay();

	tickAcc += double(gg.delta);
	int guard = 0;
	while (tickAcc >= kTick && guard < 8) {
		tickAcc -= kTick;
		++guard;
		Tick();
	}
	if (tickAcc > kTick * 4) tickAcc = 0.0;
}

// ---------------------------------------------------------------------------
// hi-score (local table instead of the SWF's JavaScript connector)
// ---------------------------------------------------------------------------

std::string ZooScene::HiScorePath() {
	std::error_code ec;
	auto p = std::filesystem::current_path(ec) / "zookeeper_highscores.txt";
	return p.generic_string();
}

void ZooScene::LoadHiScores() {
	hiScores.clear();
	std::ifstream f(HiScorePath());
	int v;
	while (f >> v) {
		if (v > 0) hiScores.push_back(v);
	}
	std::sort(hiScores.begin(), hiScores.end(), std::greater<int>());
	if (hiScores.size() > 10) hiScores.resize(10);
}

void ZooScene::SaveHiScores() {
	std::ofstream f(HiScorePath());
	for (int v : hiScores) f << v << '\n';
}

void ZooScene::SubmitHiScore(int value) {
	if (value <= 0) return;
	hiScores.push_back(value);
	std::sort(hiScores.begin(), hiScores.end(), std::greater<int>());
	if (hiScores.size() > 10) hiScores.resize(10);
	SaveHiScores();
}

void ZooScene::EnterHiScore(State ret) {
	StopBgm();
	hiScoreReturn = ret;
	BeginState(State::HiScore);
	ClearUi();
	// panel labels are built on the ui root
	auto& t = *ui->Make<xx::Label>();
	t.screenAnchor = xx::ScreenAnchor::None;
	t.Init(10, { 175.f, 54.f }, { 0.5f, 0.5f }, 26, xx::RGBA8{ 84, 68, 41, 255 }).SetText("HI-SCORE");
	for (int i = 0; i < 8; ++i) {
		std::string s;
		if (i < int(hiScores.size())) s = std::format("{:>2}.  {:06}", i + 1, hiScores[i]);
		else s = std::format("{:>2}.  ------", i + 1);
		auto& l = *ui->Make<xx::Label>();
		l.screenAnchor = xx::ScreenAnchor::None;
		l.Init(10, { 175.f, 100.f + i * 26.f }, { 0.5f, 0.5f }, 16, xx::RGBA8{ 84, 68, 41, 255 }).SetText(s);
	}
	auto& back = *ui->Make<xx::LabelButton>();
	back.screenAnchor = xx::ScreenAnchor::None;
	back.Init(20, { 175.f, 328.f }, { 0.5f, 0.5f }, 15, { 110, 26 }, "TITLE").onClicked = [this] {
		gg.delayUpdates.Emplace([this] { GoTitle(); });
	};
	hiScorePanelBuilt = true;
}

void ZooScene::LeaveHiScore() {
	if (hiScorePanelBuilt) {
		ClearUi();
	}
}

// ---------------------------------------------------------------------------
// autoplay / logging (logic verification)
// ---------------------------------------------------------------------------

void ZooScene::Log(std::string_view s) {
	if (gg.startState.empty() && !gg.autoplay) return;
	gg.CoutN(std::format("[{:6.2f}] {}", double(gg.time), s));
}

bool ZooScene::FindMove(int& x1, int& y1, int& x2, int& y2) {
	auto testSwap = [&](int ax, int ay, int bx, int by) {
		std::swap(board[ay][ax], board[by][bx]);
		bool ok = VanishCheck();
		std::swap(board[ay][ax], board[by][bx]);
		return ok;
	};
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			if (x + 1 < 8 && testSwap(x, y, x + 1, y)) {
				x1 = x; y1 = y; x2 = x + 1; y2 = y;
				return true;
			}
			if (y + 1 < 8 && testSwap(x, y, x, y + 1)) {
				x1 = x; y1 = y; x2 = x; y2 = y + 1;
				return true;
			}
		}
	}
	return false;
}

void ZooScene::AutoPlay() {
	if (gg.time < autoNextTime) return;
	autoNextTime = double(gg.time) + 0.25;
	switch (st) {
	case State::Title:
		HandleClick(150.f, 150.f); // GAME START
		autoNextTime = double(gg.time) + 0.5;
		break;
	case State::GameWait:
		if (gmode == 1) {
			bool acted = false;
			for (int y = 0; y < 8 && !acted; ++y) {
				for (int x = 0; x < 8 && !acted; ++x) {
					if (cells[y][x].mychara == 9) {
						HandleGamePlayClick(kCellX0 + x * kCellStep + 17.f, kCellY0 + y * kCellStep + 17.f);
						acted = true;
					}
				}
			}
			if (!acted) {
				int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
				if (FindMove(x1, y1, x2, y2)) {
					HandleGamePlayClick(kCellX0 + x1 * kCellStep + 17.f, kCellY0 + y1 * kCellStep + 17.f);
					if (gmode == 2) HandleGamePlayClick(kCellX0 + x2 * kCellStep + 17.f, kCellY0 + y2 * kCellStep + 17.f);
					acted = true;
				} else {
					Log("autoplay: no move found but state is Wait");
				}
			}
		}
		break;
	case State::GameOverScreen:
		HandleClick(50.f, 322.f); // RETRY
		autoNextTime = double(gg.time) + 0.5;
		break;
	default:
		break;
	}
}

void ZooScene::Tour() {
	if (gg.time < autoNextTime) return;
	auto next = [&](double d) { autoNextTime = double(gg.time) + d; };
	switch (st) {
	case State::Title:
		switch (tourStep) {
		case 0: ++tourStep; Log("tour: title -> howto"); HandleClick(150.f, 175.f); next(0.6); break;
		case 1: ++tourStep; Log("tour: title -> story"); HandleClick(120.f, 200.f); next(0.6); break;
		case 2: ++tourStep; Log("tour: title -> credit"); HandleClick(290.f, 336.f); next(0.6); break;
		case 3: ++tourStep; Log("tour: title -> hiscore"); HandleClick(150.f, 225.f); next(0.7); break;
		case 4: ++tourStep; Log("tour: title -> game"); HandleClick(150.f, 150.f); next(0.9); break;
		default: next(1.0); break;
		}
		break;
	case State::Howto1:
		Log("tour: howto1 -> howto2");
		HandleClick(310.f, 332.f);
		next(0.6);
		break;
	case State::Howto2:
		Log("tour: howto2 -> title");
		HandleClick(300.f, 335.f);
		next(0.6);
		break;
	case State::Story:
		Log(std::format("tour: story advance phase={}", storyPhase));
		HandleClick(175.f, 180.f);
		next(0.4);
		break;
	case State::Credit:
		Log("tour: credit -> title");
		HandleClick(300.f, 335.f);
		next(0.6);
		break;
	case State::HiScore:
		Log("tour: hiscore -> title");
		GoTitle();
		next(0.6);
		break;
	case State::GameWait:
		if (tourSub == 0) {
			++tourSub;
			Log(std::format("tour: pause click gmode={} mode1={}", gmode, gmode == 1));
			HandleGamePlayClick(296.f, 349.f); // pause button
			next(0.7);
		} else if (tourSub == 1) {
			++tourSub;
			Log("tour: quit click");
			HandleGamePlayClick(321.f, 349.f); // quit button
			next(0.7);
		} else {
			next(1.0);
		}
		break;
	case State::GamePause:
		Log("tour: resume click");
		HandleClick(100.f, 100.f);
		next(0.7);
		break;
	default:
		next(0.5);
		break;
	}
}

// ---------------------------------------------------------------------------
// automation / debug states
// ---------------------------------------------------------------------------

void ZooScene::ApplyDebug(std::string const& spec) {
	std::string name = spec, arg;
	if (auto p = spec.find(':'); p != std::string::npos) {
		name = spec.substr(0, p);
		arg = spec.substr(p + 1);
	}
	auto argi = [&](int def) { return arg.empty() ? def : std::atoi(arg.c_str()); };
	if (name == "opening") {
		ClearUi();
		StopBgm();
		BeginState(State::Opening);
	} else if (name == "title") {
		GoTitle();
	} else if (name == "howto1") {
		ClearUi(); StopBgm(); BeginState(State::Howto1);
	} else if (name == "howto2") {
		ClearUi(); StopBgm(); BeginState(State::Howto2);
	} else if (name == "credit") {
		ClearUi(); StopBgm(); BeginState(State::Credit);
	} else if (name == "story") {
		ClearUi(); StopBgm();
		storyPhase = argi(0);
		storyTimer = 0.0;
		BeginState(State::Story);
	} else if (name == "hiscore") {
		hiScores = { 12345, 9800, 7650, 5420, 3200, 1000 };
		EnterHiScore(State::Title);
	} else if (name == "levelup") {
		ClearUi();
		StopBgm();
		PlayBgm("snd_game");
		BeginState(State::GameLevelUp);
		level = argi(2);
		lvupnum = level + 2;
		TimerReset();
		fallingnum = 0;
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x) {
				board[y][x] = 1 + ((x + y * 3) % 7);
				CellResetForChange(cells[y][x], y, x);
				CellTick(cells[y][x], y, x);
				++fallingnum;
				CellAllFall(cells[y][x]);
			}
	} else if (name == "lvupview") {
		StartGame();
		if (!arg.empty()) {
			level = argi(1);
			lvupnum = level + 2;
		}
		EnterLvupView();
	} else if (name == "game" || name == "pause" || name == "gameover" || name == "gameover_hi" || name == "bom" || name == "quit" || name == "shake") {
		StartGame();
		int guard = 0;
		while (st != State::GameWait && guard < 4000) {
			++guard;
			Tick();
		}
		if (!gg.debugBoard.empty()) {
			int y = 0, x = 0;
			for (char ch : gg.debugBoard) {
				if (ch == '/') { continue; }
				if (ch >= '0' && ch <= '9' && y < 8 && x < 8) {
					board[y][x] = ch - '0';
					++x;
					if (x == 8) { x = 0; ++y; }
				}
			}
			for (int yy = 0; yy < 8; ++yy)
				for (int xx = 0; xx < 8; ++xx) {
					Cell& c = cells[yy][xx];
					c.x = kCellX0 + xx * kCellStep;
					c.y = kCellY0 + yy * kCellStep;
					CellResetForChange(c, yy, xx);
				}
			for (auto& p : popups) p.alive = false;
			EnterWait();
		}
		if (gg.debugXWidth >= 0.f) {
			xwidth = gg.debugXWidth;
			gageXScale = gg.debugXWidth;
			noTimeCheck = 0;
			gageDanger = (xwidth <= 15.f) ? 1 : 0;
			if (st == State::GameWait && gmode == 1) TimerStart();
		}
		if (name == "game" || name == "pause") {
			if (!arg.empty()) score = argi(0);
		}
		if (name == "quit") {
			EnterQuit();
		} else if (name == "shake") {
			TriggerGameOver();
		} else if (name == "pause") {
			if (gmode != 1) { gmode = 1; TimerStart(); }
			EnterPause();
		} else if (name == "gameover" || name == "gameover_hi") {
			score = argi(123450);
			if (name == "gameover_hi") level = 3;
			TriggerGameOver();
			int g2 = 0;
			while (st != State::GameOverScreen && g2 < 600) {
				++g2;
				Tick();
			}
		} else if (name == "bom") {
			// place the special panel on the first cell and trigger the bomb flow
			komaFrame = 1 + Rnd(7);
			komaRunning = false;
			board[0][0] = 9;
			CellResetForChange(cells[0][0], 0, 0);
			cells[0][0].mychara = 9;
			cells[0][0].face = Face::Nom;
			bomnum = komaFrame;
			bomboardnum = 0;
			gmode = 1;
			StartBomSequence();
		}
	}
}
