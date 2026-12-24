#include "xx_gamebase.h"
#include "game.h"

#include <cwchar>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdLine, int) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);

    kr::Game game;
    game.hiddenWindow = false;

    if (cmdLine && std::wcsstr(cmdLine, L"--hidden")) { game.hiddenWindow = true; }

    if (cmdLine) {
        if (auto p = std::wcsstr(cmdLine, L"--level")) {
            p += 7;
            while (*p == L' ') ++p;
            int v = std::wcstol(p, nullptr, 10);
            game.screen_ = 1;
            game.menuLevel_ = std::max(0, std::min(18, v - 1));
        }
        if (auto p = std::wcsstr(cmdLine, L"--mode")) {
            p += 6;
            while (*p == L' ') ++p;
            game.menuMode_ = std::max(0, std::min(2, int(std::wcstol(p, nullptr, 10))));
        }
        if (auto p = std::wcsstr(cmdLine, L"--seconds")) {
            p += 9;
            while (*p == L' ') ++p;
            game.autoQuitSeconds_ = std::max(0.f, std::wcstof(p, nullptr));
        }
        if (auto p = std::wcsstr(cmdLine, L"--shot")) {
            p += 6;
            while (*p == L' ') ++p;
            std::wstring path(p);
            if (auto q = path.find(L' '); q != std::wstring::npos) path.resize(q);
            game.shotPath_.assign(path.begin(), path.end());
        }
        if (auto p = std::wcsstr(cmdLine, L"--auto")) {
            game.autoPlay_ = true;
        }
        if (std::wcsstr(cmdLine, L"--nobuild")) { game.autoBuild_ = false; }

        // dev helper: open the world map with a level's panel already showing
        if (auto p = std::wcsstr(cmdLine, L"--panel")) {
            p += 7;
            while (*p == L' ') ++p;
            game.screen_ = 0;
            game.menuLevel_ = std::max(0, std::min(18, int(std::wcstol(p, nullptr, 10))));
            game.panelOpen_ = true;
            game.panelT_ = 1.f;
        }
        if (std::wcsstr(cmdLine, L"--map")) { game.screen_ = 0; }
        // --native: render at the original 700x600 so captures compare 1:1 with the SWF
        if (std::wcsstr(cmdLine, L"--native")) { game.nativeSize_ = true; }
        // --sdr: force SDR presentation. Captures read the swapchain back buffer, so an auto
        // HDR scRGB/PQ path makes every pixel read back washed out (max channel ~148).
        if (std::wcsstr(cmdLine, L"--sdr")) { game.outputConfig.mode = xx::DXOutputMode::SDR; }

        // --click t,x,y  (repeatable): synthetic stage-space click at t seconds
        {
            wchar_t const* cur = cmdLine;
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

        // --hover x,y (and --press): dev-only virtual cursor position for hover/press screenshots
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
        if (std::wcsstr(cmdLine, L"--press")) { game.pressOverride_ = true; }

        // dev helper: --cash N overrides starting cash; --trace <file> appends gameplay events
        if (auto p = std::wcsstr(cmdLine, L"--cash")) {
            p += 6;
            while (*p == L' ') ++p;
            game.devCash_ = std::max(0, int(std::wcstol(p, nullptr, 10)));
        }
        if (auto p = std::wcsstr(cmdLine, L"--hero-level")) {
            p += 12;
            while (*p == L' ') ++p;
            game.devHeroLevel_ = std::max(1, std::min(10, int(std::wcstol(p, nullptr, 10))));
        }
        if (auto p = std::wcsstr(cmdLine, L"--trace")) {
            p += 7;
            while (*p == L' ') ++p;
            std::wstring path(p);
            if (auto q = path.find(L' '); q != std::wstring::npos) path.resize(q);
            game.tracePath_.assign(path.begin(), path.end());
        }
        // dev helper: --burst prefix,t0,t1,... captures prefix_0, prefix_1 ... at those process times
        if (auto p = std::wcsstr(cmdLine, L"--burst")) {
            p += 7;
            while (*p == L' ') ++p;
            std::wstring token(p);
            if (auto q = token.find(L' '); q != std::wstring::npos) token.resize(q);
            std::wstring prefix;
            int idx = 0;
            size_t pos = 0;
            while (pos <= token.size()) {
                size_t comma = token.find(L',', pos);
                std::wstring part = token.substr(pos, comma == std::wstring::npos ? std::wstring::npos : comma - pos);
                if (idx == 0) prefix = part;
                else if (!part.empty()) {
                    std::wstring path = prefix + L"_" + std::to_wstring(idx - 1);
                    game.burst_.push_back({ std::wcstof(part.c_str(), nullptr), std::string(path.begin(), path.end()) });
                }
                if (comma == std::wstring::npos) break;
                pos = comma + 1;
                ++idx;
            }
            game.burstDone_.assign(game.burst_.size(), false);
        }
        if (auto p = std::wcsstr(cmdLine, L"--shotat")) {

            p += 8;
            while (*p == L' ') ++p;
            game.shotAt_ = std::max(0.2f, std::wcstof(p, nullptr));
        }
    }

    return game.Run();
}
