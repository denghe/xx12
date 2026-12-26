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
        } else if (arg == "--capture" && i + 1 < argc) {
            game.capturePath = std::u8string_view(reinterpret_cast<char8_t const*>(argv[++i]));
        } else return 1;
    }
    if (!game.capturePath.empty() && !game.runSeconds) game.runSeconds = .5f;
    int result = game.Run();
    if (!game.startupError.empty()) std::fprintf(stderr, "%s\n", game.startupError.c_str());
    return result ? result : int(game.failed);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
