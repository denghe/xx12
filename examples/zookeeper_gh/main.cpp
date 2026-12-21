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
	}
	return gg.Run();
}

#if defined(_WIN32)
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) { return xx::WinMainUtf8(RunApp); }
#else
int32_t main(int argc, char** argv) { return RunApp(argc, argv); }
#endif
