#include "pch.h"
#include "game.h"
#include "zoo_scene.h"
#include "xx_capture.h"

Game gg;

void Game::Init() {
	title = "xx12 / examples / zookeeper_ds";
	designSize = { 350, 360 };
	windowSize = { 700, 720 };
	minSize = { 350, 360 };
	sysFontChars = BuildZooFontChars();
	CoutN("work dir = ", std::filesystem::current_path());
}

void Game::GfxInit() {
	auto bg = xx::MakeRoundedS9(32, 6.f, 1.f, { 32, 38, 48, 255 }, { 112, 130, 158, 255 });
	auto panel = xx::MakeRoundedS9(32, 6.f, 1.f, { 22, 26, 34, 248 }, { 78, 92, 116, 255 });
	auto bar = xx::MakeRoundedS9(24, 4.f, 0.f, { 76, 154, 255, 255 }, { 76, 154, 255, 255 });
	auto block = xx::MakeRoundedS9(24, 6.f, 1.f, { 224, 234, 248, 255 }, { 118, 146, 184, 255 });
	auto arrowDown = xx::MakeChevronDownFrame(16);
	uiDefaults.FillSettings<1.f, 1.25f, 0.5f>(
		uiDefaults.font, xx::RGBA8_White, bg, xx::Paddings{ 4, 14, 4, 14 },
		panel, bar, block, whiteTex, whiteTex, arrowDown, whiteTex);
	SwitchScene<ZooScene>();
}

void Game::Update() {
	if (!runClockStarted) {
		runClockStarted = true;
		runStartTime = time;
	}

	if (!shotPath.empty()) {
		if (!captured) {
			auto zs = dynamic_cast<ZooScene*>(scene.pointer);
			bool due = (shotTime >= 0.0) ? (double(time) >= shotTime) : (zs && zs->frameCount >= shotFrame);
			if (zs && due) {
				captured = true;
				xx::RequestAsyncCapture(std::filesystem::path(shotPath));
				shotWaitUntil = time + 1.0;
				CoutN("capture requested: ", shotPath);
			}
		} else if (time >= shotWaitUntil) {
			CoutN("capture wait done");
			running = false;
			return;
		}
	}

	if (runSeconds > 0 && time - runStartTime >= runSeconds) {
		CoutN(std::format("Timed run complete: {:.2f} seconds", time - runStartTime));
		running = false;
		return;
	}

	auto escape = bool(keyboard[GLFW_KEY_ESCAPE]);
	if (escape && !escapeDown) {
		if (dynamic_cast<ZooScene*>(scene.pointer)) {
			// handled by the scene; on the title screen Esc exits
			if (auto zs = dynamic_cast<ZooScene*>(scene.pointer); zs && zs->st == ZooScene::State::Title) {
				running = false;
				return;
			}
		}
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
	SleepSecs(1.0 / 60.0 - (xx::PlatformTime() - time));
#endif
}

void Game::Stat() {
	auto info = xx::DXGetOutputInfo();
	CoutN(std::format("t={:.1f}s fps={} drawCall={} drawVerts={} request={} active={} vsync={} white={:.0f} nits status={}",
		time - runStartTime, drawFPS, drawCall, drawVerts,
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
	// Release XAudio2 voices while COM is still initialized on this thread.
	sound.Shutdown();
	delayUpdates.Clear();
	ShaderEnd();
	uiHandler.Reset();
	scene.Reset();
	oldScene.Reset();
}
