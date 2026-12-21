#include "xx_gamebase.h"
#include "atlas.h"
#include "game.h"
#include <fstream>
#include <shlobj.h>

namespace {
using namespace zoo;
using xx::UVRect;
using xx::XY;

enum class Screen { Title, Help, More, Story, Credit, Scores, Game };
enum class Action { None, Start, Help, More, Story, Credit, Scores, Title, Pause, Music, Quit, Submit };

struct Entry { int score, level; };

struct App : xx::GameBase {
    static constexpr float logicHz = 120.f;
    static constexpr float logicStep = 1.f / logicHz;
    static constexpr float gameFrameStep = 15.f / logicHz;
    zoo::Game game{std::random_device{}()};
    Screen screen = Screen::Title;
    Action hover{};
    int frame{}, pauseArt{}, playing{}, quitFrame = -1;
    double elapsed{};
    float frameAccumulator{};
    float renderAlpha{};
    float lastScale{};
    bool musicOn = true, saveError{}, dragging{}, leftDown{}, dirty = true;
    XY origin{}, pointer{};
    std::filesystem::path scoresPath;
    std::vector<Entry> scores;

    xx::Shared<xx::Texture> atlas;
    std::array<xx::Shared<xx::SoundSource>, 32> clips;
    struct Sprite { UVRect uv; XY pos, zoom; };
    std::vector<Sprite> sprites;

    void Init() override {
        title = "Zoo Keeper";
        designSize = minSize = {350, 360};
        windowSize = {700, 720};
        outputConfig.vsync = true;
        outputConfig.mode = xx::DXOutputMode::SDR;
        clearColor = {49, 41, 27, 255};
        loadScores();
    }

    void loadScores() {
        PWSTR dir{};
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &dir))) return;
        scoresPath = std::filesystem::path(dir) / L"xx12" / L"ZooKeeper" / L"scores.txt";
        CoTaskMemFree(dir);
        std::ifstream in(scoresPath);
        Entry e{};
        while (scores.size() < 10 && in >> e.score >> e.level) {
            if (e.score >= 0 && e.level >= 1 && e.level <= 10) scores.push_back(e);
        }
    }

    void submit() {
        scores.push_back({game.score, game.level});
        std::stable_sort(scores.begin(), scores.end(), [](Entry a, Entry b) { return a.score > b.score; });
        if (scores.size() > 10) scores.resize(10);
        std::error_code ec;
        std::filesystem::create_directories(scoresPath.parent_path(), ec);
        std::ofstream out(scoresPath);
        for (auto e : scores) out << e.score << ' ' << e.level << '\n';
        out.close();
        saveError = !out;
    }

    static xx::Span resource(int id) {
        auto res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (!res) return {};
        return {LockResource(LoadResource(nullptr, res)), SizeofResource(nullptr, res)};
    }

    void GfxInit() override {
        atlas = LoadTextureFromData(resource(100));
        atlas->SetParm(xx::TextureFilter::Nearest);
        for (int id = 1; id < int(clips.size()); ++id) {
            if (auto data = resource(id))
                clips[id] = LoadSoundSourceFromData(data, id == Opening || id == Music);
        }
        sprites.reserve(128);
    }

    void OnExit() override {
        sound.StopAll();
        atlas.Reset();
    }

    void OnSoundDeviceReset() override { playing = 0; }

    void OnFocus(bool active) override {
        if (!active) {
            dirty = true;
            dragging = false;
            if (screen == Screen::Game && !game.paused) game.pause();
        }
    }

    void audio() {
        int track = Opening;
        if (screen == Screen::Game) {
            track = quitFrame >= 0 || game.paused || game.phase >= Phase::Shake ? 0 : Music;
        }
        if (!musicOn) track = 0;
        if (playing != track) {
            sound.StopBGM();
            if (track) PlayMusic(clips[track]);
            playing = track;
        }
        for (auto effect : game.sounds) PlayAudio(clips[effect]);
        game.sounds.clear();
    }

    void page(Screen next) {
        screen = next;
        quitFrame = -1;
        frame = 0;
        frameAccumulator = 0;
        dragging = false;
        hover = Action::None;
    }

    void activate(Action action) {
        dirty = true;
        switch (action) {
        case Action::None: return;
        case Action::Pause:
            game.pause();
            if (game.paused) pauseArt = int(game.rng() % 7);
            return;
        case Action::Music: musicOn = !musicOn; return;
        case Action::Quit:
            game.sounds.push_back(Quit);
            quitFrame = 0;
            return;
        case Action::Title: page(Screen::Title); break;
        case Action::Start: page(Screen::Game); game.start(); break;
        case Action::Help: page(Screen::Help); break;
        case Action::More: page(Screen::More); break;
        case Action::Story: page(Screen::Story); break;
        case Action::Credit: page(Screen::Credit); break;
        case Action::Submit: submit(); page(Screen::Scores); break;
        case Action::Scores: page(Screen::Scores); break;
        }
        game.sounds.push_back(Confirm);
    }

    int cellAtPointer() const {
        if (pointer.x < 38 || pointer.x >= 310 || pointer.y < 55 || pointer.y >= 327) return -1;
        return int(pointer.x - 38) / 34 + int(pointer.y - 55) / 34 * 8;
    }

    void input() {
        bool press = mouse[0] && !leftDown;
        leftDown = mouse[0];
        if (quitFrame >= 0) return;
        if (keyboard[GLFW_KEY_ESCAPE].Once()) {
            if (screen == Screen::Title) running = false;
            else if (screen == Screen::Game && game.phase < Phase::Shake) activate(Action::Pause);
            else activate(Action::Title);
            return;
        }
        if (keyboard[GLFW_KEY_ENTER].Once()) {
            if (screen == Screen::Title || (screen == Screen::Game && game.phase == Phase::Over))
                activate(Action::Start);
            else if (screen == Screen::Help) activate(Action::More);
            else if (screen == Screen::Game && game.paused) activate(Action::Pause);
            else if (screen != Screen::Game) activate(Action::Title);
            return;
        }
        if (keyboard[GLFW_KEY_P].Once() && screen == Screen::Game) activate(Action::Pause);
        if (keyboard[GLFW_KEY_M].Once()) activate(Action::Music);
        if (!leftDown) dragging = false;
        if (press && hover != Action::None) {
            activate(hover);
        } else if (screen == Screen::Game && game.paused) {
            if (press) activate(Action::Pause);
        } else if (screen == Screen::Game && game.phase == Phase::Ready) {
            int cell = cellAtPointer();
            if (press) {
                game.click(cell);
                dirty = true;
                dragging = cell >= 0 && game.selected == cell;
            } else if (dragging && cell >= 0 && game.selected >= 0 && cell != game.selected) {
                int a = game.selected;
                int dx = cell % 8 - a % 8, dy = cell / 8 - a / 8;
                game.click(a + (std::abs(dx) > std::abs(dy) ? (dx > 0 ? 1 : -1) : (dy > 0 ? 8 : -8)));
                dragging = false;
                dirty = true;
            }
        } else if (screen == Screen::Story && press) {
            dirty = true;
            frame = (frame / 84 + 1) * 84;
            frameAccumulator = 0;
            if (frame >= 420) page(Screen::Title);
        }
    }

    void tick() {
        dirty = true;
        frameAccumulator += gameFrameStep;
        bool oldFrame = frameAccumulator >= 1.f;
        if (oldFrame) {
            frameAccumulator -= 1.f;
            ++frame;
        }
        if (quitFrame >= 0) {
            if (oldFrame && ++quitFrame == 1) game.sounds.push_back(Curtain);
            if (oldFrame && quitFrame == 12) page(Screen::Title);
            return;
        }
        if (screen == Screen::Game) game.tick(gameFrameStep);
        if (oldFrame && screen == Screen::Story) {
            if (frame % 84 == 60) game.sounds.push_back(Curtain);
            if (frame >= 420) page(Screen::Title);
        }
    }

    void Update() override {
        // Keep gameplay on the original 15 Hz simulation clock while
        // rebuilding and rendering the scene on every display frame.
        elapsed += std::min(delta, 0.5f);
        while (elapsed >= logicStep) {
            elapsed -= logicStep;
            tick();
        }
        renderAlpha = float(elapsed * 15.0);
        dirty = true;
        auto newOrigin = (windowSize - designSize * scale) * 0.5f;
        auto newPointer = (mousePos - newOrigin) / scale;
        dirty |= origin != newOrigin || pointer != newPointer || lastScale != scale;
        origin = newOrigin;
        pointer = newPointer;
        lastScale = scale;
        auto old = hover;
        if (dirty) compose();
        if (hover != old && hover != Action::None) game.sounds.push_back(Hover);
        input();
        if (dirty) compose();
        audio();
    }

    void Draw() override {
        auto& q = Quad();
        for (auto const& s : sprites) q.Draw(atlas.pointer, s.uv, s.pos, 0.f, s.zoom);
    }

    void put(UVRect uv, int x = 0, int y = 0, float zoom = 1.f) {
        sprites.push_back({uv, origin + XY{float(x),float(y)} * scale, XY{zoom,zoom} * scale});
    }

    void putFloat(UVRect uv, float x, float y, float zoom = 1.f) {
        sprites.push_back({uv, origin + XY{x,y} * scale, XY{zoom,zoom} * scale});
    }

    float visualFrame() const { return frame + frameAccumulator + renderAlpha; }

    void button(UVRect const* images, int x, int y, Action action) {
        bool over = pointer.x >= x && pointer.y >= y && pointer.x < x + images->w && pointer.y < y + images->h;
        if (over) hover = action;
        put(images[over], x, y);
    }

    // Crop moving artwork in stage coordinates, before converting to physical pixels.
    void clipped(UVRect uv, float x, float y, int l, int t, int r, int b) {
        int x0 = std::max(int(std::ceil(x)), l), x1 = std::min(int(std::floor(x + uv.w)), r);
        int y0 = std::max(int(std::ceil(y)), t), y1 = std::min(int(std::floor(y + uv.h)), b);
        if (x0 >= x1 || y0 >= y1) return;
        put({uint16_t(uv.x + int(std::floor(x0 - x))), uint16_t(uv.y + int(std::floor(y0 - y))),
             uint16_t(x1 - x0), uint16_t(y1 - y0)}, x0, y0);
    }

    void number(int value, int right, int y, bool large, int digits = 1, float zoom = 1.f) {
        do {
            auto uv = (large ? art::digit : art::score)[value % 10];
            right -= int(uv.w * zoom);
            put(uv, right, y, zoom);
            right -= int((large ? 8 : 3) * zoom);
            value /= 10;
        } while (--digits > 0 || value);
    }

    void special(int x, int y, int animal) {
        put(art::special[0], x, y);
        put(art::rolling[animal], x + 4, y + 4);
    }

    void compose() {
        dirty = false;
        sprites.clear();
        hover = Action::None;
        switch (screen) {
        case Screen::Title: {
            put(art::title);
            int x = 29 - int(std::fmod(visualFrame(), 503.f));
            for (int i = -1; i <= 1; ++i)
                clipped(art::walk, float(x + i * 503), 242, 20, 242, 330, 344);
            button(art::start, 76, 142, Action::Start);
            button(art::help, 76, 166, Action::Help);
            button(art::storyButton, 76, 191, Action::Story);
            button(art::high, 76, 216, Action::Scores);
            button(art::credit, 260, 329, Action::Credit);
            break;
        }
        case Screen::Help:
            put(art::guide[0]);
            button(art::next, 297, 325, Action::More);
            break;
        case Screen::More:
            put(art::guide[1]);
            special(73, 53, int(visualFrame()) % 7);
            button(art::back, 276, 328, Action::Title);
            break;
        case Screen::Credit:
            put(art::credits);
            button(art::back, 276, 328, Action::Title);
            break;
        case Screen::Story: {
            int storyFrame = int(visualFrame());
            int t = storyFrame % 84;
            int scene = std::min(4, storyFrame / 84 + (t >= 72));
            put(art::story[scene]);
            if (scene == 1 && storyFrame % 10 >= 4) put(art::director, 160, 116);
            if (scene == 2 && storyFrame % 9 >= 4) put(art::protest, 52, 78);
            if (scene == 3) put(art::escape[storyFrame % 20], 107, 143);
            if (t >= 60) clipped(art::curtain[std::min(t - 60, 83 - t)], 40, 41, 52, 78, 292, 268);
            button(art::back, 293, 340, Action::Title);
            break;
        }
        case Screen::Scores:
            put(art::ranking);
            if (scores.empty()) put(art::noScores, 117, 175);
            for (int i = 0; i < int(scores.size()); ++i) {
                int y = 110 + i * 20;
                number(i + 1, 81, y, true, 1, .5f);
                number(scores[i].level, 181, y, true, 1, .5f);
                number(scores[i].score, 295, y, true, 1, .5f);
            }
            if (saveError) put(art::unsaved, 45, 326);
            button(art::back, 276, 328, Action::Title);
            break;
        case Screen::Game:
            board();
            if (quitFrame >= 0) {
                clipped(art::quitWipe[quitFrame], -1, -12, 0, 0, 350, 360);
                hover = Action::None;
            }
            break;
        }
    }

    void goals(bool intro) {
        int n = game.types();
        constexpr int x[]{207,221,234,248,261,274,289,302};
        for (int i = 0; i < n; ++i) {
            int count = game.caught[i + 1];
            auto icon = art::goal[i * 2 + (intro || count >= game.goal())];
            if (intro) put(icon, (n == 7 ? 70 : 58) + 24 * i, 194, 2);
            else {
                put(icon, x[i], 15);
                put(art::count[std::min(99,count)], x[i] + 1, 29);
            }
        }
        if (intro) put(art::target[game.level - 1], n == 7 ? 242 : 254, 194, 4);
        else put(art::quantity[game.level - 1], n == 7 ? 303 : 317, 20);
    }

    void board() {
        auto phase = game.phase;
        bool over = phase == Phase::Over;
        put(over ? art::over : game.paused ? art::rest : art::board);
        number(game.score, 198, 20, false, 6, game.score >= 1000000 ? .8f : 1.f);
        number(game.level, 265, 6, false, 1, .75f);
        goals(false);
        if (over) {
            if (int(visualFrame()) % 10 >= 4) put(art::hand, 157, 95);
            auto text = art::quote[game.quote];
            put(text, 210 - text.w / 2, 77);
            number(game.score, 297, 275, true, 6, game.score >= 100000000 ? .8f : 1.f);
            button(art::retry, 24, 315, Action::Start);
            button(art::submit, 119, 315, Action::Submit);
            button(art::back, 271, 315, Action::Title);
            return;
        }
        bool low = game.timeLeft <= 15;
        put(art::gauge[low], 55, 345);
        auto bar = art::gauge[2 + low];
        bar.w = uint16_t(game.timeLeft * 2);
        if (bar.w) put(bar, 55, 345);
        if (game.paused) {
            put(art::paused[pauseArt], 10, 50);
            return;
        }
        button(art::music, 268, 341, Action::Music);
        button(art::pause, 284, 341, Action::Pause);
        button(art::quit, 312, 341, Action::Quit);
        if (!musicOn) put(art::mute, 271, 343);
        if (phase == Phase::Intro) {
            // The SWF's lvupview cycles a full board of one animal behind the
            // large LEVEL UP! card before it starts the playable board.
            int animal = (int(game.age) / 2) % game.types();
            for (int i = 0; i < 64; ++i) {
                int x = 38 + i % 8 * 34, y = 55 + i / 8 * 34;
                auto uv = art::face[animal * 5 + (int(game.age) % 6 == 4 ? 2 : 0)];
                put(uv, x, y);
            }
            put(art::up, 38, 154);
            auto num = art::levelDigit[std::clamp(game.level - 1, 0, 9)];
            put(num, 315, 155);
            goals(true);
            return;
        }
        for (int i = 0; i < 64; ++i) tile(i);
        if (phase == Phase::LevelUp) put(art::up, 38, 154);
        if (phase == Phase::NoMoves) put(art::noMove, 25, 165);
        if (phase == Phase::Award) {
            for (auto p : game.awards) {
                int digits = p.value < 100 ? 2 : p.value < 1000 ? 3 : 4;
                int x = p.x + digits * 4 - 10;
                for (; digits; --digits, p.value /= 10, x -= 8)
                    putFloat(art::popup[p.value % 10], float(x), p.y - 6 - game.age * 2);
            }
        }
    }

    void tile(int i) {
        int id = game.board.cells[i];
        float t = game.age + renderAlpha;
        float x = float(38 + i % 8 * 34), y = float(55 + i / 8 * 34);
        int face = id == game.lastAnimal ? 4 : 0;
        switch (game.phase) {
        case Phase::Drop:
            y -= game.dropOffset(i, t);
            if (game.fall[i] && !game.dropOffset(i) && !face) face = 2;
            break;
        case Phase::Ready:
            if (i == game.selected) {
                putFloat(art::focus, x - 1, y - 1);
                face = frame % 5 < 2 ? 2 : 0;
            }
            break;
        case Phase::Swap:
        case Phase::Undo:
            if (i == game.selected || i == game.other) {
                int dst = i == game.selected ? game.other : game.selected;
                float d = std::min(34.f, t * 7.f);
                if (game.phase == Phase::Undo) d = 34.f - d;
                x += (dst % 8 - i % 8) * d;
                y += (dst / 8 - i / 8) * d;
            }
            break;
        case Phase::Vanish:
            if (game.removed[i]) face = t < 4.f ? 1 : 3;
            break;
        case Phase::Award:
            if (game.removed[i]) {
                if (t < 4.f) putFloat(id == Board::special ? art::special[1] : art::face[(id-1)*5+3], x, y);
                return;
            }
            break;
        case Phase::LevelUp:
        case Phase::NoMoves:
            if (game.phase == Phase::NoMoves) t = std::max(0.f, t - 3.f);
            else face = 1;
            y += t * (2*t + 3);
            break;
        case Phase::Shake:
            if (int(t) % 2 == 1) x += game.shakeDir[i] * 3;
            break;
        case Phase::Scatter: x += game.vx[i] * (t+1); y += game.vy[i] * (t+1); break;
        default: break;
        }
        auto draw = [&](UVRect uv, int dx, int dy) {
            clipped(uv, x + dx, y + dy, 20, 46, 330, 336);
        };
        if (id == Board::special) {
            draw(art::special[0], 0, 0);
            draw(art::rolling[game.roulette], 4, 4);
        } else {
            draw(art::face[(id-1)*5+face], id == 6 || id == 7, id == 6 ? 2 : id == 7);
        }
    }
};

App app;
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    return app.Run();
}
