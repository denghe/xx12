#include "xx_gamebase.h"
#include "xx_bmtext.h"
#include "xx_capture.h"
#include "atlas.h"
#include "replay.h"
#include "pads.h"
#include <shellapi.h>
#include <filesystem>
#include <cmath>
#include <algorithm>

namespace {
using tank::Button;
using tank::Scene;
using xx::XY;
using xx::RGBA8;
namespace fs = std::filesystem;

namespace ui {
constexpr RGBA8 white{ 245, 247, 251, 255 };
constexpr RGBA8 btnText{ 255, 249, 233, 255 };
constexpr RGBA8 muted{ 155, 168, 184, 255 };
constexpr RGBA8 menuSub{ 148, 163, 184, 255 };
constexpr RGBA8 gold{ 255, 200, 87, 255 };
constexpr RGBA8 cyan{ 93, 216, 255, 255 };
constexpr RGBA8 pale{ 169, 234, 255, 255 };
constexpr RGBA8 logoBlue{ 84, 214, 255, 255 };
constexpr RGBA8 logoMuted{ 145, 160, 179, 255 };
constexpr RGBA8 logoGrid{ 14, 23, 36, 255 };
constexpr RGBA8 logoBorder{ 38, 56, 75, 255 };
constexpr RGBA8 panel{ 23, 32, 45, 255 };
constexpr RGBA8 line{ 52, 66, 85, 255 };
constexpr RGBA8 keyFill{ 59, 72, 91, 255 };
constexpr RGBA8 keyEdge{ 88, 103, 124, 255 };
constexpr RGBA8 bgMenu{ 17, 21, 28, 255 };
constexpr RGBA8 bgDark{ 11, 16, 24, 255 };
constexpr RGBA8 bgLogo{ 8, 13, 20, 255 };
constexpr RGBA8 frameFill{ 58, 70, 85, 255 };
constexpr RGBA8 frameEdge{ 108, 123, 142, 255 };
constexpr RGBA8 frameInner{ 29, 39, 52, 255 };
constexpr RGBA8 btnFill{ 43, 52, 66, 255 };
constexpr RGBA8 btnHover{ 49, 60, 77, 255 };
constexpr RGBA8 btnDown{ 37, 45, 58, 255 };
constexpr RGBA8 btnEdge{ 75, 85, 99, 255 };
constexpr RGBA8 okGreen{ 123, 224, 138, 255 };
constexpr RGBA8 badRed{ 255, 123, 123, 255 };
}

// Every character drawn by the code-generated UI. The font is rasterized at
// 192 px once, so text stays sharp at any window scale (including 4K).
static constexpr char kUiGlyphs[] = R"GLYPHS( !"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\]^_`abcdefghijklmnopqrstuvwxyz{|}~
·←↑→↓。一人仅任住作借停克关具典军况出击分动十单南卡双只各同向命回地坦基好始字存完小左开式得态意戏或战手择指按损控摇操敌方时明暂杆柄标格模步毁游火点状生用盘确移空经继续菜认说车返退选通道键鼠是否会保当前进度不？取消（），：截图限帧)GLYPHS";

struct App final : xx::GameBase {
    tank::Game game;
    tank::Pads pads;
    XY lastMouse{};
    xx::Frame sheet;
    xx::Shared<xx::BMFont> uiFont;
    xx::Shared<xx::SoundSource> effects[std::size(tank::soundNames)];
    std::vector<xx::Shader_QuadData> quads;
    struct Shape {
        float x{}, y{}, w{}, h{}, radius{}, border{}, angle{};
        RGBA8 fill{}, edge{};
        bool centered{};
    };
    std::vector<Shape> shapes;
    static constexpr int cMaxUiTexts = 96;
    xx::BMText uiTexts[cMaxUiTexts];
    int uiTextCount{};
    Button hover{}, pressed{}, release{};
    bool left{}, dirty{true}, failed{}, worldOffset{};
    bool lastAnyKey{};
    bool kbNav{};
    Button kbSelection{Button::Single};
    bool uiUp{}, uiDown{}, uiConfirm{};
    // In-battle quit confirmation (Esc pauses and asks; default is No).
    bool quitDialog{};
    int quitChoice{}; // 0 = 否 (default), 1 = 是
    bool escPrev{};
    bool dlgLeft{}, dlgRight{}, dlgConfirm{};
    bool dlgPadLeft{}, dlgPadRight{}, dlgPadConfirm{}, dlgPadCancel{};
    bool dlgMouseDown{};
    XY dlgLastMouse{};
    xx::BMText dlgTitle, dlgSub, dlgHint, dlgBtn[2];
    XY origin{};
    tank::UpdateClock clock;
    double lastUpdate{}, seconds{};
    fs::path replay;

    void Init() override {
        title = "Flash Battle City";
        designSize = {480,270};
        windowSize = designSize * (replay.empty() ? 3.f : 1.f);
        clearColor = {0,0,0,255};
        if (!replay.empty()) outputConfig.mode = xx::DX12OutputMode::SDR;
        autoLoadSysFont = false;
        game.rng.seed(std::random_device{}());
        game.waitForStart = replay.empty();
        wchar_t path[32768];
        GetModuleFileNameW(nullptr,path,32768);
        auto dir = fs::path(path).parent_path().u8string();
        SearchPathAdd(std::string_view((char const*)dir.data(),dir.size()),true);
    }

    void GfxInit() override {
        sheet = TryLoadFrame("assets/tank.png");
        if (!sheet) { failed = true; running = false; return; }
        sheet.tex->SetParm(xx::TextureFilter::Nearest);
        uiFont = xx::MakeShared<xx::BMFont>();
        std::u32string glyphs;
        xx::StringU8ToU32(glyphs, kUiGlyphs);
        uiFont->FillSystemFont(192, std::u32string_view{ glyphs }, L"Microsoft YaHei");
        if (uiFont->fontSize <= 0) { failed = true; running = false; return; }
        uiDefaults.font = uiFont;
        shapes.reserve(256);
        for (size_t i=0; i<std::size(effects); ++i) {
            effects[i] = TryLoadSoundSource(std::string("assets/")+tank::soundNames[i]+".opus");
            if (!effects[i]) failed = true;
        }
        OnResize(false);
        lastUpdate = xx::PlatformTime();
    }

    void OnResize(bool) override {
        origin = (windowSize-designSize*scale)*.5f;
        dirty = true;
    }

    tank::Input readInput() {
        XY point = (mousePos-origin)/scale;
        if (game.scene == Scene::Play || game.scene == Scene::Start) point -= XY{80,15};
        auto button = game.buttonAt(point.x,point.y);
        bool down = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
        if (down && !left) pressed = button;
        if (!down && left && pressed == button) release = button;
        if (mousePos != lastMouse || down) {
            pads.navigating = false;
            pads.usingPad = false;
            kbNav = false;
        }
        lastMouse = mousePos;
        auto key = [&](int k) { return bool(keyboard[k]); };
        bool anyKey = false;
        for (int k = 0; k <= GLFW_KEY_LAST; ++k) anyKey |= key(k);
        if (anyKey && !lastAnyKey && game.scene == Scene::Logo) release = Button::Skip;
        lastAnyKey = anyKey;
        // Keyboard menu navigation, matching the hint on the main menu.
        bool kUp = key('W') || key(GLFW_KEY_UP);
        bool kDown = key('S') || key(GLFW_KEY_DOWN);
        bool kConfirm = key(GLFW_KEY_ENTER) || key(GLFW_KEY_KP_ENTER) || key(GLFW_KEY_SPACE);
        bool upEdge = kUp && !uiUp, downEdge = kDown && !uiDown, confirmEdge = kConfirm && !uiConfirm;
        uiUp = kUp; uiDown = kDown; uiConfirm = kConfirm;
        if (game.scene == Scene::Menu && game.frame == 10) {
            if (upEdge || downEdge) {
                int delta = int(downEdge) - int(upEdge);
                kbSelection = Button(int(Button::Single) + (int(kbSelection) - int(Button::Single) + delta + 3) % 3);
                kbNav = true;
                pads.navigating = false;
            }
            if (confirmEdge) {
                kbNav = true;
                pads.navigating = false;
                release = kbSelection;
            }
        } else if (game.scene == Scene::Instructions && confirmEdge) {
            release = Button::Back;
        } else if (game.scene == Scene::End && game.frame == 60 && confirmEdge) {
            release = Button::Skip;
        }
        if (key('W') || key('A') || key('S') || key('D') || key('J') || key(GLFW_KEY_SPACE) ||
            key(GLFW_KEY_UP) || key(GLFW_KEY_DOWN) || key(GLFW_KEY_LEFT) || key(GLFW_KEY_RIGHT) ||
            key(GLFW_KEY_ENTER) || key(GLFW_KEY_KP_0)) pads.usingPad = false;
        tank::Input input;
        input.p[0] = {key('W'), key('S'), key('A'), key('D'), key('J') || key(GLFW_KEY_SPACE)};
        input.p[1] = {key(GLFW_KEY_UP), key(GLFW_KEY_DOWN), key(GLFW_KEY_LEFT), key(GLFW_KEY_RIGHT),
                      key(GLFW_KEY_KP_0) || key(GLFW_KEY_ENTER) || key(GLFW_KEY_KP_ENTER)};
        input.pause = key('P');
        input.borrow = key('B');
        input.store = key(GLFW_KEY_LEFT_CONTROL) || key(GLFW_KEY_RIGHT_CONTROL);
        auto action = pads.read(joys,game,input);
        if (action != Button::None) {
            release = action;
            kbNav = false;
        }
        if (pads.navigating) {
            button = pads.selection;
            kbSelection = pads.selection;
            kbNav = false;
        } else if (kbNav && game.scene == Scene::Menu) {
            button = kbSelection;
        } else if (button >= Button::Single && button <= Button::Help) {
            pads.selection = button;
            kbSelection = button;
        }
        if (down != left || button != hover) dirty = true;
        left = down;
        hover = button;
        input.release = release;
        input.manualStart = game.waitForStart;
        return input;
    }

    void Update() override {
        if (!sheet || (seconds>0 && time>=seconds)) {
            running = false;
            return;
        }
        bool escDown = bool(keyboard[GLFW_KEY_ESCAPE]);
        bool escPressed = escDown && !escPrev;
        escPrev = escDown;
        if (!replay.empty()) {
            if (escDown) { running = false; return; }
            tank::replayStep(game);
            dirty = true;
            for (int f : tank::replayShots) if (game.tick == f) {
                delayUpdates.Emplace([this,f] {
                    auto path = replay/("frame"+std::to_string(f)+".png");
                    if (xx::CaptureBackbuffer(true,path,true,false).savedFile.empty()) failed = true;
                });
            }
            if (game.tick >= tank::replayTicks) running = false;
            if (dirty) { layout(); dirty = false; }
            return;
        }
        if (quitDialog) {
            updateQuitDialog(escPressed);
            lastUpdate = xx::PlatformTime();
            if (dirty) { layout(); dirty = false; }
            return;
        }
        bool inBattle = game.scene == Scene::Play || game.scene == Scene::Start;
        if (inBattle) {
            if (escPressed) {
                quitDialog = true;
                quitChoice = 0; // default: No
                dlgMouseDown = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
                dlgLastMouse = mousePos;
                lastUpdate = xx::PlatformTime();
                dirty = true;
                layout();
                dirty = false;
                return;
            }
        } else if (escDown) {
            running = false;
            return;
        }
        auto input = readInput();
        double now = xx::PlatformTime();
        // Bound catch-up after a long suspension (e.g. minimized window).
        int steps = clock.advance(std::min(now - lastUpdate, 1.0));
        lastUpdate = now;
        for (int i=0; i<steps; ++i) {
            game.update120(input);
            input.release = release = Button::None;
            for (auto id : game.sounds) if (effects[id]) PlayAudio(effects[id]);
            dirty = true;
        }
        if (dirty) { layout(); dirty = false; }
    }

    void closeQuitDialog() {
        quitDialog = false;
        clock.remainder = 0;
        lastUpdate = xx::PlatformTime();
        release = Button::None;
        pressed = Button::None;
        hover = Button::None;
        left = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
        dirty = true;
    }

    void updateQuitDialog(bool escPressed) {
        auto key = [&](int k) { return bool(keyboard[k]); };
        bool kbLeft = key('A') || key(GLFW_KEY_LEFT);
        bool kbRight = key('D') || key(GLFW_KEY_RIGHT);
        bool kbConfirm = key(GLFW_KEY_ENTER) || key(GLFW_KEY_KP_ENTER) || key(GLFW_KEY_SPACE);
        bool leftEdge = kbLeft && !dlgLeft;
        bool rightEdge = kbRight && !dlgRight;
        bool confirmEdge = kbConfirm && !dlgConfirm;
        dlgLeft = kbLeft; dlgRight = kbRight; dlgConfirm = kbConfirm;

        bool padLeft = joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] || joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X] < -0.5f;
        bool padRight = joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] || joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X] > 0.5f;
        bool padConfirm = joy.btns[GLFW_GAMEPAD_BUTTON_A];
        bool padCancel = joy.btns[GLFW_GAMEPAD_BUTTON_B];
        bool padLeftEdge = padLeft && !dlgPadLeft;
        bool padRightEdge = padRight && !dlgPadRight;
        bool padConfirmEdge = padConfirm && !dlgPadConfirm;
        bool padCancelEdge = padCancel && !dlgPadCancel;
        dlgPadLeft = padLeft; dlgPadRight = padRight; dlgPadConfirm = padConfirm; dlgPadCancel = padCancel;

        XY point = (mousePos - origin) / scale;
        int hovered = -1;
        if (point.x >= 170.f && point.x < 232.f && point.y >= 145.f && point.y < 169.f) hovered = 0;
        if (point.x >= 248.f && point.x < 310.f && point.y >= 145.f && point.y < 169.f) hovered = 1;
        if (mousePos != dlgLastMouse && hovered >= 0) quitChoice = hovered;
        dlgLastMouse = mousePos;
        bool mdown = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
        bool clicked = !mdown && dlgMouseDown && hovered >= 0;
        dlgMouseDown = mdown;

        if (escPressed || padCancelEdge) { closeQuitDialog(); return; }
        if (leftEdge || padLeftEdge) quitChoice = 0;
        if (rightEdge || padRightEdge) quitChoice = 1;
        int activate = clicked ? hovered : ((confirmEdge || padConfirmEdge) ? quitChoice : -1);
        if (activate == 1) { running = false; return; }
        if (activate == 0) closeQuitDialog();
    }

    void buildDialogTexts() {
        dlgTitle.SetEx(uiFont, "退出游戏？", S(240.f, 99.f), 15.f * scale, ui::gold, { 0.5f, 0.f });
        dlgSub.SetEx(uiFont, "当前关卡进度不会保存", S(240.f, 123.f), 9.f * scale, ui::muted, { 0.5f, 0.f });
        dlgBtn[0].SetEx(uiFont, "否", S(201.f, 157.f), 11.f * scale, ui::btnText, { 0.5f, 0.5f });
        dlgBtn[1].SetEx(uiFont, "是", S(279.f, 157.f), 11.f * scale, ui::btnText, { 0.5f, 0.5f });
        dlgHint.SetEx(uiFont, "A / D 或 ← / → 选择    Enter 确认    Esc 取消", S(240.f, 177.f), 8.f * scale, ui::muted, { 0.5f, 0.f });
    }

    void drawQuitDialog() {
        Quad().DrawRoundRect(S(0.f, 0.f), { 480.f * scale, 270.f * scale }, 0.f, { 0, 0, 0, 150 }, 0.f, {}, { 0.f, 0.f });
        Quad().DrawRoundRect(S(140.f, 84.f), { 200.f * scale, 108.f * scale }, 8.f * scale, ui::panel, 2.f * scale, ui::line, { 0.f, 0.f });
        for (int i = 0; i < 2; ++i) {
            bool on = quitChoice == i;
            float bx = i == 0 ? 170.f : 248.f;
            Quad().DrawRoundRect(S(bx, 145.f), { 62.f * scale, 24.f * scale }, 6.f * scale,
                on ? ui::btnHover : ui::btnFill, (on ? 2.f : 1.f) * scale, on ? ui::gold : ui::btnEdge, { 0.f, 0.f });
        }
        dlgTitle.DrawCached();
        dlgSub.DrawCached();
        dlgBtn[0].DrawCached();
        dlgBtn[1].DrawCached();
        dlgHint.DrawCached();
    }

    void put(art::Region r, int x=0, int y=0, RGBA8 color={255,255,255,255}, XY stretch=1.f) {
        put(r,float(x),float(y),color,stretch);
    }

    void put(art::Region r, float x, float y, RGBA8 color={255,255,255,255}, XY stretch=1.f) {
        if (worldOffset) { x += 80; y += 15; }
        auto pos = origin + XY{x+r.ox,y+r.oy}*scale;
        quads.emplace_back().Fill({r.x,r.y,r.w,r.h},pos,stretch*scale,0,color);
    }

    void digits(int n, int x, int y, art::Region const* font) {
        for (char ch : std::to_string(n)) {
            put(font[ch-'0'],x,y);
            x += font->w;
        }
    }

    void tankSprite(tank::Tank const& t) {
        // Live sprites use fractional screen positions. Only the reference
        // renderer needs the SWF's pre-rasterized subpixel variants.
        auto coordinate = [this](float v) { return 16 + (replay.empty() ? v : std::floor(v)); };
        auto offset = [this](tank::Position const& p) {
            if (replay.empty()) return 0;
            int x = int((p.x()-std::floor(p.x()))*4);
            int y = int((p.y()-std::floor(p.y()))*4);
            return y ? y+3 : x;
        };
        if (t.enabled && t.frame >= 2 && (t.stun/20)%2 == 0) {
            float x = coordinate(t.x()), y = coordinate(t.y());
            int age = game.tick-t.animationStart;
            if (!t.alive) put(art::Boom[offset(t)*30+std::min(age,29)],x,y);
            else if (t.index >= 0) {
                int half = !replay.empty() && t.y() != std::floor(t.y());
                put(art::Player[half*68+t.index*34+t.frame-1],x,y);
                if (t.shield) put(art::Shield[half*6+age%6],x,y);
            } else {
                RGBA8 c{255,255,255,255};
                if (t.hp == 4) c = {127,255,191,255};
                if (t.hp == 3) c = {255,255,191,255};
                if (t.hp == 2) c = {191,255,63,255};
                if (t.carrier && (game.tick/20)%2) c = {255,63,63,255};
                put(art::Enemy[t.kind*70+offset(t)*10+t.frame-1],x,y,c);
            }
        }
        for (auto& b : t.bullets) if (b.enabled) {
            float x = coordinate(b.x()), y = coordinate(b.y());
            if (b.frame <= 4) put(art::Bullet[offset(b)*4+b.frame-1],x,y);
            else {
                constexpr int bx[]{-6,-6,-8,-4}, by[]{-8,-4,-6,-6};
                put(art::Boom[offset(b)*30+std::min(game.tick-b.animationStart,29)],x+bx[b.frame-5],y+by[b.frame-5]);
            }
        }
    }

    void battlefield() {
        for (int y=0; y<26; ++y) for (int x=0; x<26; ++x) {
            auto c = game.map[y][x];
            int px = 16+x*8, py = 16+y*8;
            switch (c.type) {
            case tank::Empty: put(art::MtVoid[0],px,py); break;
            case tank::Stone: put(art::MtStone[c.hp==1],px,py); break;
            case tank::Gold: put(art::MtGold[0],px,py); break;
            case tank::Sea: put(art::MtSea[(game.tick-game.loadedAt)%16],px,py); break;
            case tank::Ice: put(art::MtIce[0],px,py); break;
            default: break;
            }
        }
        // Movie depths are allocated in constructor order, not update order.
        // loadlevel only hides slots below plycnt. Starting solo after a
        // two-player loss leaves the old P2 clip visible but not controllable.
        for (auto& t : game.player) tankSprite(t);
        for (auto& t : game.enemies) tankSprite(t);
        for (int y=0; y<26; ++y) for (int x=0; x<26; ++x)
            if (game.tile(x,y)==tank::Grass) put(art::MtGrass[0],16+x*8,16+y*8);
        put(game.baseLost ? art::MtLairD[0] : art::MtLairL[0],112,208);
        auto& j = game.item;
        if (j.time && (game.tick-j.born)%10 < 5) put(art::Jewel[j.type],16+j.x*8,16+j.y*8);
    }

    void board() {
        auto& c = game.tally;
        put(art::Count[c.phase ? game.players : 0]);
        if (!c.phase) return;
        int high = game.highScore;
        for (int i=0; i<game.players; ++i) {
            int score = game.player[i].score;
            if (c.phase == 3 && i == c.winner) {
                put(art::Bonus[0],13+210*i,220);
                score -= 1000;
            }
            high = std::max(high,score);
            auto right = [&](int n,int x,int y,art::Region const* font=art::Digit) {
                digits(n,x-7*int(std::to_string(n).size()),y,font);
            };
            right(score,82+205*i,65,art::ScoreDigit);
            for (int k=0; k<4; ++k) if (c.shown[i][k]) {
                int n = c.shown[i][k]-1;
                right(n,132+65*i,90+30*k);
                right(n*(k+1)*100,67+215*i,90+30*k);
            }
            if (c.phase>=2) right(c.total[i],132+65*i,205);
        }
        int offset = (5-int(std::to_string(high).size()))*7/2;
        put(art::CountHigh[0],107+offset,10);
        digits(high,178+offset,10,art::Digit);
        put(art::CountStage[0],game.level<10 ? 135 : 131,30);
        digits(game.level,game.level<10 ? 179 : 175,30,art::RedDigit);
    }

    // ---- Code-drawn UI -------------------------------------------------
    // All custom screens are built from SDF rounded rectangles and a runtime
    // font, so every element is re-rendered at the window's physical size.

    XY S(float sx, float sy) const {
        return { origin.x + sx * scale, origin.y + sy * scale };
    }

    void addRect(float x, float y, float w, float h, RGBA8 fill, float radius=0.f, float border=0.f, RGBA8 edge={}) {
        shapes.push_back({ x, y, w, h, radius, border, 0.f, fill, edge });
    }

    void addLine(float x0, float y0, float x1, float y1, float thickness, RGBA8 col) {
        float dx = x1 - x0, dy = y1 - y0;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len <= 0.0001f) return;
        shapes.push_back({ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, len, thickness, 0.f, 0.f, std::atan2(dy, dx), col, {}, true });
    }

    void addText(std::string const& s, float x, float y, float size, RGBA8 col, XY anchor={0.5f,0.5f}) {
        if (uiTextCount >= cMaxUiTexts) return;
        uiTexts[uiTextCount++].SetEx(uiFont, s, S(x, y), size * scale, col, anchor);
    }

    void addCard(float x0, float y0, float x1, float y1, RGBA8 accent={}) {
        addRect(x0, y0, x1 - x0 + 1.f, y1 - y0 + 1.f, ui::panel, 5.f, 1.f, ui::line);
        if (accent.a) addRect(x0, y0, 5.f, y1 - y0 + 1.f, accent, 3.f);
    }

    void addKey(float x, float y, float w, std::string const& s, RGBA8 col) {
        addRect(x, y, w, 18.f, ui::keyFill, 3.f, 1.f, ui::keyEdge);
        addText(s, x + w * 0.5f, y + 9.f, 8.f, col, { 0.5f, 0.5f });
    }

    void addGuideKey(float x, float y, float w, std::string const& s, RGBA8 col) {
        addRect(x, y, w + 1.f, 19.f, ui::keyFill, 3.f, 1.f, ui::keyEdge);
        addText(s, x + w * 0.5f + 0.5f, y + 9.5f, 8.f, col, { 0.5f, 0.5f });
    }

    void layoutLogo() {
        addRect(0, 0, 480, 270, ui::bgLogo);
        for (int x = 0; x <= 480; x += 24) addLine(float(x), 0, float(x), 270, 1.f, ui::logoGrid);
        for (int y = 0; y <= 270; y += 24) addLine(0, float(y), 480, float(y), 1.f, ui::logoGrid);
        addRect(32, 28, 416, 214, { 0, 0, 0, 0 }, 0.f, 2.f, ui::logoBorder);
        addLine(32, 56, 447, 56, 2.f, ui::gold);
        addLine(32, 212, 447, 212, 1.f, ui::logoBorder);
        addText("经典坦克", 240, 78, 36, ui::gold, { 0.5f, 0.f });
        addText("FLASH BATTLE CITY", 240, 124, 20, ui::white, { 0.5f, 0.f });
        addText("TACTICAL ARCADE EDITION", 240, 155, 10, ui::logoBlue, { 0.5f, 0.f });
        if (game.frame % 36 < 28) {
            float phase = float(game.frame % 36) / 28.f;
            float alpha = phase < .5f ? .55f + phase * .9f : 1.0f - (phase - .5f) * .7f;
            alpha = std::clamp(alpha, 0.f, 1.f);
            auto fade = [&](RGBA8 c) { c.a = static_cast<uint8_t>(c.a * alpha); return c; };
            addText("点击鼠标 / 按任意键开始", 240, 222, 12, fade(ui::white), { 0.5f, 0.f });
            addText("按 Esc 退出", 240, 242, 9, fade(ui::logoMuted), { 0.5f, 0.f });
        }
    }

    void layoutMenu() {
        addRect(0, 0, 480, 270, ui::bgMenu);
        addText("经典坦克", 240, 32, 38, ui::gold, { 0.5f, 0.f });
        addText("FLASH BATTLE CITY", 240, 76, 16, ui::menuSub, { 0.5f, 0.f });
        static constexpr float ys[3]{ 126, 163, 200 };
        static constexpr char const* labels[3]{ "单人游戏", "双人游戏", "操作说明" };
        Button focus = pads.navigating ? pads.selection
            : kbNav ? kbSelection
            : (hover >= Button::Single && hover <= Button::Help) ? hover
            : kbSelection;
        for (int i = 0; i < 3; ++i) {
            bool on = int(focus) == int(Button::Single) + i;
            addRect(150, ys[i], 181, 31, on ? ui::btnHover : ui::btnFill, 7.f, 2.f, on ? ui::gold : ui::btnEdge);
            addText(labels[i], 240.5f, ys[i] + 4.f, 21.f, ui::btnText, { 0.5f, 0.f });
        }
        addText("WASD / 方向键选择   Enter 确认", 240, 245, 13, ui::menuSub, { 0.5f, 0.f });
    }

    void layoutInstructions() {
        addRect(0, 0, 480, 270, ui::bgDark);
        addText("经典坦克", 14, 21, 9, ui::muted, { 0.f, 0.5f });
        addText("操作说明", 240, 21, 17, ui::gold, { 0.5f, 0.5f });
        addText("键盘 / 手柄", 466, 21, 9, ui::muted, { 1.f, 0.5f });
        addLine(12, 36, 468, 36, 1.f, ui::logoBorder);

        addText("键盘操作", 14, 42, 11, ui::gold, { 0.f, 0.f });
        addCard(12, 60, 122, 158, ui::gold);
        addText("1P", 21, 66, 12, ui::gold, { 0.f, 0.f });
        addText("移动", 21, 87, 8, ui::muted, { 0.f, 0.f });
        static constexpr char const* wasd[4]{ "W", "A", "S", "D" };
        for (int i = 0; i < 4; ++i) addKey(21.f + i * 21.f, 99, 18, wasd[i], ui::gold);
        addText("开火", 21, 123, 8, ui::muted, { 0.f, 0.f });
        addKey(21, 135, 22, "J", ui::gold);
        addText("或", 47, 144, 8, ui::muted, { 0.5f, 0.5f });
        addKey(58, 135, 38, "空格", ui::gold);

        addCard(128, 60, 238, 158, ui::cyan);
        addText("2P", 137, 66, 12, ui::cyan, { 0.f, 0.f });
        addText("移动", 137, 87, 8, ui::muted, { 0.f, 0.f });
        static constexpr char const* arrows[4]{ "↑", "←", "↓", "→" };
        for (int i = 0; i < 4; ++i) addKey(137.f + i * 21.f, 99, 18, arrows[i], ui::cyan);
        addText("开火", 137, 123, 8, ui::muted, { 0.f, 0.f });
        addKey(137, 135, 46, "小键盘0", ui::cyan);
        addText("或", 188, 144, 8, ui::muted, { 0.5f, 0.5f });
        addKey(195, 135, 30, "回车", ui::cyan);

        addCard(12, 162, 238, 236);
        addText("通用按键", 21, 167, 10, ui::gold, { 0.f, 0.f });
        addKey(21, 183, 18, "P", ui::white);
        addText("暂停 / 继续", 44, 192, 9, ui::white, { 0.f, 0.5f });
        addKey(132, 183, 18, "B", ui::white);
        addText("双人借命", 155, 192, 9, ui::white, { 0.f, 0.5f });
        addKey(21, 209, 34, "Ctrl", ui::white);
        addText("按住存道具", 61, 218, 9, ui::white, { 0.f, 0.5f });
        addKey(132, 209, 28, "Esc", ui::white);
        addText("退出游戏", 166, 218, 9, ui::white, { 0.f, 0.5f });

        addText("手柄操作", 246, 42, 11, ui::gold, { 0.f, 0.f });
        addCard(244, 60, 468, 236);
        addText("手柄（1P / 2P）", 254, 66, 11, ui::pale, { 0.f, 0.f });
        static constexpr float rows[5]{ 93, 114, 135, 156, 177 };
        static constexpr char const* rowLabels[5]{ "移动", "开火", "暂停 / 继续", "借命", "存道具" };
        for (int i = 0; i < 5; ++i) addText(rowLabels[i], 254, rows[i], 9, ui::muted, { 0.f, 0.5f });
        addKey(306, rows[0] - 9, 38, "十字键", ui::white);
        addKey(348, rows[0] - 9, 38, "左摇杆", ui::white);
        addKey(306, rows[1] - 9, 20, "A", ui::white);
        addKey(330, rows[1] - 9, 20, "X", ui::white);
        addKey(306, rows[2] - 9, 38, "Start", ui::white);
        addKey(306, rows[3] - 9, 20, "Y", ui::white);
        addText("双人模式", 332, rows[3], 8, ui::muted, { 0.f, 0.5f });
        addKey(306, rows[4] - 9, 26, "LB", ui::white);
        addText("按住", 338, rows[4], 8, ui::muted, { 0.f, 0.5f });
        addLine(253, 196, 459, 196, 1.f, ui::logoBorder);
        addText("菜单：十字键/左摇杆选择，A/Start 确认，B 返回", 254, 200, 8, ui::muted, { 0.f, 0.f });
        addText("双人各控一车，单人任一手柄。", 254, 211, 8, ui::muted, { 0.f, 0.f });
        addText("仅一只手柄时：手柄控 1P，方向键控 2P。", 254, 222, 8, ui::muted, { 0.f, 0.f });

        bool on = hover == Button::Back;
        bool down = on && left && pressed == Button::Back;
        addRect(190, 242, 101, 23, down ? ui::btnDown : (on ? ui::btnHover : ui::btnFill), 7.f, on ? 2.f : 1.f, on ? ui::gold : ui::btnEdge);
        addText("返回菜单", 240.5f, 253.5f, 11, ui::white, { 0.5f, 0.5f });
        addText("Enter / B 返回", 300, 253, 8, ui::muted, { 0.f, 0.5f });
    }

    void layoutHud() {
        // The 26x26 playfield occupies 96..304 x 31..239 in stage units. The
        // viewport hugs it with a symmetric 4 px gutter (2 px inner line plus
        // 2 px of black), so there is no extra top/bottom padding.
        addRect(0, 0, 92, 270, ui::bgDark);
        addRect(308, 0, 172, 270, ui::bgDark);
        addRect(92, 0, 216, 27, ui::bgDark);
        addRect(92, 243, 216, 27, ui::bgDark);
        // Frame: a 6 px ring with a 2 px outer highlight, plus the inner line.
        addRect(86, 21, 228, 228, { 0, 0, 0, 0 }, 7.f, 6.f, ui::frameFill);
        addRect(86, 21, 228, 228, { 0, 0, 0, 0 }, 7.f, 2.f, ui::frameEdge);
        addRect(92, 27, 216, 216, { 0, 0, 0, 0 }, 0.f, 2.f, ui::frameInner);

        // Left status column.
        addText("战况", 8, 8, 13, ui::gold, { 0.f, 0.f });
        addLine(8, 27, 72, 27, 1.f, ui::line);
        static constexpr float statusY[3]{ 34, 52, 70 };
        static constexpr char const* statusLabels[3]{ "关卡", "敌军", "基地" };
        for (int i = 0; i < 3; ++i) addText(statusLabels[i], 8, statusY[i], 9, ui::muted, { 0.f, 0.f });
        addText(std::to_string(game.level), 68, statusY[0], 10, ui::white, { 1.f, 0.f });
        addText(std::to_string(std::max(0, 20 - game.appeared)), 68, statusY[1], 10, ui::white, { 1.f, 0.f });
        addText(game.baseLost ? "损毁" : "完好", 68, statusY[2], 10, game.baseLost ? ui::badRed : ui::okGreen, { 1.f, 0.f });

        auto playerCard = [&](int idx, float y0, float y1, RGBA8 accent) {
            addCard(7, y0, 73, y1, accent);
            addText(idx == 0 ? "1P" : "2P", 14, y0 + 7, 12, accent, { 0.f, 0.f });
            addText("生命", 14, y0 + 26, 8, ui::muted, { 0.f, 0.f });
            addText("得分", 14, y0 + 42, 8, ui::muted, { 0.f, 0.f });
            bool active = idx < game.players;
            addText(active ? std::to_string(game.player[idx].life) : "-", 68, y0 + 26, 10, active ? ui::white : ui::muted, { 1.f, 0.f });
            addText(active ? std::to_string(game.player[idx].score) : "-", 68, y0 + 42, 9, active ? ui::white : ui::muted, { 1.f, 0.f });
        };
        playerCard(0, 84, 139, ui::gold);
        playerCard(1, 146, 201, ui::cyan);
        addText("F7 同步", 8, 207, 8, ui::muted, { 0.f, 0.f });
        addText("F8 截图", 8, 219, 8, ui::muted, { 0.f, 0.f });
        addText("F9 状态", 8, 231, 8, ui::muted, { 0.f, 0.f });
        addText("F10 限帧 120", 8, 243, 8, ui::muted, { 0.f, 0.f });
        addText("F11 HDR", 8, 255, 8, ui::muted, { 0.f, 0.f });

        // Right controls guide.
        addText("操作指南", 328, 8, 13, ui::gold, { 0.f, 0.f });
        addLine(328, 27, 472, 27, 1.f, ui::line);

        addCard(326, 34, 474, 101);
        addText("键盘 · 1P", 334, 41, 10, ui::gold, { 0.f, 0.f });
        addText("移动", 334, 58, 8, ui::muted, { 0.f, 0.f });
        static constexpr char const* wasd[4]{ "W", "A", "S", "D" };
        for (int i = 0; i < 4; ++i) addGuideKey(390.f + i * 19.f, 51, 17, wasd[i], ui::gold);
        addText("开火", 334, 81, 8, ui::muted, { 0.f, 0.f });
        addGuideKey(390, 74, 22, "J", ui::gold);
        addText("或", 418, 83, 8, ui::muted, { 0.5f, 0.5f });
        addGuideKey(427, 74, 39, "空格", ui::gold);

        addCard(326, 107, 474, 174);
        addText("键盘 · 2P", 334, 114, 10, ui::cyan, { 0.f, 0.f });
        addText("移动", 334, 131, 8, ui::muted, { 0.f, 0.f });
        static constexpr char const* arrows[4]{ "↑", "←", "↓", "→" };
        for (int i = 0; i < 4; ++i) addGuideKey(390.f + i * 19.f, 124, 17, arrows[i], ui::cyan);
        addText("开火", 334, 154, 8, ui::muted, { 0.f, 0.f });
        addGuideKey(390, 147, 42, "小键盘0", ui::cyan);
        addText("或", 435, 156, 8, ui::muted, { 0.5f, 0.5f });
        addGuideKey(448, 147, 26, "回车", ui::cyan);

        addCard(326, 180, 474, 258);
        addText("手柄（1P / 2P）", 334, 187, 10, ui::pale, { 0.f, 0.f });
        addText("十字键 / 左摇杆   移动", 334, 203, 8, ui::white, { 0.f, 0.f });
        addText("A / X   开火", 334, 218, 8, ui::white, { 0.f, 0.f });
        addText("Start 暂停   Y 借命", 334, 233, 8, ui::white, { 0.f, 0.f });
        addText("LB 按住存道具", 334, 247, 8, ui::white, { 0.f, 0.f });

        // Enemy spawn warning: pulsing "!" badge with a countdown bar at the spawn column.
        if (game.warnIndex >= 0 && game.warnIndex < 20) {
            int sx = ((game.warnIndex + 1) % 3) * 12;
            float cx = 104.f + sx * 8.f;
            float frac = std::clamp(float(game.warnTime) / float(tank::spawnWarnTicks), 0.f, 1.f);
            float pulse = 0.5f + 0.5f * std::sin(float(tank::spawnWarnTicks - game.warnTime) * 0.42f);
            float urgency = std::clamp((0.35f - frac) / 0.35f, 0.f, 1.f);
            auto mix = [&](int a, int b) { return static_cast<uint8_t>(a + (b - a) * urgency); };
            RGBA8 hot{ 255, mix(200, 86), mix(87, 72), 255 };
            addRect(cx - 8.f, 33.f, 16.f, 18.f, { hot.r, hot.g, hot.b, static_cast<uint8_t>(35 + pulse * 55) }, 3.f, 1.f,
                { hot.r, hot.g, hot.b, static_cast<uint8_t>(115 + pulse * 120) });
            RGBA8 icon{ 255, 246, 224, static_cast<uint8_t>(200 + 55 * pulse) };
            addRect(cx - 1.75f, 36.f, 3.5f, 7.5f, icon, 1.75f);
            addRect(cx - 1.75f, 45.f, 3.5f, 3.5f, icon, 1.75f);
            addRect(cx - 7.f, 53.f, 14.f, 2.f, { hot.r, hot.g, hot.b, 60 }, 1.f);
            addRect(cx - 7.f, 53.f, 14.f * frac, 2.f, { hot.r, hot.g, hot.b, 240 }, 1.f);
        }
    }

    void layout() {
        quads.clear();
        shapes.clear();
        uiTextCount = 0;
        worldOffset = game.scene == Scene::Play || game.scene == Scene::Start;
        int f = game.frame;
        switch (game.scene) {
        case Scene::Logo:
            layoutLogo();
            break;
        case Scene::Menu:
            layoutMenu();
            break;
        case Scene::Instructions:
            layoutInstructions();
            break;
        case Scene::Start:
            if (f==1) break;
            if (game.loadedAt) battlefield();
            put(art::Shell[0]);
            put(art::Curtain[f<12 ? f-2 : std::min(9,51-f)],0,0,{255,255,255,255},{320,1});
            if (f>=12) {
                put(art::Stage[game.level>=10]);
                digits(game.level,game.level<10 ? 179 : 175,85,art::Digit);
            }
            break;
        case Scene::Play:
            battlefield();
            layoutHud();
            if (game.pauseFrame) put(art::Pause[game.pauseFrame-1]);
            if (game.lossFrame) put(art::Loss[std::min(30,game.lossFrame)-1]);
            break;
        case Scene::Count: board(); break;
        case Scene::End:
            put(art::Fade[f-1],0,0,{255,255,255,255},designSize);
            put(art::End[f-1]);
            break;
        case Scene::Over:
            if (game.newRecord && f<60) {
                int x = (6-int(std::to_string(game.highScore).size()))*13/2;
                put(art::HighLabel[0],51+x,111);
                digits(game.highScore,193+x,111,art::BigDigit);
            }
            break;
        }
        if (quitDialog) buildDialogTexts();
    }

    void Draw() override {
        if (!sheet) return;
        if (!quads.empty()) {
            auto dst = Quad().Alloc(sheet.tex,int(quads.size()),xx::QuadMode::Normal,xx::QuadAnchorMode::TopLeft);
            std::copy(quads.begin(),quads.end(),dst);
        }
        for (auto const& s : shapes) {
            XY anchor = s.centered ? XY{ 0.5f, 0.5f } : XY{ 0.f, 0.f };
            Quad().DrawRoundRect(S(s.x, s.y), { s.w * scale, s.h * scale }, s.radius * scale,
                s.fill, s.border * scale, s.edge, anchor, s.angle);
        }
        for (int i = 0; i < uiTextCount; ++i) uiTexts[i].DrawCached();
        if (quitDialog) drawQuitDialog();
    }
};
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    xx::LogInit();
    auto cleanup = xx::MakeScopeGuard(xx::LogShutdown);
    App app;
    int argc{};
    auto args = CommandLineToArgvW(GetCommandLineW(),&argc);
    for (int i=1; i+1<argc; ++i) {
        std::wstring_view flag(args[i]);
        if (flag==L"--seconds") app.seconds = std::wcstod(args[++i],nullptr);
        else if (flag==L"--replay") {
            app.replay = fs::absolute(args[++i]);
            fs::create_directories(app.replay);
        }
    }
    LocalFree(args);
    int result = app.Run();
    return app.failed ? 1 : result;
}
