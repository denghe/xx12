#include "game.h"
#include "xx_console.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <iterator>

namespace cake {

void Game::InstallInputHook() {
    wnd->SetNativeMessageHook(
        [this](void* handle, UINT msg, WPARAM wp, LPARAM lp) { return HandleMessage(HWND(handle), msg, wp, lp); });
}

void Game::OnFocus(bool active) {
    if (!active && simulation) CancelInput();
}

void Game::OnMouseWheel(double, double dy) {
    if (ready && !console->visible) simulation->SetZoom(simulation->camera.target.zoom * exp(dy * .12));
}

void Game::CancelInput() {
    touchPoints.clear();
    pinchDistance = 0;
    simulation->CancelInput();
    hud->pressed = hud->hot = Button::None;
}

void Game::ActivateButton(Button b) {
    switch (b) {
    case Button::Reset:
        CancelInput();
        simulation->Reset();
        break;
    case Button::Expand:
        toggleFullscreen = true;
        break;
    case Button::Shake:
        simulation->SetMode(Mode::Shake);
        if (!simulation->IsBusy()) simulation->TriggerPrimaryAction();
        break;
    case Button::Scoop:
        simulation->SetMode(Mode::Scoop);
        break;
    case Button::Orbit:
        simulation->SetMode(Mode::Orbit);
        break;
    default:
        break;
    }
}

void Game::HandleKey(UINT k, bool repeat) {
    hud->Reveal();
    if (repeat && (k < VK_LEFT || k > VK_DOWN)) return;
    if (k == VK_TAB) {
        if (GetKeyState(VK_CONTROL) < 0) return;
        hud->CycleFocus(GetKeyState(VK_SHIFT) < 0);
        return;
    }
    if ((k == VK_RETURN || k == VK_SPACE) && hud->focus != Button::None) {
        ActivateButton(hud->focus);
        return;
    }
    switch (k) {
    case '1':
        simulation->SetMode(Mode::Shake);
        break;
    case '2':
        simulation->SetMode(Mode::Scoop);
        break;
    case '3':
        simulation->SetMode(Mode::Orbit);
        break;
    case 'R':
        ActivateButton(Button::Reset);
        break;
    case 'F':
        ActivateButton(Button::Expand);
        break;
    case VK_ESCAPE:
        hud->focus = Button::None;
        if (isFullScreen)
            toggleFullscreen = true;
        else {
            simulation->DismissBite();
            simulation->SetMode(Mode::Shake);
        }
        break;
    case VK_SPACE:
        simulation->TriggerPrimaryAction();
        break;
    case VK_LEFT:
        simulation->RotateCamera(1, 0);
        break;
    case VK_RIGHT:
        simulation->RotateCamera(-1, 0);
        break;
    case VK_UP:
        simulation->RotateCamera(0, 1);
        break;
    case VK_DOWN:
        simulation->RotateCamera(0, -1);
        break;
    }
}

void Game::HandlePointer(UINT msg, float x, float y, bool orbit) {
    hud->Reveal();
    auto b = hud->Hit(x, y);
    if (msg == WM_MOUSEMOVE) {
        hud->hot = b;
        if (b == Button::None || simulation->IsDragging())
            simulation->PointerMove(x, y);
        else
            simulation->PointerLeave();
    } else if (msg == WM_LBUTTONDOWN) {
        hud->focus = Button::None;
        hud->pressed = b;
        if (b == Button::None) simulation->PointerDown(x, y, orbit);
    } else {
        if (hud->pressed != Button::None) {
            if (b == hud->pressed) ActivateButton(b);
        } else
            simulation->PointerUp(x, y);
        hud->pressed = Button::None;
    }
}

void Game::HandleTouch(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    UINT id = GET_POINTERID_WPARAM(wp);
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd, &pt);
    float x = float(pt.x), y = float(pt.y);
    if (msg != WM_POINTERDOWN && !touchPoints.contains(id)) return;
    if (IS_POINTER_CANCELED_WPARAM(wp)) {
        CancelInput();
        return;
    }
    if (msg == WM_POINTERUP) {
        if (touchPoints.size() == 1 && pinchDistance == 0) HandlePointer(WM_LBUTTONUP, x, y);
        touchPoints.erase(id);
        if (touchPoints.empty()) {
            pinchDistance = 0;
            hud->hot = Button::None;
        }
        return;
    }
    touchPoints[id] = {x, y};
    if (touchPoints.size() >= 2) {
        auto first = touchPoints.begin();
        auto [x0, y0] = first->second;
        auto [x1, y1] = std::next(first)->second;
        auto distance = std::max(1., std::hypot(x1 - x0, y1 - y0));
        if (!pinchDistance) {
            simulation->CancelInput();
            hud->pressed = Button::None;
            pinchDistance = distance;
            pinchStartZoom = simulation->camera.target.zoom;
        }
        simulation->SetZoom(pinchStartZoom * distance / pinchDistance);
        hud->Reveal();
    } else if (!pinchDistance)
        HandlePointer(msg == WM_POINTERDOWN ? WM_LBUTTONDOWN : WM_MOUSEMOVE, x, y);
}

LRESULT Game::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!ready || console->visible) return 0;
    float x = float(GET_X_LPARAM(lp)), y = float(GET_Y_LPARAM(lp));
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == VK_TAB && GetKeyState(VK_CONTROL) < 0)
            CancelInput();
        else
            HandleKey(UINT(wp), bool(lp & (1LL << 30)));
        break;
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INPUT_TYPE type;
        if (GetPointerType(GET_POINTERID_WPARAM(wp), &type) && (type == PT_TOUCH || type == PT_PEN)) {
            HandleTouch(hwnd, msg, wp, lp);
            return 1;
        }
        break;
    }
    case WM_POINTERCAPTURECHANGED:
        if (touchPoints.contains(GET_POINTERID_WPARAM(wp))) CancelInput();
        break;
    case WM_MOUSEMOVE:
        if (!trackingMouse) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd};
            trackingMouse = TrackMouseEvent(&track) != FALSE;
        }
        if (touchPoints.empty()) HandlePointer(msg, x, y);
        break;
    case WM_MOUSELEAVE:
        trackingMouse = false;
        hud->hot = Button::None;
        simulation->PointerLeave();
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONDBLCLK:
        if (touchPoints.empty())
            HandlePointer(WM_LBUTTONDOWN, x, y, (wp & (MK_RBUTTON | MK_MBUTTON | MK_SHIFT)) != 0);
        break;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        if (touchPoints.empty()) HandlePointer(WM_LBUTTONUP, x, y);
        break;
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
        if (simulation->IsDragging() || hud->pressed != Button::None) CancelInput();
        break;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            UpdateCursor();
            return TRUE;
        }
        break;
    }
    return 0;
}

void Game::UpdateCursor() {
    auto shape = IDC_HAND;
    if (hud->hot == Button::None) {
        if (simulation->cursor == Cursor::Cross)
            shape = IDC_CROSS;
        else if (simulation->cursor == Cursor::Grab && simulation->IsDragging())
            shape = IDC_SIZEALL;
    }
    SetCursor(hud->Hidden() ? nullptr : LoadCursorW(nullptr, shape));
}

} // namespace cake
