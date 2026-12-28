#include "pch.h"
#include "game.h"
#include "scene_menu.h"
#include "scene_bench.h"
#include "scene_bmtext_bench.h"
#include "ui_gallery.h"
#include "scene_ui_settings.h"

Game gg;

void Game::Init() {
	title = "xx12 / examples / hello";
	windowSize = designSize = { 1280, 800 };
	minSize = { 640, 480 };
	CoutN("work dir = ", std::filesystem::current_path());
}

void Game::GfxInit() {
	// Procedural rounded-rect 9-slice skins with subtle bright borders.
	auto bg = xx::MakeRoundedS9(32, 6.f, 1.f, { 32, 38, 48, 255 }, { 112, 130, 158, 255 });
	auto panel = xx::MakeRoundedS9(32, 6.f, 1.f, { 22, 26, 34, 248 }, { 78, 92, 116, 255 });
	auto bar = xx::MakeRoundedS9(24, 4.f, 0.f, { 76, 154, 255, 255 }, { 76, 154, 255, 255 });
	auto block = xx::MakeRoundedS9(24, 6.f, 1.f, { 224, 234, 248, 255 }, { 118, 146, 184, 255 });
	auto arrowDown = xx::MakeChevronDownFrame(16);
	uiDefaults.FillSettings<1.f, 1.25f, 0.5f>(
		uiDefaults.font, xx::RGBA8_White, bg, xx::Paddings{ 4, 14, 4, 14 },
		panel, bar, block, whiteTex, whiteTex, arrowDown, whiteTex);

	// init entry scene
	if (!uiCaptureDir.empty()) return;
	if (bmtextBenchMode) SwitchScene<SceneBMTextBench>();
	else if (benchMode) SwitchScene<SceneBench>();
	else SwitchScene<SceneMenu>();
}

void Game::Update() {
	if (!uiCaptureDir.empty()) return gallery::CaptureNext();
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
		auto settings = dynamic_cast<SceneUISettings*>(scene.pointer);
		if (!settings || !settings->Dismiss()) SwitchScene<SceneMenu>();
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
	auto info = xx::DXGetOutputInfo();
	CoutN(std::format("t={:.1f}s fps={} drawCall={} drawVerts={} delayUpdates.len={} "
		"request={} active={} vsync={} white={:.0f} nits status={}",
		time - runStartTime, drawFPS, drawCall, drawVerts, delayUpdates.len,
		xx::DXOutputModeName(info.requested),
		info.hdrActive ? "HDR scRGB" : "SDR", info.vsync ? "on" : "off", info.paperWhiteNits,
		info.status));
	xx::CoutFlush();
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
