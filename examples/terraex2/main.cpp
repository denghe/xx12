#include "game.h"
#include <cmath>
#include <cstdlib>
#include <string_view>

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto shutdown = xx::MakeScopeGuard(xx::LogShutdown);
    terraex2::Game game;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--seconds" && i + 1 < argc) {
            char* end{};
            game.runSeconds = std::strtod(argv[++i], &end);
            if (*end || !std::isfinite(game.runSeconds) || game.runSeconds <= 0) return 1;
        } else if (arg == "--shot" && i + 1 < argc) {
            std::string_view file = argv[++i];
            if (file.empty()) return 1;
            game.capturePath = std::u8string(file.begin(), file.end());
        } else if (arg == "--fit") {
            game.fitMap = true;
        } else if (arg == "--scale" && i + 1 < argc) {
            char* end{};
            game.initialScale = std::strtod(argv[++i], &end);
            if (*end || !std::isfinite(game.initialScale) || game.initialScale <= 0) return 1;
        } else {
            return 1;
        }
    }
    int rc = game.Run();
    return rc ? rc : (game.failed ? 1 : 0);
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) { return RunApp(__argc, __argv); }
#else
int main(int argc, char** argv) { return RunApp(argc, argv); }
#endif
