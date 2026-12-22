#include "renderer.h"
#include "xx_gamebase.h"
#include "xx_capture.h"
#include "xx_console.h"
#include <windowsx.h>
#include <cstdlib>
#include <map>
#include <cstdio>

namespace cake {
namespace {
struct Game final : xx::GameBase {
    std::unique_ptr<Set> objects;
    std::unique_ptr<Simulation> sim;
    std::unique_ptr<Hud> hud;
    Renderer renderer;
    std::map<UINT, Vec> touches;
    double pinch{}, pinchScale{}, seconds{}, elapsed{};
    bool ready{}, tracking{}, toggleScreen{}, captureFailed{};
    std::filesystem::path capturePath;
    xx::XY windowed;

    void Init() override {
        title = "圣诞焦糖布丁 · Crème Caramel";
        designSize = windowSize = {1280, 800};
        minSize = {320, 216};
        clearColor = {21, 14, 9, 255};
        outputConfig.vsync = true;
        if (!capturePath.empty()) outputConfig.mode = xx::DX12OutputMode::SDR;
    }

    void GfxInit() override {
        hud = std::make_unique<Hud>();
        objects = std::make_unique<Set>();
        sim = std::make_unique<Simulation>(objects->spoon);
        renderer.init(*objects);
        layout();
        wnd->SetNativeMessageHook(
            [this](void* handle, UINT msg, WPARAM wp, LPARAM lp) { return message(HWND(handle), msg, wp, lp); });
    }

    void layout() {
        float dpi = GetDpiForWindow(HWND(wnd->NativeHandle())) / 96.f;
        // Keep the original CSS breakpoints in the default 1280 x 800 view.
        dpi =
            std::clamp(dpi, 1.f, std::max(1.f, std::min(windowSize.x / designSize.x, windowSize.y / designSize.y)));
        sim->resize(windowSize.x, windowSize.y);
        hud->resize(int(windowSize.x), int(windowSize.y), dpi);
        renderer.resize(int(windowSize.x), int(windowSize.y));
    }
    void OnResize(bool) override {
        if (sim) layout();
    }
    void OnExit() override { wnd->SetNativeMessageHook({}); }
    void OnFocus(bool active) override {
        if (!active && sim) cancel();
    }
    void OnMouseWheel(double, double dy) override {
        if (ready && !console->visible) sim->magnify(sim->camera.tz * exp(dy * .12));
    }

    void cancel() {
        touches.clear();
        pinch = 0;
        sim->cancel();
        hud->pressed = hud->hot = Button::None;
    }
    void activate(Button b) {
        switch (b) {
        case Button::Reset:
            cancel();
            sim->reset();
            break;
        case Button::Expand:
            toggleScreen = true;
            break;
        case Button::Shake:
            sim->setMode(Mode::Shake);
            if (!sim->busy()) sim->space();
            break;
        case Button::Scoop:
            sim->setMode(Mode::Scoop);
            break;
        case Button::Orbit:
            sim->setMode(Mode::Orbit);
            break;
        default:
            break;
        }
    }

    void key(UINT k, bool repeat) {
        hud->reveal();
        if (repeat && (k < VK_LEFT || k > VK_DOWN)) return;
        if (k == VK_TAB) {
            if (GetKeyState(VK_CONTROL) < 0) return;
            int i = int(hud->focus);
            hud->focus = Button(GetKeyState(VK_SHIFT) < 0 ? (i <= 1 ? 5 : i - 1) : i % 5 + 1);
            return;
        }
        if ((k == VK_RETURN || k == VK_SPACE) && hud->focus != Button::None) {
            activate(hud->focus);
            return;
        }
        switch (k) {
        case '1':
        case '2':
        case '3':
            sim->setMode(Mode(k - '1'));
            break;
        case 'R':
            activate(Button::Reset);
            break;
        case 'F':
            activate(Button::Expand);
            break;
        case VK_ESCAPE:
            hud->focus = Button::None;
            if (isFullScreen)
                toggleScreen = true;
            else {
                sim->dismiss();
                sim->setMode(Mode::Shake);
            }
            break;
        case VK_SPACE:
            sim->space();
            break;
        case VK_LEFT:
            sim->arrows(1, 0);
            break;
        case VK_RIGHT:
            sim->arrows(-1, 0);
            break;
        case VK_UP:
            sim->arrows(0, 1);
            break;
        case VK_DOWN:
            sim->arrows(0, -1);
            break;
        }
    }

    void pointer(UINT msg, float x, float y, bool orbit = false) {
        hud->reveal();
        auto b = hud->hit(x, y);
        if (msg == WM_MOUSEMOVE) {
            hud->hot = b;
            if (b == Button::None || sim->dragging())
                sim->move(x, y);
            else
                sim->leave();
        } else if (msg == WM_LBUTTONDOWN) {
            hud->focus = Button::None;
            hud->pressed = b;
            if (b == Button::None) sim->down(x, y, orbit);
        } else {
            if (hud->pressed != Button::None) {
                if (b == hud->pressed) activate(b);
            } else
                sim->release(x, y);
            hud->pressed = Button::None;
        }
    }

    void touch(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        UINT id = GET_POINTERID_WPARAM(wp);
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        float x = float(pt.x), y = float(pt.y);
        if (msg != WM_POINTERDOWN && !touches.contains(id)) return;
        if (IS_POINTER_CANCELED_WPARAM(wp)) {
            cancel();
            return;
        }
        if (msg == WM_POINTERUP) {
            if (touches.size() == 1 && pinch == 0) pointer(WM_LBUTTONUP, x, y);
            touches.erase(id);
            if (touches.empty()) {
                pinch = 0;
                hud->hot = Button::None;
            }
            return;
        }
        touches[id] = {x, y};
        if (touches.size() >= 2) {
            auto first = touches.begin();
            auto distance = std::max(1., (first->second - std::next(first)->second).length());
            if (!pinch) {
                sim->cancel();
                hud->pressed = Button::None;
                pinch = distance;
                pinchScale = sim->camera.tz;
            }
            sim->magnify(pinchScale * distance / pinch);
            hud->reveal();
        } else if (!pinch)
            pointer(msg == WM_POINTERDOWN ? WM_LBUTTONDOWN : WM_MOUSEMOVE, x, y);
    }

    LRESULT message(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (!ready || console->visible) return 0;
        float x = float(GET_X_LPARAM(lp)), y = float(GET_Y_LPARAM(lp));
        switch (msg) {
        case WM_KEYDOWN:
            if (wp == VK_TAB && GetKeyState(VK_CONTROL) < 0)
                cancel();
            else
                key(UINT(wp), bool(lp & (1LL << 30)));
            break;
        case WM_POINTERDOWN:
        case WM_POINTERUPDATE:
        case WM_POINTERUP: {
            POINTER_INPUT_TYPE type;
            if (GetPointerType(GET_POINTERID_WPARAM(wp), &type) && (type == PT_TOUCH || type == PT_PEN)) {
                touch(hwnd, msg, wp, lp);
                return 1;
            }
            break;
        }
        case WM_POINTERCAPTURECHANGED:
            if (touches.contains(GET_POINTERID_WPARAM(wp))) cancel();
            break;
        case WM_MOUSEMOVE:
            if (!tracking) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd};
                tracking = TrackMouseEvent(&track) != FALSE;
            }
            if (touches.empty()) pointer(msg, x, y);
            break;
        case WM_MOUSELEAVE:
            tracking = false;
            hud->hot = Button::None;
            sim->leave();
            break;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
            if (touches.empty()) pointer(WM_LBUTTONDOWN, x, y, (wp & (MK_RBUTTON | MK_MBUTTON | MK_SHIFT)) != 0);
            break;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
            if (touches.empty()) pointer(WM_LBUTTONUP, x, y);
            break;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            if (sim->dragging() || hud->pressed != Button::None) cancel();
            break;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                setCursor();
                return TRUE;
            }
            break;
        }
        return 0;
    }

    void setCursor() {
        auto shape = hud->hot != Button::None || sim->cursor == Cursor::Hand ? IDC_HAND
                     : sim->cursor == Cursor::Cross                          ? IDC_CROSS
                     : sim->dragging()                                       ? IDC_SIZEALL
                                                                             : IDC_HAND;
        SetCursor(hud->hidden() ? nullptr : LoadCursorW(nullptr, shape));
    }
    void Delay() override {
        // GameBase restores the system arrow after drawing its own UI.
        if (ready && tracking && focused && !console->visible) setCursor();
    }

    void Update() override {
        if (toggleScreen) {
            toggleScreen = false;
            if (isFullScreen)
                SetWindowMode(windowed);
            else {
                windowed = windowSize;
                SetBorderlessMode();
            }
            hud->reveal();
        }
        if (!ready) ready = sim->load();
        bool changed = ready && sim->tick(delta);
        hud->update(*sim, ready, isFullScreen, std::min(double(delta), .051));
        renderer.update(*sim, changed);

        if (ready && seconds > 0 && (elapsed += delta) >= seconds) {
            if (!capturePath.empty())
                delayUpdates.Emplace([this] {
                    auto shot = xx::CaptureBackbuffer(true, capturePath, true, false);
                    captureFailed = shot.savedFile.empty();
                });
            running = false;
        }
    }
    void Draw() override { renderer.draw(*hud); }
};

int run(int argc, char** argv) {
    xx::LogInit();
    auto cleanup = xx::MakeScopeGuard(xx::LogShutdown);
    Game game;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg == "--seconds" && i + 1 < argc)
            game.seconds = std::strtod(argv[++i], nullptr);
        else if (arg == "--capture" && i + 1 < argc)
            game.capturePath = std::u8string_view(reinterpret_cast<char8_t const*>(argv[++i]));
        else if (arg == "--debug-layer")
            game.outputConfig.debugLayer = true;
    }
    if (!game.capturePath.empty() && game.seconds <= 0) game.seconds = 5;
    auto result = game.Run();
    if (!game.startupError.empty()) std::fprintf(stderr, "%s\n", game.startupError.c_str());
    return game.captureFailed ? 2 : result;
}
} // namespace
} // namespace cake

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) try {
    auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto cleanup = xx::MakeScopeGuard([&] {
        if (SUCCEEDED(hr)) CoUninitialize();
    });
    return xx::WinMainUtf8(cake::run);
} catch (std::exception const& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
} catch (std::string const& e) {
    std::fprintf(stderr, "%s\n", e.c_str());
    return 1;
}
