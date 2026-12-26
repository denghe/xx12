#include "scene_play.h"

namespace snake {
namespace {
constexpr int keys[]{GLFW_KEY_RIGHT,GLFW_KEY_DOWN,GLFW_KEY_LEFT,GLFW_KEY_UP};
constexpr int letters[]{GLFW_KEY_D,GLFW_KEY_S,GLFW_KEY_A,GLFW_KEY_W};
Direction KeyDirection(int key) {
    for (int d = 0; d < 4; ++d) if (key == keys[d] || key == letters[d]) return Direction(d);
    return None;
}
bool IsUndo(int key) { return key == GLFW_KEY_Q || key == GLFW_KEY_E || key == GLFW_KEY_BACKSPACE; }
} // namespace

void ScenePlay::Init(uint32_t seed) {
    sim.board.Init(seed,1,0);
    view.Init();
    OnResize(false);
}

void ScenePlay::OnResize(bool) { view.Layout(game); }
void ScenePlay::Draw() { view.Draw(); }

void ScenePlay::OnFocus(bool active) {
    padReady = false;
    mouseKey = 0;
    rewindTime = 0;
    repeated = false;
    if (!active && (sim.mode == Mode::Playing || sim.mode == Mode::Frozen)) sim.Menu();
}

void ScenePlay::MouseDown() {
    mouseKey = view.Hit(game.mousePos);
    if (mouseKey) game.presses.push_back(mouseKey);
}

void ScenePlay::ReadPad() {
    auto& btn = game.joy.btns;
    bool menu = btn[GLFW_GAMEPAD_BUTTON_B] || btn[GLFW_GAMEPAD_BUTTON_START];
    bool a = btn[GLFW_GAMEPAD_BUTTON_A], freeze = btn[GLFW_GAMEPAD_BUTTON_X], back = btn[GLFW_GAMEPAD_BUTTON_BACK];
    bool fullscreen = btn[GLFW_GAMEPAD_BUTTON_Y];
    constexpr int arrows[]{GLFW_GAMEPAD_BUTTON_DPAD_RIGHT, GLFW_GAMEPAD_BUTTON_DPAD_DOWN,
                           GLFW_GAMEPAD_BUTTON_DPAD_LEFT, GLFW_GAMEPAD_BUTTON_DPAD_UP};
    unsigned mask{};
    for (int d = 0; d < 4; ++d) if (btn[arrows[d]]) mask |= 1u << d;
    Direction dir = None;
    if (mask) {
        // When rolling across a diagonal, prefer the newly pressed direction.
        unsigned pressed = mask & ~padMask;
        if (!pressed && (mask & (1u << padDir))) dir = padDir;
        else dir = Direction(std::countr_zero(pressed ? pressed : mask));
    } else {
        auto x = game.joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X], y = game.joy.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        float strength[]{x,y,-x,-y};
        auto best = std::max_element(strength,strength+4);
        if (padDir != None && strength[padDir] >= .35f && *best < strength[padDir] + .14f) dir = padDir;
        else if (*best >= .55f) dir = Direction(best-strength);
    }
    padMask = mask;
    if (!padReady || !game.joys.len) {
        padReady = game.joys.len && !a && !menu && !freeze && !back && !fullscreen && dir == None;
        padDir = None;
        padMenu = padA = padFreeze = padBack = padY = padUndo = false;
        return;
    }
    auto push = [&](int key) { hud.pad = true; game.presses.push_back(key); };
    bool play = sim.mode == Mode::Playing || sim.mode == Mode::Frozen || sim.mode == Mode::Paused;
    if (menu && !padMenu) push(play ? GLFW_KEY_ESCAPE : GLFW_KEY_SPACE);
    if (freeze && !padFreeze && sim.mode != Mode::Paused && play) push(GLFW_KEY_SPACE);
    padUndo = a && (padUndo || (!padA && sim.mode != Mode::Paused));
    if (a && !padA) push(padUndo ? GLFW_KEY_Q : GLFW_KEY_ENTER);
    if (back && !padBack) push(GLFW_KEY_P);
    if (fullscreen && !padY) push(GLFW_KEY_F);
    if (dir != None && dir != padDir) push(keys[dir]);
    padMenu = menu;
    padFreeze = freeze;
    padA = a;
    padBack = back;
    padY = fullscreen;
    padDir = dir;
}

Direction ScenePlay::Held() const {
    auto held = [&](int d) { return game.keyboard[keys[d]] || game.keyboard[letters[d]] ||
                                   mouseKey == letters[d] || padDir == d; };
    if (lastKey != None && held(lastKey)) return lastKey;
    for (int d = 0; d < 4; ++d) if (held(d)) return Direction(d);
    return None;
}

void ScenePlay::Move(int ms, Direction dir, bool press) {
    auto& b = sim.board;
    auto result = press ? sim.Press(dir) : sim.Update(ms,dir);
    if (result == Step::Idle) return;
    stepped = true;
    if (result == Step::Blocked) return game.Play(Block,b.head);
    if (result == Step::Lost) return game.Play(Lost,b.head);
    auto& events = sim.events;
    if (events.ripened >= 0) game.Play(Ripen,events.ripened);
    if (!events.ate) game.Play(events.turned ? Turn : Tick,b.head);
    else {
        constexpr Cue eat[]{EatWhite,EatGreen,EatBlue,EatPurple,EatOrange,EatRed};
        view.Pickup(b.head,events.meal);
        game.Play(eat[events.meal],b.head);
        if (events.shed) game.Play(Shed,b.head);
        if (events.bonus || sim.mode == Mode::Cleared) game.Play(Bonus,b.head);
    }
}

void ScenePlay::RewindOne(bool repeat) {
    if (!sim.Undo()) return;
    view.ClearEffects();
    game.Play(repeat ? Repeat : Rewind);
    stepped = true;
}

void ScenePlay::ToggleFullscreen() {
    if (game.isFullScreen) game.SetWindowMode();
    else game.SetBorderlessMode();
}

void ScenePlay::MenuInput(int key) {
    auto dir = KeyDirection(key);
    bool enter = key == GLFW_KEY_SPACE || key == GLFW_KEY_ENTER;
    if (hud.confirm >= 0) {
        if (dir != None) hud.accept = dir == Right || dir == Down;
        if (key == GLFW_KEY_TAB) hud.accept = !hud.accept;
        if (key == GLFW_KEY_ESCAPE || key == Cancel) hud.confirm = -1;
        if (enter || key == Confirm) {
            if (hud.accept || key == Confirm) {
                if (hud.confirm == Exit) game.running = false;
                else { sim.Reset(); view.ClearEffects(); game.Play(Reset); }
            }
            hud.confirm = -1;
        }
        return;
    }
    if (key == GLFW_KEY_ESCAPE) { sim.Menu(); return; }
    if (dir == Up || dir == Down) hud.selected = (hud.selected + ItemCount + (dir == Down ? 1 : -1)) % ItemCount;
    if (key == Slower || key == Faster || (hud.selected == Speed && (dir == Left || dir == Right))) {
        sim.speed = std::clamp(sim.speed + (key == Slower || dir == Left ? -10 : 10),10,200);
        return;
    }
    if (key >= MenuFirst && key < MenuFirst + ItemCount) hud.selected = key - MenuFirst;
    else if (!enter) return;
    switch (hud.selected) {
    case Continue: sim.Menu(); break;
    case Safety: sim.ToggleSafety(); break;
    case Speed: sim.speed = 100; break;
    case Sound: game.SetMute(!game.mute); break;
    case Fullscreen: ToggleFullscreen(); break;
    case Restart: case Exit: hud.confirm = hud.selected; hud.accept = false; break;
    }
}

void ScenePlay::Handle(int key) {
    if (key == GLFW_KEY_P) { game.captureRequested = true; return; }
    if (key == GLFW_KEY_F) return ToggleFullscreen();
    if (sim.mode == Mode::Paused) return MenuInput(key);
    if (key == GLFW_KEY_M) return game.SetMute(!game.mute);
    if (key == GLFW_KEY_TAB) return sim.ToggleSafety();
    if (key == GLFW_KEY_ESCAPE) {
        sim.Menu();
        if (sim.mode == Mode::Paused) { hud.selected = Continue; game.Play(Pause); }
    } else if (key == GLFW_KEY_SPACE || key == GLFW_KEY_ENTER) {
        auto mode = sim.mode;
        if (mode == Mode::Lost || mode == Mode::Cleared) view.ClearEffects();
        sim.Space();
        game.Play(mode == Mode::Playing ? Pause : mode == Mode::Frozen ? Resume : Start);
    } else if (auto dir = KeyDirection(key); dir != None) {
        lastKey = dir;
        Move(0,dir,true);
    }
}

void ScenePlay::Update() {
    fraction += std::clamp(double(game.delta)*1000.,0.,double(maxFrameMs));
    int ms = int(fraction);
    fraction -= ms;
    stepped = false;
    if (!game.mouse[GLFW_MOUSE_BUTTON_LEFT]) mouseKey = 0;
    hud.hover = game.mouseInWindow ? view.Hit(game.mousePos) : 0;
    if (hud.hover) game.uiCursor = game.uiCursor_hand;
    if (hud.hover != lastHover && hud.hover >= MenuFirst && hud.hover < MenuFirst + ItemCount)
        hud.selected = hud.hover - MenuFirst;
    lastHover = hud.hover;
    if (!game.presses.empty() || !game.joys.len) hud.pad = false;
    if (game.focused && !game.GameInputBlocked()) {
        ReadPad();
        // Rewind owns the frame, including a tap released before Update.
        bool tap = hud.confirm < 0 && std::any_of(game.presses.begin(),game.presses.end(),IsUndo);
        bool held = hud.confirm < 0 && (game.keyboard[GLFW_KEY_Q] || game.keyboard[GLFW_KEY_E] ||
            game.keyboard[GLFW_KEY_BACKSPACE] || IsUndo(mouseKey) || padUndo);
        if (tap) {
            rewindTime = 0;
            repeated = false;
            RewindOne(false);
        } else if (held) {
            rewindTime += ms * (repeated ? sim.speed : std::min(sim.speed,100));
            if (rewindTime >= periodUnits) {
                rewindTime -= periodUnits;
                repeated = true;
                RewindOne(true);
            }
        } else {
            repeated = false;
            rewindTime = 0;
            for (int key : game.presses) Handle(key);
            if (!stepped) Move(ms,Held(),false);
        }
    }
    view.Prepare(game,sim,hud,ms);
}

} // namespace snake
