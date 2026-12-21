#include "pch.h"
#include "game.h"
#include "scene_title.h"
#include "scene_play.h"
#include "xx_capture.h"
#include <fstream>
#include <cmath>

Game gg;

void Game::Init() {
	title = "Xeno Tactic";
	designSize = { cStageW, cStageH };
	windowSize = { 1008, 756 };
	minSize = { 672, 504 };
	InitTables();
	LoadHighScore();
}

void Game::InitTables() {
	// Tower definitions (classic Xeno Tactic / DTD balance with 5 levels each)
	towerDefs[(size_t)TowerKind::Wall] = {
		TowerKind::Wall, "WALL", "Blocks path to\nbuild your maze.", "No upgrades.",
		false, false, {{
			{ 5, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f },
			{ 0, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f },
			{ 0, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f },
			{ 0, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f },
			{ 0, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f },
		}}
	};
	towerDefs[(size_t)TowerKind::Vulcan] = {
		TowerKind::Vulcan, "VULCAN", "Fast rapid-fire.\nHits ground & air.", "Higher fire rate\n& shell damage.",
		true, true, {{
			{ 10,  78.f, 0.30f,  9.f,  0.f, 1.f, 0.f },
			{ 14,  86.f, 0.27f, 15.f,  0.f, 1.f, 0.f },
			{ 26,  94.f, 0.24f, 25.f,  0.f, 1.f, 0.f },
			{ 48, 102.f, 0.21f, 42.f,  0.f, 1.f, 0.f },
			{ 85, 112.f, 0.18f, 70.f,  0.f, 1.f, 0.f },
		}}
	};
	towerDefs[(size_t)TowerKind::Plasma] = {
		TowerKind::Plasma, "PLASMA", "Heavy splash orb.\nGround targets.", "Bigger blast &\nmore energy dmg.",
		true, false, {{
			{ 30,  86.f, 1.05f,  28.f, 34.f, 1.f, 0.f },
			{ 38,  94.f, 0.96f,  46.f, 38.f, 1.f, 0.f },
			{ 62, 102.f, 0.88f,  76.f, 42.f, 1.f, 0.f },
			{ 96, 112.f, 0.80f, 122.f, 48.f, 1.f, 0.f },
			{150, 122.f, 0.72f, 195.f, 54.f, 1.f, 0.f },
		}}
	};
	towerDefs[(size_t)TowerKind::Sam] = {
		TowerKind::Sam, "SAM TURRET", "Homing missile.\nGround & air.", "Longer range &\nblast damage.",
		true, true, {{
			{ 40, 120.f, 1.25f,  36.f, 28.f, 1.f, 0.f },
			{ 50, 134.f, 1.12f,  60.f, 32.f, 1.f, 0.f },
			{ 80, 148.f, 1.00f,  98.f, 36.f, 1.f, 0.f },
			{125, 162.f, 0.90f, 155.f, 40.f, 1.f, 0.f },
			{190, 178.f, 0.80f, 240.f, 46.f, 1.f, 0.f },
		}}
	};
	towerDefs[(size_t)TowerKind::Dca] = {
		TowerKind::Dca, "DCA", "Anti-Air cannon.\nAir targets only.", "Extreme ROF &\nair lethality.",
		false, true, {{
			{ 25, 135.f, 0.45f,  26.f, 22.f, 1.f, 0.f },
			{ 32, 150.f, 0.39f,  46.f, 24.f, 1.f, 0.f },
			{ 52, 165.f, 0.34f,  78.f, 26.f, 1.f, 0.f },
			{ 82, 180.f, 0.29f, 130.f, 30.f, 1.f, 0.f },
			{130, 198.f, 0.24f, 210.f, 34.f, 1.f, 0.f },
		}}
	};
	towerDefs[(size_t)TowerKind::Freeze] = {
		TowerKind::Freeze, "FREEZE", "Cryo pulse slows\nground aliens.", "Stronger slow &\nwider chill aura.",
		true, false, {{
			{ 60,  76.f, 0.90f,  6.f, 76.f, 0.58f, 2.4f },
			{ 65,  88.f, 0.82f, 12.f, 88.f, 0.50f, 2.8f },
			{ 95, 100.f, 0.74f, 20.f,100.f, 0.43f, 3.2f },
			{135, 112.f, 0.66f, 32.f,112.f, 0.37f, 3.6f },
			{190, 126.f, 0.58f, 48.f,126.f, 0.32f, 4.0f },
		}}
	};
	towerDefs[(size_t)TowerKind::Sonic] = {
		TowerKind::Sonic, "SONIC", "Shockwave hits\nall ground foes.", "Massive AoE wave\ndamage & radius.",
		true, false, {{
			{ 90,  82.f, 1.45f,  42.f,  82.f, 1.f, 0.f },
			{105,  94.f, 1.32f,  72.f,  94.f, 1.f, 0.f },
			{145, 106.f, 1.20f, 118.f, 106.f, 1.f, 0.f },
			{200, 118.f, 1.08f, 185.f, 118.f, 1.f, 0.f },
			{280, 132.f, 0.96f, 285.f, 132.f, 1.f, 0.f },
		}}
	};

	// Mission obstacle layouts verified directly against map_1..map_4 subgrid overlays (27x23)
	std::vector<GridRect> crossObs{
		{ 12, 3, 14, 18 },
		{ 3, 10, 23, 12 },
	};
	std::vector<GridRect> pillarObs{
		{ 3, 3, 7, 7 },
		{ 19, 3, 23, 7 },
		{ 3, 15, 7, 19 },
		{ 19, 15, 23, 19 },
	};
	std::vector<GridRect> corridorObs{
		{ 0, 0, 1, 3 },    // top-left fans
		{ 0, 4, 9, 4 },    // top horizontal wall left
		{ 12, 4, 26, 4 },  // top horizontal wall right (gap 10..11)
		{ 0, 17, 11, 17 }, // bottom horizontal wall left
		{ 14, 17, 26, 17 },// bottom horizontal wall right (gap 12..13)
		{ 0, 20, 4, 22 },  // bottom-left reactor 1
		{ 8, 20, 12, 22 }, // bottom-left reactor 2
	};

	// Mission order matches baked mission_1..6.png thumbnails faithfully
	missions[0] = { 1, "MISSION 1", "BREACH CORRIDOR", 3, false, 120, 20, 30, false, 0.90f, xx::RGBA8_White, corridorObs };
	missions[1] = { 2, "MISSION 2", "ZONE 7 ARENA",    0, true,  140, 20, 35, false, 1.00f, xx::RGBA8_White, {} };
	missions[2] = { 3, "MISSION 3", "CROSS BULKHEAD",  1, true,  160, 20, 35, false, 1.12f, xx::RGBA8_White, crossObs };
	missions[3] = { 4, "MISSION 4", "REACTOR CHAMBER", 2, true,  170, 20, 35, false, 1.18f, xx::RGBA8_White, pillarObs };
	missions[4] = { 5, "MISSION 5", "BIO-HAZARD LAB",  0, true,  190, 15, 40, false, 1.35f, { 115, 240, 130, 255 }, {} };
	missions[5] = { 6, "MISSION 6", "RED ALERT CORE",  0, true,  260, 15, 999, true, 1.50f, { 245, 110, 110, 255 }, {} };
}

void Game::GfxInit() {
	sound.Init(headless);

	std::filesystem::path base = "assets";
	if (!std::filesystem::exists(base / "gfx")) {
		base = "examples/xenotactic_gh/assets";
	}
	auto gfx = base / "gfx";
	auto sfx = base / "sfx";

	// Sci-fi HUD button theme
	uiDefaults.labelButton.background = xx::MakeRoundedS9(20, 3.f, 1.f, { 20, 42, 62, 235 }, { 84, 186, 230, 255 });
	uiDefaults.labelButton.paddings = xx::Paddings{ 2, 8, 2, 8 };
	uiDefaults.labelButton.font = uiDefaults.font;
	uiDefaults.labelButton.textColor = { 210, 245, 255, 255 };
	uiDefaults.labelButton.colorMult = 1.f;
	uiDefaults.labelButton.onStateChanged = [](xx::LabelButton& btn, xx::UIState state) {
		if (state == xx::UIState::Highlight) {
			btn.SetColorMult(1.30f);
			gg.PlaySfx(gg.assets.sndHover, 0.35f);
		} else if (state == xx::UIState::Disabled) {
			btn.SetColorMult(0.45f);
		} else {
			btn.SetColorMult(1.f);
		}
	};

	// Backgrounds & HUD
	assets.bgTitle = TryLoadFrame((gfx / "bg_title.png").string());
	assets.bgMenu = TryLoadFrame((gfx / "bg_menu.png").string());
	assets.bgHelp = TryLoadFrame((gfx / "bg_help.png").string());
	assets.hudOverlay = TryLoadFrame((gfx / "hud_overlay.png").string());
	for (int i = 0; i < 4; ++i) {
		assets.maps[i] = TryLoadFrame((gfx / std::format("map_{}.png", i + 1)).string());
	}
	for (int i = 0; i < 6; ++i) {
		assets.missionCards[i] = TryLoadFrame((gfx / std::format("mission_{}.png", i + 1)).string());
	}
	assets.hpEmpty = TryLoadFrame((gfx / "hp_bar_empty.png").string());
	assets.hpFull = TryLoadFrame((gfx / "hp_bar_full.png").string());

	// Towers
	assets.wall = TryLoadFrame((gfx / "wall.png").string());
	assets.vulcanBase = TryLoadFrame((gfx / "tower_vulcan_base.png").string());
	assets.vulcanGun = TryLoadFrame((gfx / "tower_vulcan_gun.png").string());
	assets.muzzleFlash = TryLoadFrame((gfx / "muzzle_flash.png").string());
	assets.plasma = TryLoadFrame((gfx / "tower_plasma.png").string());
	assets.sam = TryLoadFrame((gfx / "tower_sam.png").string());
	assets.dca = TryLoadFrame((gfx / "tower_dca.png").string());
	assets.sonic = TryLoadFrame((gfx / "tower_sonic.png").string());
	for (int i = 0; i < 7; ++i) {
		assets.fans[i] = TryLoadFrame((gfx / std::format("fan_{}.png", i)).string());
	}

	// Projectiles & FX
	assets.missile = TryLoadFrame((gfx / "missile.png").string());
	for (int i = 0; i < 2; ++i) {
		assets.plasmaBalls[i] = TryLoadFrame((gfx / std::format("plasma_{}.png", i)).string());
	}
	for (int i = 0; i < 3; ++i) {
		assets.iceFx[i] = TryLoadFrame((gfx / std::format("ice_{}.png", i)).string());
	}
	for (int i = 0; i < 12; ++i) {
		assets.sonicFx[i] = TryLoadFrame((gfx / std::format("sonic_fx_{:02d}.png", i)).string());
		assets.bloodFx[i] = TryLoadFrame((gfx / std::format("blood_{:02d}.png", i)).string());
	}
	for (int i = 0; i < 10; ++i) {
		assets.boomFx[i] = TryLoadFrame((gfx / std::format("boom_{:02d}.png", i)).string());
	}

	// Enemies
	for (int t = 0; t < 15; ++t) {
		int fc = (t < 3) ? 3 : 4;
		assets.enemies[t].reserve(fc);
		for (int f = 0; f < fc; ++f) {
			assets.enemies[t].push_back(TryLoadFrame((gfx / std::format("enemy_{:02d}_{}.png", t, f)).string()));
		}
	}

	// SFX / BGM (Ogg Opus 48 kHz)
	assets.bgmMain = TryLoadSoundSource((sfx / "bgm_main.opus").string(), true);
	assets.bgmMenu = TryLoadSoundSource((sfx / "bgm_menu.opus").string(), true);
	assets.sndHover = TryLoadSoundSource((sfx / "ui_hover.opus").string());
	assets.sndClick = TryLoadSoundSource((sfx / "ui_click.opus").string());
	assets.sndError = TryLoadSoundSource((sfx / "ui_error.opus").string());
	assets.sndBuild = TryLoadSoundSource((sfx / "build.opus").string());
	assets.sndSell = TryLoadSoundSource((sfx / "sell.opus").string());
	assets.sndVulcan = TryLoadSoundSource((sfx / "shot_vulcan.opus").string());
	assets.sndMissile = TryLoadSoundSource((sfx / "shot_missile.opus").string());
	assets.sndPlasma = TryLoadSoundSource((sfx / "shot_plasma.opus").string());
	assets.sndFreeze = TryLoadSoundSource((sfx / "shot_freeze.opus").string());
	assets.sndSonic = TryLoadSoundSource((sfx / "shot_sonic.opus").string());
	assets.sndBoom = TryLoadSoundSource((sfx / "boom.opus").string());
	assets.sndSplat = TryLoadSoundSource((sfx / "splat.opus").string());
	assets.sndWave = TryLoadSoundSource((sfx / "wave_start.opus").string());
	assets.sndHitBase = TryLoadSoundSource((sfx / "hit_base.opus").string());

	if (autoStartMission >= 0) {
		StartMission(autoStartMission);
	} else {
		SwitchScene<SceneTitle>();
	}
}

void Game::Update() {
	if (!runClockStarted) {
		runClockStarted = true;
		runStartTime = time;
	}
	if (!captureDone && !capturePath.empty() && time - runStartTime >= 0.45f) {
		captureDone = true;
		xx::RequestAsyncCapture(capturePath);
	}
	if (runSeconds > 0 && time - runStartTime >= runSeconds) {
		running = false;
		return;
	}
	sound.Update();
	if (scene) scene->Update();
}

void Game::Draw() {
	if (scene) scene->Draw();
}

void Game::OnExit() {
	SaveHighScore();
	sound.Shutdown();
	delayUpdates.Clear();
	ShaderEnd();
	uiHandler.Reset();
	scene.Reset();
	oldScene.Reset();
}

void Game::PlaySfx(xx::Shared<xx::SoundSource> const& s, float vol) {
	if (soundOn && s && s->Valid()) {
		sound.Play(s, vol);
	}
}

void Game::PlayBgm(xx::Shared<xx::SoundSource> const& s, float vol) {
	if (s && s->Valid()) {
		sound.PlayBGM(s, soundOn ? vol : 0.f, 0.f, 1.f, true);
	}
}

void Game::StopBgm() {
	sound.StopBGM();
}

void Game::ToggleSound() {
	soundOn = !soundOn;
	sound.SetBGMVolume(soundOn ? 0.35f : 0.f);
}

void Game::SaveHighScore() {
	std::ofstream ofs("xenotactic_gh_hiscore.txt", std::ios::trunc);
	if (ofs) ofs << highScore;
}

void Game::LoadHighScore() {
	std::ifstream ifs("xenotactic_gh_hiscore.txt");
	if (ifs) ifs >> highScore;
	if (highScore < 0) highScore = 0;
}

XY Game::StageOrigin() {
	return {
		(gg.windowSize.x - cStageW * gg.scale) * 0.5f,
		(gg.windowSize.y - cStageH * gg.scale) * 0.5f
	};
}

XY Game::StageToWorld(float sx, float sy) {
	auto o = StageOrigin();
	return { o.x + sx * gg.scale, o.y + sy * gg.scale };
}

XY Game::WorldToStage(XY wp) {
	auto o = StageOrigin();
	float inv = gg.scale > 0.f ? (1.f / gg.scale) : 1.f;
	return { (wp.x - o.x) * inv, (wp.y - o.y) * inv };
}

void Game::DrawRectStage(float x, float y, float w, float h, xx::RGBA8 col, float radius, float border, xx::RGBA8 borderCol, XY anchor) {
	Quad().DrawRoundRect(StageToWorld(x, y), { w * scale, h * scale }, radius * scale, col, border * scale, borderCol, anchor);
}

void Game::DrawFrameStage(xx::Frame& f, float x, float y, XY anchor, XY s, xx::RGBA8 col, float rot, xx::RGBA8 addCol) {
	if (!f.tex) return;
	Quad().Draw(f.tex, f.uvRect, StageToWorld(x, y), anchor, { s.x * scale, s.y * scale }, rot, 1.f, col, addCol);
}

void Game::DrawRingStage(float cx, float cy, float radius, float innerRatio, xx::RGBA8 col, float dashCount, float innerFillAlpha, float rot) {
	Quad().DrawRing(StageToWorld(cx, cy), radius * scale, innerRatio, col, 0.f, dashCount, 0.55f, rot, 1.f, {}, innerFillAlpha);
}

void Game::DrawLineStage(float x0, float y0, float x1, float y1, float thickness, xx::RGBA8 col) {
	float dx = x1 - x0;
	float dy = y1 - y0;
	float len = std::sqrt(dx * dx + dy * dy);
	if (len < 0.001f) return;
	float ang = std::atan2(dy, dx);
	float mx = (x0 + x1) * 0.5f;
	float my = (y0 + y1) * 0.5f;
	Quad().DrawRoundRect(StageToWorld(mx, my), { len * scale, thickness * scale }, 0.f, col, 0.f, {}, { 0.5f, 0.5f }, ang);
}

void Game::StartMission(int32_t idx) {
	currentMission = std::clamp(idx, 0, (int32_t)missions.size() - 1);
	SwitchScene<ScenePlay>();
}
