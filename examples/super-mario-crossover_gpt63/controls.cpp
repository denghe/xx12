#include "controls.h"

namespace smc {
Input Controls::read(Screen screen, Keyboard const& keyboard, bool click, xx::JoyState const* pad, bool focused) {
    auto key = [&](int code) { return bool(keyboard[code]); };
    bool begin = screen==Screen::Title && (click || key(GLFW_KEY_X) || key(GLFW_KEY_S) || key(GLFW_KEY_P));
    Input keys{key(GLFW_KEY_LEFT),key(GLFW_KEY_RIGHT),key(GLFW_KEY_UP),key(GLFW_KEY_DOWN),
        key(GLFW_KEY_Z) || key(GLFW_KEY_SPACE),key(GLFW_KEY_X),key(GLFW_KEY_S),
        key(GLFW_KEY_ENTER) || begin,key(GLFW_KEY_P),key(GLFW_KEY_ESCAPE),key(GLFW_KEY_M)};
    if (!pad) {
        connected = gamepad = waitForRelease = false;
        return keys;
    }
    if (!connected) connected = gamepad = true;

    auto const& b = pad->btns;
    float x = pad->axes[GLFW_GAMEPAD_AXIS_LEFT_X], y = pad->axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
    constexpr float threshold = .45f;
    Input p{
        .left = b[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] || x < -threshold,
        .right = b[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] || x > threshold,
        .up = b[GLFW_GAMEPAD_BUTTON_DPAD_UP] || y < -threshold,
        .down = b[GLFW_GAMEPAD_BUTTON_DPAD_DOWN] || y > threshold,
        .jump = b[GLFW_GAMEPAD_BUTTON_A],
        .attack = b[GLFW_GAMEPAD_BUTTON_X],
        .special = b[GLFW_GAMEPAD_BUTTON_Y],
        .enter = b[GLFW_GAMEPAD_BUTTON_START],
        .back = b[GLFW_GAMEPAD_BUTTON_B],
        .mute = b[GLFW_GAMEPAD_BUTTON_BACK]
    };
    // XInput keeps reporting held buttons while another window has focus.
    if (!focused || waitForRelease) {
        waitForRelease = p != Input{};
        p = {};
    }
    if (p != Input{}) gamepad = true;
    else if (keys != Input{}) gamepad = false;

    // Start and A use the existing confirm edges. B must never quit from the title.
    return {keys.left || p.left, keys.right || p.right, keys.up || p.up, keys.down || p.down,
        keys.jump || p.jump, keys.attack || p.attack, keys.special || p.special,
        keys.enter || p.enter, keys.pause, keys.back || (p.back && screen!=Screen::Title),
        keys.mute || p.mute};
}

void ControlBar::update(Screen screen, bool gamepad, xx::Shared<xx::BMFont> const& font, xx::XY window, float scale) {
    if (windowSize==window && page==screen && pad==gamepad) return;
    windowSize = window;
    page = screen;
    pad = gamepad;
    count = 0;
    using namespace xx::literals;
    constexpr auto neutral = 0xdbe8fa_rgb, green = 0x83ed98_rgb, blue = 0x77caff_rgb;
    constexpr auto yellow = 0xffd361_rgb, red = 0xff9086_rgb, ink = 0x10182c_rgb;
    constexpr float gap = 34, inset = 9, barHeight = 32;
    size = xx::XY{width,barHeight}*scale;
    center = window*.5f + xx::XY{0,(height-barHeight)*.5f}*scale;
    float total = 0;
    auto add = [&](std::u32string_view key, std::u32string_view label, xx::RGBA8 color) {
        auto& h = hints[count++];
        h.color = color;
        h.key.SetEx(font,key,{},16*scale,ink);
        h.action.SetEx(font,label,{},17*scale);
        bool round = pad && key.size()==1;
        h.radius = (round ? 12 : 3)*scale;
        h.size = {round ? 24*scale : std::max(28*scale,h.key.size.x+16*scale),24*scale};
        total += h.size.x + (inset+gap)*scale + h.action.size.x;
    };
    auto direction = pad ? U"十字键 / 左摇杆" : U"方向键";
    if (page==Screen::Select || page==Screen::Paused) {
        add(direction,page==Screen::Select ? U"选择角色" : U"选择",neutral);
        add(pad ? U"A" : U"Enter",U"确认",green);
        add(pad ? U"B" : U"Esc",U"返回标题",red);
        if (page==Screen::Paused) add(pad ? U"Back" : U"M",U"声音",yellow);
    } else {
        add(direction,U"移动",neutral);
        add(pad ? U"A" : U"Z / 空格",U"跳跃",green);
        add(U"X",U"攻击",blue);
        add(pad ? U"Y" : U"S",U"技能",yellow);
        if (page==Screen::Title) add(pad ? U"Start" : U"Enter",U"开始",neutral);
        else if (page==Screen::Over || page==Screen::Ending) add(pad ? U"Start" : U"Enter",U"返回标题",neutral);
        else if (page==Screen::Playing) add(pad ? U"Start" : U"P",U"暂停",neutral);
        else add(pad ? U"Start" : U"Enter",U"继续",neutral);
    }
    float x = center.x - (total-gap*scale)*.5f;
    for (int i=0; i<count; ++i) {
        auto& h = hints[i];
        h.key.pos = {x+h.size.x*.5f,center.y};
        h.key.SyncDraw();
        x += h.size.x + inset*scale;
        h.action.pos = {x+h.action.size.x*.5f,center.y};
        h.action.SyncDraw();
        x += h.action.size.x + gap*scale;
    }
}

void ControlBar::draw(xx::Shader_Quad& q) const {
    using namespace xx::literals;
    if (!count) return;
    q.DrawRoundRect(center,size,0,0x0c1326ef_rgba);
    for (int i=0; i<count; ++i) {
        auto const& h = hints[i];
        q.DrawRoundRect(h.key.pos,h.size,h.radius,h.color);
        h.key.DrawCached();
        h.action.DrawCached();
    }
}
}
