#include "pch.h"
#include "game.h"

#if defined(_WIN32)
#include <windows.h>
#include <objbase.h>
#endif

static int32_t RunApp(int argc, char** argv) {
	xx::LogInit();
	auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
	for (int i = 1; i < argc; ++i) {
		auto arg = std::string_view(argv[i]);
		if (arg == "--sdr") gg.outputConfig.mode = xx::DXOutputMode::SDR;
		else if (arg == "--hdr") gg.outputConfig.mode = xx::DXOutputMode::HDR;
		else if (arg == "--auto") gg.outputConfig.mode = xx::DXOutputMode::Auto;
		else if (arg == "--vsync") gg.outputConfig.vsync = true;
		else if (arg == "--hidden") gg.hiddenWindow = true;
		else if (arg == "--seconds") {
			if (++i >= argc) { gg.CoutN("--seconds requires a positive duration in seconds"); return 1; }
			gg.runSeconds = std::atof(argv[i]);
			if (gg.runSeconds <= 0) { gg.CoutN("Invalid --seconds value"); return 1; }
		}
		else if (arg == "--shot") {
			if (++i >= argc) { gg.CoutN("--shot requires a png path"); return 1; }
			gg.shotPath = argv[i];
		}
		else if (arg == "--shot-frame") {
			if (++i >= argc) { gg.CoutN("--shot-frame requires a frame count"); return 1; }
			gg.shotFrame = std::atoi(argv[i]);
			if (gg.shotFrame < 2) gg.shotFrame = 2;
		}
		else if (arg == "--state") {
			if (++i >= argc) { gg.CoutN("--state requires a state name"); return 1; }
			gg.startState = argv[i];
		}
		else if (arg == "--autoplay") gg.autoplay = true;
		else if (arg == "--mouse") {
			if (++i >= argc) { gg.CoutN("--mouse requires x,y"); return 1; }
			char* end = nullptr;
			gg.debugMouseX = std::strtof(argv[i], &end);
			gg.debugMouseY = (end && *end == ',') ? std::strtof(end + 1, nullptr) : 0.f;
		}
		else if (arg == "--tour") gg.tour = true;
		else if (arg == "--shot-time") {
			if (++i >= argc) { gg.CoutN("--shot-time requires seconds"); return 1; }
			gg.shotTime = std::atof(argv[i]);
		}
		else if (arg == "--board") {
			if (++i >= argc) { gg.CoutN("--board requires 8 groups of 8 digits separated by '/'"); return 1; }
			gg.debugBoard = argv[i];
		}
		else if (arg == "--xwidth") {
			if (++i >= argc) { gg.CoutN("--xwidth requires a number"); return 1; }
			gg.debugXWidth = float(std::atof(argv[i]));
		}
		else if (arg == "--seed") {
			if (++i >= argc) { gg.CoutN("--seed requires a number"); return 1; }
			gg.seed = uint32_t(std::strtoul(argv[i], nullptr, 0));
		}
		else if (arg == "--help") {
			gg.CoutN("zookeeper_ds [--auto|--sdr|--hdr] [--vsync] [--hidden] [--seconds N]\n"
				"  [--shot out.png] [--shot-frame N | --shot-time S] [--state name] [--seed N]\n"
				"  [--autoplay] [--tour] [--xwidth N] [--board 8x8digits] [--mouse x,y]\n"
				"States: opening, title, howto1, howto2, story[:phase], credit, hiscore,\n"
				"        lvupview[:level], levelup[:level], game[:score], pause[:score], bom, quit, shake,\n"
				"        gameover[:score], gameover_hi[:score]\n"
				"Controls: Left click a tile then an adjacent tile to swap; click the special panel to use it.\n"
				"          HUD buttons: sound on/off, pause, quit.\n"
				"Esc pauses, resumes, goes back or quits from the title.\n"
				"F7 VSync, F8 screenshot, F9 status, F10 120 FPS cap, F11 HDR, Ctrl+Shift+Tab console.");
			return 0;
		}
		else {
			gg.CoutN(std::format("Unknown option: {} (use --help)", argv[i]));
			return 1;
		}
	}
	gg.CoutN(std::format("Output request={} vsync={} white={:.0f} nits start={} seconds={:.2f}",
		xx::DXOutputModeName(gg.outputConfig.mode), gg.outputConfig.vsync ? "on" : "off",
		gg.outputConfig.paperWhiteNits, gg.startState.empty() ? "opening" : gg.startState, gg.runSeconds));
	// XAudio2's CreateMasteringVoice fails with CO_E_NOTINITIALIZED unless COM is initialized on this thread.
#if defined(_WIN32)
	HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
#endif
	int32_t rc = gg.Run();
#if defined(_WIN32)
	if (SUCCEEDED(comHr)) CoUninitialize();
#endif
	return rc;
}

#if defined(_WIN32)
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) { return xx::WinMainUtf8(RunApp); }
#else
int32_t main(int argc, char** argv) { return RunApp(argc, argv); }
#endif
