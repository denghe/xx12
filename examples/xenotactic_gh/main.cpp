#include "pch.h"
#include "game.h"

#if defined(_WIN32)
#include <windows.h>
#endif

static int32_t RunApp(int argc, char** argv) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
	for (int i = 1; i < argc; ++i) {
		auto arg = std::string_view(argv[i]);
		if (arg == "--sdr") gg.outputConfig.mode = xx::DXOutputMode::SDR;
		else if (arg == "--hdr") gg.outputConfig.mode = xx::DXOutputMode::HDR;
		else if (arg == "--vsync") gg.outputConfig.vsync = true;
		else if (arg == "--headless") gg.headless = true;
		else if (arg == "--seconds" && i + 1 < argc) {
			gg.runSeconds = std::atof(argv[++i]);
		}
		else if (arg == "--mission" && i + 1 < argc) {
			gg.autoStartMission = std::clamp(std::atoi(argv[++i]), 1, 6) - 1;
		}
		else if (arg == "--screen" && i + 1 < argc) {
			auto s = std::string_view(argv[++i]);
			if (s == "missions") gg.autoStartScreen = 1;
			else if (s == "help") gg.autoStartScreen = 2;
			else gg.autoStartScreen = 0;
		}
		else if (arg == "--capture" && i + 1 < argc) {
			gg.capturePath = argv[++i];
		}
		else if (arg == "--debug-hover" && i + 1 < argc) {
			auto s = std::string(argv[++i]);
			auto comma = s.find(',');
			if (comma != std::string::npos) {
				gg.debugHoverX = (float)std::atof(s.substr(0, comma).c_str());
				gg.debugHoverY = (float)std::atof(s.substr(comma + 1).c_str());
			}
		}
		else if (arg == "--debug-slot" && i + 1 < argc) {
			gg.debugSlot = std::atoi(argv[++i]);
		}
		else if (arg == "--debug-start") {
			gg.debugStartWave = true;
		}
		else if (arg == "--debug-place" && i + 1 < argc) {
			auto s = std::string(argv[++i]);
			auto comma = s.find(',');
			if (comma != std::string::npos) {
				gg.debugPlaceC = std::atoi(s.substr(0, comma).c_str());
				gg.debugPlaceR = std::atoi(s.substr(comma + 1).c_str());
			}
		}
		else if (arg == "--size" && i + 2 < argc) {
			auto w = (float)std::atof(argv[++i]);
			auto h = (float)std::atof(argv[++i]);
			gg.windowSize = { w, h };
			gg.minSize = { 320, 240 };
			gg.sizeOverridden = true;
		}
	}
	return gg.Run();
}

#if defined(_WIN32)
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) { return xx::WinMainUtf8(RunApp); }
#else
int32_t main(int argc, char** argv) { return RunApp(argc, argv); }
#endif
