#include "game.h"
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace cake {
namespace {
int Run(int argc, char** argv) {
    xx::LogInit();
    auto cleanup = xx::MakeScopeGuard(xx::LogShutdown);
    Game game;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg == "--seconds" && i + 1 < argc) game.seconds = std::strtof(argv[++i], nullptr);
        else if (arg == "--capture" && i + 1 < argc)
            game.capturePath = std::u8string_view(reinterpret_cast<char8_t const*>(argv[++i]));
        else if (arg == "--debug-layer") game.outputConfig.debugLayer = true;
        else if (arg == "--profile") game.profile = true;
        else if (arg == "--self-test") game.selfTest = true;
        else if (arg == "--scoop") game.autoScoop = true;
    }
    if (game.selfTest && game.seconds <= 0) game.seconds = 15;
    if (!game.capturePath.empty() && game.seconds <= 0) game.seconds = 5;
    auto result = game.Run();
    if (!game.startupError.empty()) std::fprintf(stderr, "%s\n", game.startupError.c_str());
    if (game.selfTest && !game.testPassed) return 3;
    return game.captureFailed ? 2 : result;
}
} // namespace
} // namespace cake

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) try {
    auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto cleanup = xx::MakeScopeGuard([&] { if (SUCCEEDED(hr)) CoUninitialize(); });
    return xx::WinMainUtf8(cake::Run);
} catch (std::exception const& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
} catch (std::string const& e) {
    std::fprintf(stderr, "%s\n", e.c_str());
    return 1;
}
