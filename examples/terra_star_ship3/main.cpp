#include "game.h"

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    terra_star::Game game;
    auto& directory = game.session.directory;
    wchar_t* local{};
    size_t length{};
    auto saveName = std::format("world-{}-v3", terra_star::Universe::width);
    if (!_wdupenv_s(&local, &length, L"LOCALAPPDATA") && local) {
        directory = std::filesystem::path(local) / "xx12" / "TerraStarShip3" / saveName;
        free(local);
    } else directory = "terra-star-ship3-" + saveName;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--seconds" && i+1 < argc) {
            game.runSeconds = std::strtof(argv[++i], nullptr);
            if (!std::isfinite(game.runSeconds) || game.runSeconds <= 0) return 1;
        } else if (std::string_view(argv[i]) == "--world" && i+1 < argc) {
            auto path = std::string_view(argv[++i]);
            if (path.empty()) return 1;
            directory = std::u8string(path.begin(), path.end());
        } else return 1;
    }
    auto result = game.Run();
    return result ? result : int(game.failed);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
