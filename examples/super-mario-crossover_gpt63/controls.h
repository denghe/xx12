#pragma once
#include "game.h"
#include "xx_bmtext.h"
#include "xx_input.h"

namespace smc {
struct Controls {
    using Keyboard = std::array<xx::BtnState, GLFW_KEY_LAST + 1>;
    bool gamepad{};
    Input read(Screen screen, Keyboard const& keyboard, bool click, xx::JoyState const* pad, bool focused);
private:
    bool connected{}, waitForRelease{};
};

struct ControlBar {
    void update(Screen screen, bool gamepad, xx::Shared<xx::BMFont> const& font, xx::XY window, float scale);
    void draw(xx::Shader_Quad& q) const;
private:
    struct Hint {
        xx::BMText key, action;
        xx::XY size;
        xx::RGBA8 color;
        float radius{};
    };
    std::array<Hint,5> hints;
    int count{};
    xx::XY windowSize{}, center{}, size{};
    Screen page{};
    bool pad{};
};
}
