#include "game.h"
#include <cmath>

namespace cake {

void Game::ActivateButton(Button button) {
    switch (button) {
    case Button::Reset:
        OnMouseCancel();
        simulation->Reset();
        ready = false;
        break;
    case Button::Expand:
        toggleFullscreen = true;
        break;
    case Button::Shake:
        simulation->SetMode(Mode::Shake);
        if (!simulation->IsBusy()) {
            simulation->TriggerPrimaryAction();
        }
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

void Game::OnKeyDown(int key, int mods, bool repeat) {
    if (!ready) return;
    hud->Reveal();
    switch (key) {
    case GLFW_KEY_LEFT:
    case GLFW_KEY_RIGHT:
        simulation->RotateCamera(key == GLFW_KEY_LEFT ? 1 : -1, 0);
        return;
    case GLFW_KEY_UP:
    case GLFW_KEY_DOWN:
        simulation->RotateCamera(0, key == GLFW_KEY_UP ? 1 : -1);
        return;
    }
    if (repeat) return;

    switch (key) {
    case 'C':
        if (!simulation->IsBusy()) {
            simulation->SetMode(Mode::Scoop);
            simulation->TriggerPrimaryAction();
        }
        break;
    case GLFW_KEY_TAB:
        if (!(mods & GLFW_MOD_CONTROL)) {
            hud->CycleFocus((mods & GLFW_MOD_SHIFT) != 0);
        }
        break;
    case GLFW_KEY_ENTER:
    case GLFW_KEY_SPACE:
        if (hud->focus != Button::None) {
            ActivateButton(hud->focus);
        } else if (key == GLFW_KEY_SPACE) {
            simulation->TriggerPrimaryAction();
        }
        break;
    case GLFW_KEY_1:
        simulation->SetMode(Mode::Shake);
        break;
    case GLFW_KEY_2:
        simulation->SetMode(Mode::Scoop);
        break;
    case GLFW_KEY_3:
        simulation->SetMode(Mode::Orbit);
        break;
    case GLFW_KEY_R:
        ActivateButton(Button::Reset);
        break;
    case GLFW_KEY_F:
        ActivateButton(Button::Expand);
        break;
    case GLFW_KEY_ESCAPE:
        hud->focus = Button::None;
        if (isFullScreen) {
            toggleFullscreen = true;
        } else {
            simulation->DismissBite();
            simulation->SetMode(Mode::Shake);
        }
        break;
    }
}

void Game::OnMouseMove() {
    if (!ready) return;
    hud->Reveal();
    hud->hot = hud->Hit(mousePos.x, mousePos.y);
    if (simulation->IsDragging() || (mouseInWindow && hud->hot == Button::None)) {
        simulation->PointerMove(mousePos.x, mousePos.y);
    } else {
        simulation->PointerLeave();
    }
}

void Game::OnMouseDown(int button, int mods) {
    if (!ready || dragButton != -1 || button > GLFW_MOUSE_BUTTON_MIDDLE) return;
    dragButton = button;
    hud->Reveal();
    hud->focus = Button::None;
    hud->pressed = hud->hot = hud->Hit(mousePos.x, mousePos.y);
    if (hud->pressed == Button::None) {
        bool orbit = button != GLFW_MOUSE_BUTTON_LEFT || (mods & GLFW_MOD_SHIFT);
        simulation->PointerDown(mousePos.x, mousePos.y, orbit ? PointerAction::Orbit : PointerAction::Primary);
    }
}

void Game::OnMouseUp(int button) {
    if (button != dragButton) return;
    dragButton = -1;
    hud->Reveal();
    if (hud->pressed == Button::None) {
        simulation->PointerUp(mousePos.x, mousePos.y);
    } else if (hud->Hit(mousePos.x, mousePos.y) == hud->pressed) {
        ActivateButton(hud->pressed);
    }
    hud->pressed = Button::None;
}

void Game::OnMouseLeave() {
    if (!ready) return;
    hud->hot = Button::None;
    simulation->PointerLeave();
}

void Game::OnMouseCancel() {
    if (!ready) return;
    dragButton = -1;
    hud->pressed = hud->hot = Button::None;
    simulation->CancelInput();
}

void Game::OnFocus(bool active) {
    if (!active) OnMouseCancel();
}

void Game::OnMouseWheel(double, double dy) {
    if (!ready || GameInputBlocked()) return;
    hud->Reveal();
    simulation->SetZoom(simulation->camera.target.zoom * std::exp(float(dy) * 0.12f));
}

void Game::UpdateCursor() {
    bool blocked = GameInputBlocked();
    uiCursorVisible = blocked || !hud->Hidden();
    if (!ready || !uiCursorVisible || blocked) return;

    auto const& sim = *simulation;
    bool aiming = sim.mode == Mode::Scoop && (!sim.IsDragging() || sim.IsDraggingSpoon());
    if (aiming && sim.hoverTarget == HoverTarget::Pudding) {
        uiCursor = uiCursor_crosshair;
    } else if (sim.IsDragging()) {
        uiCursor = uiCursor_move;
    } else if (hud->hot != Button::None || sim.hoverTarget == HoverTarget::Spoon) {
        uiCursor = uiCursor_hand;
    }
}

} // namespace cake
