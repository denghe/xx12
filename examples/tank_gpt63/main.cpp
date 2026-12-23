#include "xx_gamebase.h"
#include "xx_capture.h"
#include "atlas.h"
#include "replay.h"
#include <shellapi.h>
#include <filesystem>

namespace {
using tank::Button;
using tank::Scene;
using xx::XY;
using xx::RGBA8;
namespace fs = std::filesystem;

struct App final : xx::GameBase {
    tank::Game game;
    xx::Frame sheet;
    xx::Shared<xx::SoundSource> effects[std::size(tank::soundNames)];
    std::vector<xx::Shader_QuadData> quads;
    Button hover{}, pressed{}, release{};
    bool left{}, dirty{true}, failed{};
    XY origin{};
    double accumulated{}, seconds{};
    fs::path replay;

    void Init() override {
        title = "Flash Battle City";
        designSize = {320,240};
        windowSize = designSize * (replay.empty() ? 3.f : 1.f);
        clearColor = {0,0,0,255};
        outputConfig.mode = xx::DX12OutputMode::SDR;
        outputConfig.vsync = replay.empty();
        game.rng.seed(std::random_device{}());
        wchar_t path[32768];
        GetModuleFileNameW(nullptr,path,32768);
        auto dir = fs::path(path).parent_path().u8string();
        SearchPathAdd(std::string_view((char const*)dir.data(),dir.size()),true);
    }

    void GfxInit() override {
        sheet = TryLoadFrame("assets/tank.png");
        if (!sheet) { failed = true; running = false; return; }
        sheet.tex->SetParm(xx::TextureFilter::Nearest);
        for (size_t i=0; i<std::size(effects); ++i) {
            effects[i] = TryLoadSoundSource(std::string("assets/")+tank::soundNames[i]+".opus");
            if (!effects[i]) failed = true;
        }
        OnResize(false);
    }

    void OnResize(bool) override {
        origin = (windowSize-designSize*scale)*.5f;
        dirty = true;
    }

    tank::Input readInput() {
        XY point = (mousePos-origin)/scale;
        auto button = game.buttonAt(point.x,point.y);
        bool down = bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
        if (down && !left) pressed = button;
        if (!down && left && pressed == button) release = button;
        if (down != left || button != hover) dirty = true;
        left = down;
        hover = button;
        auto key = [&](int k) { return bool(keyboard[k]); };
        tank::Input input;
        input.p[0] = {key('I'),key('K'),key('J'),key('L'),key('0')};
        input.p[1] = {key('W'),key('S'),key('A'),key('D'),key('1')};
        input.pause = key('P');
        input.borrow = key('B');
        input.store = key(GLFW_KEY_LEFT_CONTROL) || key(GLFW_KEY_RIGHT_CONTROL);
        input.release = release;
        return input;
    }

    void Update() override {
        if (!sheet || keyboard[GLFW_KEY_ESCAPE] || (seconds>0 && time>=seconds)) {
            running = false;
            return;
        }
        if (replay.empty()) {
            auto input = readInput();
            accumulated += std::min(double(delta),.25)*30;
            while (accumulated >= 1) {
                accumulated -= 1;
                game.step(input);
                input.release = release = Button::None;
                for (auto id : game.sounds) if (effects[id]) PlayAudio(effects[id]);
                dirty = true;
            }
        } else {
            tank::replayStep(game);
            dirty = true;
            for (int f : tank::replayShots) if (game.tick == f) {
                delayUpdates.Emplace([this,f] {
                    auto path = replay/("frame"+std::to_string(f)+".png");
                    if (xx::CaptureBackbuffer(true,path,true,false).savedFile.empty()) failed = true;
                });
            }
            if (game.tick >= tank::replayTicks) running = false;
        }
        if (dirty) { layout(); dirty = false; }
    }

    void put(art::Region r, int x=0, int y=0, RGBA8 color={255,255,255,255}, XY stretch=1.f) {
        auto pos = origin + XY{float(x+r.ox),float(y+r.oy)}*scale;
        quads.emplace_back().Fill({r.x,r.y,r.w,r.h},pos,stretch*scale,0,color);
    }

    void digits(int n, int x, int y, art::Region const* font) {
        for (char ch : std::to_string(n)) {
            put(font[ch-'0'],x,y);
            x += font->w;
        }
    }

    void hudNumber(int n, int field) {
        // The device font uses RGB subpixel coverage against the brick pattern.
        // Each field has its own sequence of 5px cells in the atlas.
        constexpr int starts[]{0,2,4,9,19,24,34};
        int cell = starts[field];
        for (char ch : std::to_string(n)) {
            if (cell == starts[field+1]) break;
            put(art::HudDigit[cell++*10+ch-'0']);
        }
    }

    void tankSprite(tank::Tank const& t) {
        auto offset = [](tank::Position const& p) {
            int x = int((p.x()-std::floor(p.x()))*4);
            int y = int((p.y()-std::floor(p.y()))*4);
            return y ? y+3 : x;
        };
        if (t.enabled && t.frame >= 2 && (t.stun/20)%2 == 0) {
            int x = 16+int(std::floor(t.x())), y = 16+int(std::floor(t.y()));
            int age = game.tick-t.animationStart;
            if (!t.alive) put(art::Boom[offset(t)*30+std::min(age,29)],x,y);
            else if (t.index >= 0) {
                int half = t.y() != std::floor(t.y());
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
            int x = 16+int(std::floor(b.x())), y = 16+int(std::floor(b.y()));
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

    void layout() {
        quads.clear();
        int f = game.frame;
        int state = left && pressed == hover ? 1 : 0;
        switch (game.scene) {
        case Scene::Logo:
            if (f) put(art::Logo[f-1]);
            break;
        case Scene::Menu:
            put(art::Menu[f-1]);
            if (f==10 && hover>=Button::Single && hover<=Button::Help)
                put(art::Button[state*3+int(hover)-int(Button::Single)]);
            break;
        case Scene::Instructions:
            put(art::Instructions[0]);
            if (hover==Button::Back) put(art::Back[state]);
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
            put(art::Field[0]);
            if (game.gameTime) {
                hudNumber(game.level,0);
                hudNumber(20-game.appeared,1);
                for (int i=0; i<game.players; ++i) {
                    hudNumber(game.player[i].life,2+2*i);
                    hudNumber(game.player[i].score,3+2*i);
                }
            }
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
    }

    void Draw() override {
        if (quads.empty()) return;
        auto dst = Quad().Alloc(sheet.tex,int(quads.size()),xx::QuadMode::Normal,xx::QuadAnchorMode::TopLeft);
        std::copy(quads.begin(),quads.end(),dst);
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
