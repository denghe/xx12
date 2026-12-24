#include "xx_gamebase.h"
#include "game.h"

#include <algorithm>
#include <cwchar>
#include <string>

static float ParseFloatAfter(wchar_t const* cmd, wchar_t const* key, int keyLen) {
    auto p = std::wcsstr(cmd, key);
    if (!p) return 0.f;
    p += keyLen;
    while (*p == L' ') ++p;
    return std::wcstof(p, nullptr);
}
static int ParseIntAfter(wchar_t const* cmd, wchar_t const* key, int keyLen, int def = 0) {
    auto p = std::wcsstr(cmd, key);
    if (!p) return def;
    p += keyLen;
    while (*p == L' ') ++p;
    return int(std::wcstol(p, nullptr, 10));
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdLine, int) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);

    st::Game game;
    game.hiddenWindow_ = false;

    if (cmdLine) {
        if (std::wcsstr(cmdLine, L"--hidden")) { game.hiddenWindow_ = true; game.hiddenWindow = true; }
        if (std::wcsstr(cmdLine, L"--native")) { game.nativeSize_ = true; }
        if (std::wcsstr(cmdLine, L"--sdr")) { game.outputConfig.mode = xx::DXOutputMode::SDR; }
        if (std::wcsstr(cmdLine, L"--menu")) game.forceMenu_ = true;
        if (std::wcsstr(cmdLine, L"--buy")) game.forceBuy_ = true;
        if (std::wcsstr(cmdLine, L"--fight")) game.forceFight_ = true;
        if (std::wcsstr(cmdLine, L"--auto")) game.autoPlay_ = true;
        if (auto p = std::wcsstr(cmdLine, L"--seconds")) game.autoQuitSeconds_ = std::max(0.f, ParseFloatAfter(cmdLine, L"--seconds", 9));
        if (auto p = std::wcsstr(cmdLine, L"--shotat")) game.shotAt_ = std::max(0.2f, ParseFloatAfter(cmdLine, L"--shotat", 8));
        if (auto p = std::wcsstr(cmdLine, L"--gametype")) { game.devGameType_ = ParseIntAfter(cmdLine, L"--gametype", 10, 0); game.forceBuy_ = false; game.forceMenu_ = false; game.forceFight_ = false; }
        if (auto p = std::wcsstr(cmdLine, L"--day")) game.devDay_ = ParseIntAfter(cmdLine, L"--day", 5, 0);
        if (auto p = std::wcsstr(cmdLine, L"--cash")) game.devCash_ = ParseIntAfter(cmdLine, L"--cash", 6, -1);
        if (auto p = std::wcsstr(cmdLine, L"--diff")) game.devDiff_ = ParseIntAfter(cmdLine, L"--diff", 6, 0);
        if (auto p = std::wcsstr(cmdLine, L"--sunpos")) game.devSunPos_ = ParseFloatAfter(cmdLine, L"--sunpos", 8);
        if (auto p = std::wcsstr(cmdLine, L"--window")) {
            p += 8;
            while (*p == L' ') ++p;
            int w = int(std::wcstol(p, nullptr, 10));
            auto n1 = std::wcsstr(p, L",");
            if (n1) { int h = int(std::wcstol(n1 + 1, nullptr, 10)); if (w > 0 && h > 0) { game.devWinW_ = w; game.devWinH_ = h; } }
        }
        if (std::wcsstr(cmdLine, L"--allguns")) game.devAllGuns_ = true;
        if (auto p = std::wcsstr(cmdLine, L"--weapon")) game.devGun_ = ParseIntAfter(cmdLine, L"--weapon", 8, -1);
        if (auto p = std::wcsstr(cmdLine, L"--shot")) {
            p += 6;
            while (*p == L' ') ++p;
            std::wstring path(p);
            if (auto q = path.find(L' '); q != std::wstring::npos) path.resize(q);
            game.shotPath_.assign(path.begin(), path.end());
        }
        if (auto p0 = std::wcsstr(cmdLine, L"--click")) {
            wchar_t const* cur = p0;
            while ((cur = std::wcsstr(cur, L"--click")) != nullptr) {
                cur += 7;
                while (*cur == L' ') ++cur;
                float ct = std::wcstof(cur, nullptr);
                auto n1 = std::wcsstr(cur, L",");
                if (!n1) break;
                float cx = std::wcstof(n1 + 1, nullptr);
                auto n2 = std::wcsstr(n1 + 1, L",");
                if (!n2) break;
                float cy = std::wcstof(n2 + 1, nullptr);
                game.clicks_.push_back({ ct, { cx, cy }, false });
                cur = n2;
            }
        }
        if (auto p = std::wcsstr(cmdLine, L"--hover")) {
            p += 7;
            while (*p == L' ') ++p;
            float hx = std::wcstof(p, nullptr);
            auto n1 = std::wcsstr(p, L",");
            if (n1) {
                float hy = std::wcstof(n1 + 1, nullptr);
                game.hoverOverride_ = true;
                game.hoverPos_ = { hx, hy };
            }
        }
        if (std::wcsstr(cmdLine, L"--press")) game.pressOverride_ = true;
        if (auto p = std::wcsstr(cmdLine, L"--hold")) {
            p += 6;
            while (*p == L' ') ++p;
            game.holdAt_ = std::wcstof(p, nullptr);
            auto n1 = std::wcsstr(p, L",");
            if (n1) {
                float hx = std::wcstof(n1 + 1, nullptr);
                auto n2 = std::wcsstr(n1 + 1, L",");
                if (n2) {
                    game.holdPos_ = { hx, std::wcstof(n2 + 1, nullptr) };
                }
            }
        }
    }

    return game.Run();
}
