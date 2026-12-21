#include "pch.h"
#include "game.h"
#include "scene_title.h"
#include <fstream>

Game gg;

void Game::Init() {
	title = "Zoo Keeper";
	designSize = { cStageW, cStageH };
	windowSize = { 700, 720 };
	minSize = { 350, 360 };
	LoadHighScore();
}

void Game::GfxInit() {
	sound.Init(headless);

	std::filesystem::path base = "assets";
	if (!std::filesystem::exists(base / "gfx")) {
		base = "examples/zookeeper_gh/assets";
	}
	auto gfx = base / "gfx";
	auto sfx = base / "sfx";

	// Configure LabelButton defaults for engine UI controls
	uiDefaults.labelButton.background = xx::MakeRoundedS9(24, 5.f, 1.5f, { 76, 66, 34, 240 }, { 208, 200, 136, 255 });
	uiDefaults.labelButton.paddings = xx::Paddings{ 2, 10, 2, 10 };
	uiDefaults.labelButton.font = uiDefaults.font;
	uiDefaults.labelButton.textColor = { 246, 246, 224, 255 };
	uiDefaults.labelButton.colorMult = 1.f;
	uiDefaults.labelButton.onStateChanged = [](xx::LabelButton& btn, xx::UIState state) {
		if (state == xx::UIState::Highlight) {
			btn.SetColorMult(1.25f);
			gg.PlaySfx(gg.assets.sndSelect, 0.55f);
		} else if (state == xx::UIState::Disabled) {
			btn.SetColorMult(0.5f);
		} else {
			btn.SetColorMult(1.f);
		}
	};

	// Graphics
	assets.bgTitle = TryLoadFrame((gfx / "bg_title.png").string());
	assets.bgGame = TryLoadFrame((gfx / "bg_game.png").string());
	assets.frameGame = TryLoadFrame((gfx / "frame_game.png").string());
	assets.scoreLabel = TryLoadFrame((gfx / "score_label.png").string());
	assets.levelUp = TryLoadFrame((gfx / "level_up.png").string());
	assets.vanish = TryLoadFrame((gfx / "vanish.png").string());

	for (int i = 1; i <= 8; ++i) {
		assets.animalNom[i] = TryLoadFrame((gfx / std::format("animal_{}_nom.png", i)).string());
		assets.animalSup[i] = TryLoadFrame((gfx / std::format("animal_{}_sup.png", i)).string());
		assets.animalBlink[i] = TryLoadFrame((gfx / std::format("animal_{}_blink.png", i)).string());
		assets.animalMad[i] = TryLoadFrame((gfx / std::format("animal_{}_mad.png", i)).string());
		assets.checkerOff[i] = TryLoadFrame((gfx / std::format("checker_{}_off.png", i)).string());
		assets.checkerOn[i] = TryLoadFrame((gfx / std::format("checker_{}_on.png", i)).string());
	}

	assets.bomFace = TryLoadFrame((gfx / "bom_face.png").string());
	assets.bomVanish = TryLoadFrame((gfx / "bom_vanish.png").string());
	for (int i = 0; i < 7; ++i) {
		assets.bomIcons[i] = TryLoadFrame((gfx / std::format("bom_icon_{}.png", i + 1)).string());
	}

	// Sound effects (Ogg Opus 48 kHz)
	assets.sndOpening = TryLoadSoundSource((sfx / "Snd_opening.opus").string(), true);
	assets.sndGame = TryLoadSoundSource((sfx / "snd_game.opus").string(), true);
	assets.sndSelect = TryLoadSoundSource((sfx / "select.opus").string());
	assets.sndClick = TryLoadSoundSource((sfx / "click.opus").string());
	assets.sndCatch = TryLoadSoundSource((sfx / "catch.opus").string());
	assets.sndCatch1 = TryLoadSoundSource((sfx / "catch1.opus").string());
	assets.sndFallEnd = TryLoadSoundSource((sfx / "fallend.opus").string());
	assets.sndFall = TryLoadSoundSource((sfx / "fallSnd.opus").string());
	assets.sndBuu = TryLoadSoundSource((sfx / "buu.opus").string());
	assets.sndBom = TryLoadSoundSource((sfx / "bomsnd.opus").string());
	assets.sndSpVanish = TryLoadSoundSource((sfx / "spvanish.opus").string());
	assets.sndVanish[0] = TryLoadSoundSource((sfx / "vanish1.opus").string());
	assets.sndVanish[1] = TryLoadSoundSource((sfx / "vanish2.opus").string());
	assets.sndVanish[2] = TryLoadSoundSource((sfx / "vanish3.opus").string());
	assets.sndVanish[3] = TryLoadSoundSource((sfx / "vanish6.opus").string());
	assets.sndClear = TryLoadSoundSource((sfx / "clearSnd.opus").string());
	assets.sndBepBeep = TryLoadSoundSource((sfx / "bepbeep.opus").string());
	assets.sndBounce = TryLoadSoundSource((sfx / "bounce.opus").string());
	assets.sndPiyo1 = TryLoadSoundSource((sfx / "PIYO1.opus").string());
	assets.sndPiyo2 = TryLoadSoundSource((sfx / "PIYO2.opus").string());
	assets.sndPiyo3 = TryLoadSoundSource((sfx / "PIYO3.opus").string());
	assets.sndPipo1 = TryLoadSoundSource((sfx / "PIPO1.opus").string());
	assets.sndPipo2 = TryLoadSoundSource((sfx / "PIPO2.opus").string());
	assets.sndPyoyon = TryLoadSoundSource((sfx / "pyoyon.opus").string());
	assets.sndBeep = TryLoadSoundSource((sfx / "beep.opus").string());
	assets.sndNoTime = TryLoadSoundSource((sfx / "notime.opus").string());
	assets.sndCurtain = TryLoadSoundSource((sfx / "curtain.opus").string());
	for (int i = 0; i < 4; ++i) {
		assets.sndUp[i] = TryLoadSoundSource((sfx / std::format("up{}.opus", i + 1)).string());
	}

	SwitchScene<SceneTitle>();
}

void Game::Update() {
	if (!runClockStarted) {
		runClockStarted = true;
		runStartTime = time;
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
	sound.SetBGMVolume(soundOn ? 0.45f : 0.f);
}

void Game::SaveHighScore() {
	std::ofstream ofs("zookeeper_gh_hiscore.txt", std::ios::trunc);
	if (ofs) ofs << highScore;
}

void Game::LoadHighScore() {
	std::ifstream ifs("zookeeper_gh_hiscore.txt");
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

void Game::DrawRectStage(float x, float y, float w, float h, xx::RGBA8 col, float radius, float border, xx::RGBA8 borderCol) {
	auto& q = Quad();
	q.DrawRoundRect(StageToWorld(x, y), { w * scale, h * scale }, radius * scale, col, border * scale, borderCol, { 0.f, 0.f });
}

void Game::DrawFrameStage(xx::Frame& f, float x, float y, XY anchor, XY s, xx::RGBA8 col, float rot) {
	if (!f.tex) return;
	auto& q = Quad();
	q.Draw(f.tex.pointer, f.uvRect, StageToWorld(x, y), anchor, { s.x * scale, s.y * scale }, rot, 1.f, col);
}
