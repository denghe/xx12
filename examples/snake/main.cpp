#include "game.h"
#include "xx_log.h"

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto shutdown = xx::MakeScopeGuard(xx::LogShutdown);
    snake::Game game;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--seconds" && i + 1 < argc) {
            game.runSeconds = std::strtof(argv[++i], nullptr);
            if (!std::isfinite(game.runSeconds) || game.runSeconds <= 0) return 1;
        } else if (arg == "--max-fps" && i + 1 < argc) {
            char* end{};
            auto fps = std::strtol(argv[++i], &end, 10);
            if (end == argv[i] || *end || fps < 0 || fps > 1000) return 1;
            game.maxFps = int(fps);
            game.frameLimit = game.maxFps > 0;
        } else if (arg == "--resume-capture") {
            game.resumeCapture = true;
        } else if (arg == "--capture" && i + 1 < argc) {
            game.capturePath = std::u8string_view(reinterpret_cast<char8_t const*>(argv[++i]));
        } else if ((arg == "--shed-steps" || arg == "--grass-percent") && i + 1 < argc) {
            char* end{};
            auto count = std::strtol(argv[++i], &end, 10);
            bool grass = arg == "--grass-percent";
            if (end == argv[i] || *end || count < 0 || count > (grass ? 800 : 25)) return 1;
            (grass ? game.grassPercent : game.shedSteps) = int(count);
        } else return 1;
    }
    if ((game.shedSteps >= 0 || game.grassPercent >= 0) && game.capturePath.empty()) return 1;
    if (game.resumeCapture && (game.capturePath.empty() || game.shedSteps >= 0)) return 1;
    if (!game.capturePath.empty() && !game.runSeconds) game.runSeconds = .5f;
    int result = game.Run();
    if (!game.startupError.empty()) std::fprintf(stderr, "%s\n", game.startupError.c_str());
    return result ? result : int(game.failed);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
