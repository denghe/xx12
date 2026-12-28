#include "pch.h"
#include "game.h"

#if defined(_WIN32)
#include <windows.h>
#endif

// Windowed build: no console window is created. Output goes to the in-game console (press Ctrl+Shift+Tab)
// and to inherited stdout / stderr handles when the process was started with them.
static int32_t RunApp(int argc, char** argv) {
	xx::LogInit();
	auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
	for (int i = 1; i < argc; ++i) {
		auto arg = std::string_view(argv[i]);
		if (arg == "--sdr") gg.outputConfig.mode = xx::DXOutputMode::SDR;
		else if (arg == "--hdr") gg.outputConfig.mode = xx::DXOutputMode::HDR;
		else if (arg == "--auto") gg.outputConfig.mode = xx::DXOutputMode::Auto;
		else if (arg == "--vsync") gg.outputConfig.vsync = true;
		else if (arg == "--ui-capture") {
			if (++i >= argc || !argv[i][0]) {
				gg.CoutN("--ui-capture requires an output directory");
				return 1;
			}
			gg.uiCaptureDir = std::u8string_view(reinterpret_cast<char8_t const*>(argv[i]));
		}
		else if (arg == "--bench") {
			gg.benchMode = true;
			gg.outputConfig.vsync = false;
		}
		else if (arg == "--bench3m") {
			gg.benchMode = true;
			gg.benchQuads = 3000000;
			gg.benchQuadSize = 3.f;
			gg.outputConfig.vsync = false;
		}
		else if (arg == "--bench3m-mt") {
			gg.benchMode = true;
			gg.benchMT = true;
			gg.benchQuads = 3000000;
			gg.benchQuadSize = 3.f;
			gg.outputConfig.vsync = false;
		}
		else if (arg == "--bench-crossover") {
			gg.benchMode = true;
			gg.benchCrossover = true;
			gg.outputConfig.vsync = false;
		}
		else if (arg == "--bench-threads") {
			if (++i >= argc) {
				gg.CoutN("--bench-threads requires a positive integer");
				return 1;
			}
			gg.benchThreads = std::max(1, std::atoi(argv[i]));
		}
		else if (arg == "--bmtext-bench") {
			gg.bmtextBenchMode = true;
			gg.outputConfig.vsync = false;
		}
		else if (arg == "--seconds") {
			if (++i >= argc) {
				gg.CoutN("--seconds requires a positive duration in seconds");
				return 1;
			}
			auto duration = std::string_view(argv[i]);
			auto start = duration.find_first_not_of(" \t\n\r\f\v");
			if (start != std::string_view::npos) duration.remove_prefix(start);
			if (duration.starts_with('+')) duration.remove_prefix(1);
			auto numberFormat = std::chars_format::general;
			if (duration.starts_with("0x") || duration.starts_with("0X")) {
				duration.remove_prefix(2);
				numberFormat = std::chars_format::hex;
			}
			auto [end, error] = std::from_chars(duration.data(), duration.data() + duration.size(), gg.runSeconds, numberFormat);
			if (error != std::errc{} || end != duration.data() + duration.size()
				|| !std::isfinite(gg.runSeconds) || gg.runSeconds <= 0) {
				gg.CoutN(std::format("Invalid --seconds value: {}", argv[i]));
				return 1;
			}
		}
		else if (arg == "--help") {
			gg.CoutN("hello [--auto|--sdr|--hdr] [--vsync] [--seconds N] [--ui-capture DIR]\n"
				"--ui-capture DIR exports all UI Gallery pages in each theme as SDR PNGs and exits.\n"
				"Defaults: Auto, VSync off, uncapped, paper white 203 nits, main menu.\n"
				"Esc in the menu exits. F7 VSync, F8 screenshot, F9 status, F10 120 FPS cap, F11 HDR.\n"
				"Ctrl+Shift+Tab shows or hides the in-game console.");
			return 0;
		}
		else {
			gg.CoutN(std::format("Unknown option: {} (use --help)", argv[i]));
			return 1;
		}
	}
	if (!gg.uiCaptureDir.empty()) gg.outputConfig.mode = xx::DXOutputMode::SDR;
	gg.CoutN(std::format("Output request={} vsync={} white={:.0f} nits seconds={:.2f}",
		xx::DXOutputModeName(gg.outputConfig.mode), gg.outputConfig.vsync ? "on" : "off",
		gg.outputConfig.paperWhiteNits, gg.runSeconds));
	auto result = gg.Run();
	return gg.uiCaptureFailed ? 1 : result;
}

#if defined(_WIN32)
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) { return xx::WinMainUtf8(RunApp); }
#else
int32_t main(int argc, char** argv) { return RunApp(argc, argv); }
#endif
