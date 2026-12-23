#pragma once
#include "game.h"
#include "xx_input_codes.h"
#include <cmath>

namespace tank {
struct Pads {
    struct Slot {
        int id{-1};
        bool up{}, down{}, confirm{}, back{};
    } slots[2];
    Button selection{Button::Single};
    bool navigating{}, menuReady{};
    bool usingPad{};

    // Bind by device ID: unplugging 1P must not move 2P into the vacant slot.
    Button read(auto const& joys, Game const& game, Input& input) {
        for (auto& slot : slots) {
            bool present = false;
            for (auto const& j : joys) if (j.jid == slot.id) present = true;
            if (!present) slot = {};
        }
        for (auto const& j : joys) {
            if (j.jid == slots[0].id || j.jid == slots[1].id) continue;
            for (auto& slot : slots) if (slot.id < 0) { slot.id = j.jid; break; }
        }

        Button action{};
        bool ready = game.scene == Scene::Menu && game.frame == 10 && (slots[0].id >= 0 || slots[1].id >= 0);
        if (!ready) {
            navigating = false;
            selection = Button::Single;
        } else if (!menuReady) navigating = true;
        menuReady = ready;
        for (auto const& j : joys) {
            int i = j.jid == slots[0].id ? 0 : 1;
            auto& slot = slots[i];
            if (slot.id != j.jid) continue;
            auto const& b = j.btns;
            bool up = b[GLFW_GAMEPAD_BUTTON_DPAD_UP], down = b[GLFW_GAMEPAD_BUTTON_DPAD_DOWN];
            bool left = b[GLFW_GAMEPAD_BUTTON_DPAD_LEFT], right = b[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT];
            if (!(up || down || left || right)) {
                float x = j.axes[GLFW_GAMEPAD_AXIS_LEFT_X], y = j.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
                if (std::abs(x) > std::abs(y)) { left = x < -.35f; right = x > .35f; }
                else { up = y < -.35f; down = y > .35f; }
            } else if (up || down) left = right = false;

            bool start = b[GLFW_GAMEPAD_BUTTON_START];
            if (up || down || left || right || start || b[GLFW_GAMEPAD_BUTTON_A] || b[GLFW_GAMEPAD_BUTTON_X]) usingPad = true;
            bool confirm = b[GLFW_GAMEPAD_BUTTON_A] || start;
            bool back = b[GLFW_GAMEPAD_BUTTON_B];
            bool accept = confirm && !slot.confirm;
            if (menuReady) {
                int delta = int(down && !slot.down) - int(up && !slot.up);
                if (delta || accept) navigating = true;
                selection = Button(int(Button::Single) + (int(selection)-int(Button::Single)+delta+3)%3);
                if (accept) action = selection;
            } else if (game.scene == Scene::Instructions && (accept || (back && !slot.back))) {
                action = Button::Back;
            } else if (accept && (game.scene == Scene::Logo || (game.scene == Scene::End && game.frame == 60))) {
                action = Button::Skip;
            }
            slot = {j.jid,up,down,confirm,back};

            // Either pad can play solo. In co-op each pad controls only its own tank.
            auto& p = input.p[game.players == 1 ? 0 : i];
            p.up |= up; p.down |= down; p.left |= left; p.right |= right;
            p.fire |= b[GLFW_GAMEPAD_BUTTON_A] || b[GLFW_GAMEPAD_BUTTON_X];
            p.store |= bool(b[GLFW_GAMEPAD_BUTTON_LEFT_BUMPER]);
            input.borrow |= bool(b[GLFW_GAMEPAD_BUTTON_Y]);
            input.pause |= start;
        }
        return action;
    }
};
}
