#include "game.h"

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto shutdown = xx::MakeScopeGuard(xx::LogShutdown);
    terraex::Game game;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--seconds" && i+1 < argc) {
            char* end{};
            game.runSeconds = std::strtod(argv[++i],&end);
            if (*end || !std::isfinite(game.runSeconds) || game.runSeconds <= 0) return 1;
        } else if (arg == "--shot" && i+1 < argc) {
            std::string_view file = argv[++i];
            if (file.empty()) return 1;
            game.capturePath = std::u8string(file.begin(),file.end());
        } else if (arg == "--demo") game.demo = true;
        else if (arg == "--ears") game.earsPreview = true;
        else if (arg == "--grid") game.grid = true;
        else if (arg == "--collision") game.overlay = terraex::Overlay::All;
        else if (arg == "--raw") game.raw = true;
        else if (arg == "--fit") game.fitMap = true;
        else if (arg == "--no-hud") game.hud = false;
        else return 1;
    }
    if (!game.capturePath.empty() && !game.runSeconds) game.runSeconds = 1;
    auto result = game.Run();
    return result ? result : int(game.failed);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
