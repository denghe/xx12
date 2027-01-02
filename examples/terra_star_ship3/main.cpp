#include "game.h"
#include "data_lock.h"

static int RunApp(int argc, char** argv) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    // Outlive Game, including scene destructors, asynchronous jobs and LMDB handles.
    terra_star::DataDirectoryLock dataLock;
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
            game.overrideMapPath = std::filesystem::absolute(world).lexically_normal();
            game.dataRoot = game.overrideMapPath.parent_path();
        } else return 1;
    }
    game.dataRoot = std::filesystem::absolute(game.dataRoot).lexically_normal();
    if (auto ec = dataLock.Acquire(game.dataRoot)) {
        bool busy = ec.value() == ERROR_SHARING_VIOLATION || ec.value() == ERROR_LOCK_VIOLATION;
        if (game.runSeconds <= 0) {
            std::wstring message = busy ? L"该数据目录已被占用，请先关闭正在使用它的游戏实例。"
                                        : L"无法锁定数据目录，请检查路径和写入权限。";
            message += L"\n\n" + game.dataRoot.wstring() + L"\n错误码：" + std::to_wstring(ec.value());
            MessageBoxW(nullptr, message.c_str(), L"Terra Star Ship 3", MB_OK | MB_ICONWARNING);
        }
        return busy ? 2 : 3;
    }
    auto result = game.Run();
    return result ? result : int(game.failed);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return xx::WinMainUtf8(RunApp);
}
