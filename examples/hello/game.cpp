#include "pch.h"
#include "game.h"
#include "scene_menu.h"

Game gg;

void Game::Init() {
	title = "xx12 / examples / hello";
	windowSize = designSize = { 1280, 800 };
	minSize = { 640, 480 };
	CoutN("work dir = ", std::filesystem::current_path());
}

void Game::GfxInit() {
	// init entry scene
	SwitchScene<SceneMenu>();
}

void Game::Update() {
	if (!runClockStarted) {
		runClockStarted = true;
		runStartTime = time;
	}
	if (runSeconds > 0 && time - runStartTime >= runSeconds) {
		CoutN(std::format("Timed run complete: {:.2f} seconds", time - runStartTime));
		running = false;
		return;
	}

	auto escape = bool(keyboard[GLFW_KEY_ESCAPE]);
	if (escape && !escapeDown) {
		if (dynamic_cast<SceneMenu*>(scene.pointer)) {
			running = false;
			return;
		}
		SwitchScene<SceneMenu>();
	}
	escapeDown = escape;

	if (scene) scene->Update();
}

void Game::Draw() {
	if (scene) scene->Draw();
}

void Game::Delay() {
#if 0
	// for power saving, fps limit
	SleepSecs(cDelta - (xx::PlatformTime() - time));
#endif
}

void Game::Stat() {
	fps = drawFPS;
	auto info = xx::DXGetOutputInfo();
	CoutN(std::format("t={:.1f}s fps={} drawCall={} drawVerts={} delayUpdates.len={} "
		"request={} active={} vsync={} white={:.0f} nits status={}",
		time - runStartTime, fps, drawCall, drawVerts, delayUpdates.len,
		xx::DXOutputModeName(info.requested),
		info.hdrActive ? "HDR scRGB" : "SDR", info.vsync ? "on" : "off", info.paperWhiteNits,
		info.status));
	xx::CoutFlush();
}

void Game::OnResize(bool modeChanged_) {
	if (scene) scene->OnResize(modeChanged_);
}

void Game::OnFocus(bool focused_) {
	if (scene) scene->OnFocus(focused_);
}

void Game::OnMouseWheel(double xoffset, double yoffset) {
	if (scene) scene->OnMouseWheel(xoffset, yoffset);
}

void Game::OnExit() {
	delayUpdates.Clear();
	ShaderEnd();
	uiHandler.Reset();
	scene.Reset();
	oldScene.Reset();
}
