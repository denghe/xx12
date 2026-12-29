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
        } else if (arg == "--ship-scale" && i + 1 < argc) {
            char* end{};
            double v = std::strtod(argv[++i], &end);
            if (*end || !std::isfinite(v) || v < terraex2::Ship::MinSizeScale
                || v > terraex2::Ship::MaxSizeScale) return 1;
            game.cliShipScale = v;
        } else if (arg == "--ship-speed" && i + 1 < argc) {
            char* end{};
            double v = std::strtod(argv[++i], &end);
            if (*end || !std::isfinite(v) || v < terraex2::Ship::MinSpeedScale
                || v > terraex2::Ship::MaxSpeedScale) return 1;
            game.cliShipSpeed = v;
        } else if (arg == "--vfx-style" && i + 1 < argc) {
            terraex2::Ship::VfxStyle st{};
            if (!terraex2::Ship::ParseVfxStyle(argv[++i], st)) return 1;
            game.cliVfxStyle = st;
        } else if (arg == "--particle-mode" && i + 1 < argc) {
            terraex2::Ship::ParticleMode pm{};
            if (!terraex2::Ship::ParseParticleMode(argv[++i], pm)) return 1;
            game.cliParticleMode = pm;
        } else if (arg == "--open-vfx-menu") {
            game.openVfxMenuOnStart = true;
        } else if (arg == "--open-vfx-panel") {
            game.cliOpenVfxPanel = true;
        } else if (arg == "--close-vfx-panel") {
            game.cliOpenVfxPanel = false;
        } else if (arg == "--config" && i + 1 < argc) {
            std::string_view file = argv[++i];
            if (file.empty()) return 1;
            game.configPath = std::u8string(file.begin(), file.end());
        } else if (arg == "--no-load-config") {
            game.noLoadConfig = true;
        } else if (arg == "--no-save-config") {
            game.noSaveConfig = true;
        } else if (arg == "--save-config") {
            game.saveConfigOnStart = true;
        } else if (arg == "--demo") {
            game.demoMode = true;
        } else if (arg == "--shake-test") {
            game.shakeTest = true;
        } else if (arg == "--rock-preview") {
            game.rockPreview = true;
        } else if (arg == "--rock-preview-offset" && i + 2 < argc) {
            char* endX{};
            char* endY{};
            double x = std::strtod(argv[++i], &endX);
            double y = std::strtod(argv[++i], &endY);
            if (*endX || *endY || !std::isfinite(x) || !std::isfinite(y)) return 1;
            game.rockPreviewOffsetX = x;
            game.rockPreviewOffsetY = y;
        } else if (arg == "--overlay") {
            game.cliShowOverlay = true;
        } else if (arg == "--no-light") {
            game.cliLighting = false;
        } else if (arg == "--no-weather") {
            game.cliWeathering = false;
        } else if (arg == "--light-range" && i + 1 < argc) {
            char* end{};
            long v = std::strtol(argv[++i], &end, 10);
            if (*end || v < terraex2::View::MinLightRange || v > terraex2::View::MaxLightRange) return 1;
            game.cliLightRange = int(v);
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
