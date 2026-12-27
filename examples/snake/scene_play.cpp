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
struct Preference { wchar_t const* section; wchar_t const* key; };
constexpr Preference options[]{ {L"Display",L"ScenePercent"}, {L"Game",L"SpeedPercent"},
                                {L"Audio",L"VolumePercent"}, {L"Audio",L"MusicPercent"}, {L"Audio",L"Muted"} };
} // namespace

void ScenePlay::Init(uint32_t seed) {
    sim.board.Init(seed,1,0);
    VisualSettings visual;
    if (game.capturePath.empty() || game.resumeCapture) {
        auto path = game.settings.empty() ? std::filesystem::path{} : game.settings.parent_path()/L"snake"/L"progress.mdb";
        progress.Open(path,sim,game.original/L"progress.mdb",game.resumeCapture);
        hud.saveFailed = progress.Failed();
    }
    if (!game.settings.empty()) {
        auto display = [&](wchar_t const* key, int& setting, int maximum = 200) {
            int value = int(GetPrivateProfileIntW(L"Display",key,setting,game.settings.c_str()));
            if (value >= 0 && value <= maximum) setting = value;
        };
        display(L"PrismSpeedPercent",visual.flow,400);
        display(L"AppleGlowPercent",visual.radius);
        display(L"AppleGlowBrightnessPercent",visual.power);
        display(L"SnakeGlowPercent",visual.aura);
        for (int i = 0; i < int(std::size(options)); ++i) {
            auto [section,key] = options[i];
            auto range = i == 4 ? Slider{0,0,1} : sliders[i];
            int value = int(GetPrivateProfileIntW(section,key,range.initial,game.settings.c_str()));
            preferences[i] = range.Clamp(value) == value ? value : range.initial;
            if (i < 4) SliderValue(Brightness+i) = preferences[i];
        }
        game.SetAudioVolume(hud.effects*.01f);
        game.SetMusicVolume(hud.music*.01f);
        game.SetMute(preferences.back() != 0);
    }
    if (game.shedSteps >= 0) {
        // Reproduce the original GPU smoke test's first shed and decay route.
        auto& b = sim.board;
        b.Init(42,1,14);
        for (auto& c : b.cells) if (c.kind != Kind::Tree) c = {};
        b.head = At(24,8);
        b.length = 9;
        b.whites = 14;
        for (int i = 0; i < b.length; ++i) b.cells[b.head-i] = Cell::Body(b.length-i);
        b.cells[b.head+1] = Cell::Apple();
        sim.ToggleSafety();
        sim.Press(Right);
        for (auto& c : b.cells) if (c.kind == Kind::Apple) c = {};
        for (int i = 0; i < 6; ++i) b.cells[i] = Cell::Apple();
        for (int i = 0; i < game.shedSteps; ++i) sim.Press(i < 7 ? Right : i < 11 ? Down : Left);
        sim.ToggleSafety();
        sim.Space();
    }
    view.Init(game.capturePath.empty() ? seed : 8317u,visual);
    OnResize(false);
}

void ScenePlay::OnResize(bool) { view.Layout(game); }
void ScenePlay::Draw() { view.Draw(); }

void ScenePlay::Save() {
    if (!game.capturePath.empty()) return;
    progress.Save(sim);
    hud.saveFailed = progress.Failed();
    if (game.settings.empty()) return;
    std::array values{hud.brightness,sim.speed,hud.effects,hud.music,int(game.mute)};
    for (size_t i = 0; i < values.size(); ++i) {
        if (values[i] == preferences[i]) continue;
        auto [section,key] = options[i];
        if (!WritePrivateProfileStringW(section,key,std::to_wstring(values[i]).c_str(),game.settings.c_str()))
            std::fprintf(stderr,"Cannot save Snake setting %ls\n",key);
        preferences[i] = values[i];
    }
}

void ScenePlay::OnFocus(bool active) {
    padReady = false;
    mouseKey = 0;
    rewindTime = 0;
    repeated = false;
    menuDir = None;
    hud.confirm = -1;
    if (!active && (sim.mode == Mode::Playing || sim.mode == Mode::Frozen)) {
        hud.selected = Restart;
        hud.focus = false;
        sim.Menu();
    }
    if (!active) Save();
}

void ScenePlay::MouseDown() {
    mouseKey = view.Hit(game.mousePos);
    if (IsSlider(mouseKey-MenuFirst)) {
        hud.pad = hud.focus = false;
        hud.selected = mouseKey-MenuFirst;
        DragSlider(hud.selected,true);
    } else if (mouseKey) game.presses.push_back(mouseKey);
}

void ScenePlay::ReadPad() {
    auto& btn = game.joy.btns;
    bool menu = btn[GLFW_GAMEPAD_BUTTON_B] || btn[GLFW_GAMEPAD_BUTTON_START];
    bool a = btn[GLFW_GAMEPAD_BUTTON_A], freeze = btn[GLFW_GAMEPAD_BUTTON_X], back = btn[GLFW_GAMEPAD_BUTTON_BACK];
    bool fullscreen = btn[GLFW_GAMEPAD_BUTTON_Y];
    bool lb = btn[GLFW_GAMEPAD_BUTTON_LEFT_BUMPER], rb = btn[GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER];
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
        padMenu = padA = padFreeze = padBack = padY = padUndo = padLB = padRB = false;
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
    if (sim.mode == Mode::Paused && hud.confirm < 0 && lb != rb && ((lb && !padLB) || (rb && !padRB))) {
        hud.pad = hud.focus = true;
        menuDir = None;
        hud.selected = hud.selected % Fullscreen + (rb ? Fullscreen : 0);
    }
    padLB = lb;
    padRB = rb;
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
    if (result == Step::Moved) progress.Save(sim);
    stepped = true;
    if (result == Step::Blocked) return game.Play(Block,b.head);
    if (result == Step::Lost) return game.Play(Lost,b.head);
    auto& events = sim.events;
    if (events.ripened >= 0) game.Play(Ripen,events.ripened);
    if (!events.ate) game.Play(events.turned ? Turn : Tick,b.head);
    else {
        constexpr Cue eat[]{EatWhite,EatGreen,EatBlue,EatPurple,EatOrange,EatRed};
        view.Pickup(b.head,events.meal,events.shed);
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

int& ScenePlay::SliderValue(int item) {
    switch (item) {
    case Brightness: return hud.brightness;
    case Speed: return sim.speed;
    case Effects: return hud.effects;
    default: return hud.music;
    }
}

void ScenePlay::SetSlider(int item, int value) {
    auto& current = SliderValue(item);
    current = Track(item).Clamp(value);
    if (item == Effects) {
        game.SetAudioVolume(current*.01f);
        if (!previewDelay) { game.Play(EatWhite); previewDelay = 120; }
    } else if (item == Music) {
        game.SetMusicVolume(current*.01f);
        if (game.mute) game.sound.SetBGMVolume(0);
    }
}

void ScenePlay::DragSlider(int item, bool start) {
    auto& track = Track(item);
    int x = view.SliderX(game.mousePos);
    if (start) {
        initialThumb = track.Thumb(SliderValue(item));
        thumbMoved = false;
        grabOffset = std::abs(x-initialThumb) <= 8 && x != track.Thumb(track.initial) ? x-initialThumb : 0;
    }
    x -= grabOffset;
    thumbMoved |= x != initialThumb;
    int next = thumbMoved ? track.Drag(x) : SliderValue(item);
    if (start || next != SliderValue(item)) SetSlider(item,next);
}

void ScenePlay::MenuDirection(Direction dir) {
    int& item = hud.selected;
    if (dir == Up || dir == Down) item = (item + ItemCount + (dir == Down ? 1 : -1)) % ItemCount;
    else if (IsSlider(item)) {
        auto& track = Track(item);
        int step = heldMs < 800 ? 1 : std::max(1,(track.maximum-track.minimum)/60);
        SetSlider(item,SliderValue(item) + (dir == Left ? -step : step));
    } else {
        item = item % Fullscreen + (dir == Right ? Fullscreen : 0);
        menuDir = None;
    }
}

void ScenePlay::MenuInput(int key) {
    menuDir = None;
    mouseKey = 0;
    auto dir = KeyDirection(key);
    bool enter = key == GLFW_KEY_SPACE || key == GLFW_KEY_ENTER;
    if (hud.confirm >= 0) {
        if (dir != None) hud.accept = dir == Right || dir == Down;
        if (key == GLFW_KEY_TAB) hud.accept = !hud.accept;
        if (key == GLFW_KEY_ESCAPE || key == Cancel) hud.confirm = -1;
        if (enter || key == Confirm) {
            if (hud.accept || key == Confirm) {
                if (hud.confirm == Exit) game.running = false;
                else if (hud.confirm == Defaults) {
                    for (int i = Brightness; i <= Music; ++i) SetSlider(i,Track(i).initial);
                } else { sim.Reset(); view.ClearEffects(); game.Play(Reset); }
            }
            hud.confirm = -1;
        }
        return;
    }
    if (key == GLFW_KEY_ESCAPE) { sim.Menu(); return; }
    if (key == GLFW_KEY_TAB || dir != None) hud.focus = true;
    if (key == GLFW_KEY_TAB) { hud.selected = (hud.selected+Fullscreen)%ItemCount; return; }
    if (dir != None) {
        menuDir = dir;
        heldMs = 0;
        repeatAt = 360;
        return MenuDirection(dir);
    }
    if (key >= MenuFirst && key < MenuFirst + ItemCount) { hud.focus = false; hud.selected = key - MenuFirst; }
    else if (!enter) return;
    switch (hud.selected) {
    case Safety: sim.ToggleSafety(); break;
    case Sound: game.SetMute(!game.mute); break;
    case Fullscreen: ToggleFullscreen(); break;
    case VSync:
        game.outputConfig.vsync = !xx::DXGetOutputInfo().vsync;
        xx::DXSetVSync(game.outputConfig.vsync);
        break;
    case Hdr: {
        auto info = xx::DXGetOutputInfo();
        if (!info.hdrAvailable) break;
        game.outputConfig.mode = info.hdrActive ? xx::DXOutputMode::SDR : xx::DXOutputMode::HDR;
        xx::DXSetOutputMode(game.outputConfig.mode);
        break;
    }
    case Restart: case Exit: case Defaults: hud.confirm = hud.selected; hud.accept = false; break;
    }
}

void ScenePlay::Handle(int key) {
    if (key == Chinese || key == English) {
        if (sim.mode != Mode::Paused) game.SetLanguage(key == Chinese);
        return;
    }
    if (key == GLFW_KEY_P) { game.captureRequested = true; return; }
    if (key == GLFW_KEY_F) return ToggleFullscreen();
    if (sim.mode == Mode::Paused) return MenuInput(key);
    if (key == GLFW_KEY_M) return game.SetMute(!game.mute);
    if (key == GLFW_KEY_TAB) return sim.ToggleSafety();
    if (key == GLFW_KEY_ESCAPE) {
        sim.Menu();
        if (sim.mode == Mode::Paused) { hud.selected = Restart; hud.focus = hud.pad; game.Play(Pause); }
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
    fraction += std::max(0.,double(game.delta)*1000.);
    int elapsed = int(fraction);
    fraction -= elapsed;
    int ms = std::min(elapsed,maxFrameMs);
    stepped = false;
    if (!game.mouse[GLFW_MOUSE_BUTTON_LEFT]) mouseKey = 0;
    hud.hover = game.mouseInWindow ? view.Hit(game.mousePos) : 0;
    if (hud.hover) game.uiCursor = game.uiCursor_hand;
    previewDelay = std::max(0,previewDelay-ms);
    if (!game.presses.empty() || !game.joys.len) hud.pad = false;
    bool input = game.focused && !game.GameInputBlocked();
    if (input) ReadPad();
    // Advance the previous frame first so a new pickup starts at age zero.
    bool freezing = input && sim.mode == Mode::Playing && std::any_of(game.presses.begin(),game.presses.end(),
        [](int key) { return key == GLFW_KEY_SPACE || key == GLFW_KEY_ENTER; });
    if (!freezing) view.Advance(sim,elapsed);
    if (input) {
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
            if (sim.mode == Mode::Paused && hud.confirm < 0) {
                if (IsSlider(mouseKey-MenuFirst)) DragSlider(mouseKey-MenuFirst,false);
                if (menuDir != Held()) menuDir = None;
                if (menuDir != None && (heldMs += ms) >= repeatAt) {
                    repeatAt = heldMs + (menuDir == Up || menuDir == Down ? 135 : 65);
                    MenuDirection(menuDir);
                }
            } else if (!stepped) Move(ms,Held(),false);
        }
    }
    if (sim.mode != Mode::Paused) {
        menuDir = None;
        if (IsSlider(mouseKey-MenuFirst)) mouseKey = 0;
    }
    hud.preview = mouseKey == MenuFirst+Brightness;
    if (!IsSlider(mouseKey-MenuFirst)) Save();
    view.Prepare(game,sim,hud);
}

} // namespace snake
