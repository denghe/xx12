#include "game.h"

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    terra_star::Game game;
    wchar_t* local{};
    size_t length{};
    if (!_wdupenv_s(&local, &length, L"LOCALAPPDATA") && local) {
        game.dataRoot = std::filesystem::path(local) / "xx12" / "TerraStarShip3";
        free(local);
    } else game.dataRoot = "terra-star-ship3-data";
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--seconds" && i+1 < argc) {
            game.runSeconds = std::strtof(argv[++i], nullptr);
            if (!std::isfinite(game.runSeconds) || game.runSeconds <= 0) return 1;
        } else if (std::string_view(argv[i]) == "--world" && i+1 < argc) {
            auto path = std::string_view(argv[++i]);
            if (path.empty()) return 1;
            std::filesystem::path world(std::u8string(path.begin(), path.end()));
            game.overrideWorldDirectory = std::filesystem::absolute(world).lexically_normal();
            game.dataRoot = game.overrideWorldDirectory.parent_path();
        } else return 1;
    }
    auto result = game.Run();
    return result ? result : int(game.failed);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
