#pragma once
#include <array>
#include <random>
#include <vector>

namespace tank {
inline constexpr int updateHz = 120;
inline constexpr int stepsPerFrame = updateHz / 30;
inline constexpr int spawnWarnTicks = 60; // 2 seconds at the 30 Hz timeline

struct UpdateClock {
    double remainder{};
    int advance(double elapsed) {
        remainder += elapsed * updateHz;
        int count = int(remainder + 1e-9);
        remainder -= count;
        return count;
    }
};
enum class Scene { Logo = 3, Menu, Start, Play, Count, End, Over, Instructions };
enum Direction { Up, Down, Left, Right };
enum Tile { Empty, Stone, Gold, Sea, Ice, Grass };
enum Kind { Standard, Fast, Cannon, Huge };
enum Jewel { Life, Star, Stop, Cap, Tnt, King };
enum Sound { Start, Shot, Pmove, Pdie, Move, Hitgld, Fruit, Edie, Delstn, Dehp, Crtjew, Cntdida, Bonus };
inline constexpr char const* soundNames[]{"SwStart","SwShot","SwPmove","SwPdie","SwMove","SwHitgld",
    "SwFruit","SwEdie","SwDelstn","SwDehp","SwCrtjew","SwCntdida","SwBonus"};
enum class Button { None, Skip, Single, Double, Help, Back };

struct Input {
    struct Controls { bool up{}, down{}, left{}, right{}, fire{}, store{}; } p[2];
    bool borrow{}, store{}, pause{};
    Button release{};
    bool manualStart{};
};

struct Rect {
    float x{}, y{}, w{}, h{};
    bool intersects(Rect b) const {
        return w > 0 && h > 0 && b.w > 0 && b.h > 0 &&
            x < b.x + b.w && b.x < x + w && y < b.y + b.h && b.y < y + h;
    }
};

// Flash keeps the 8-pixel segment and the signed offset separately. A turn
// snaps only the perpendicular offset; projectiles retain their firing segment.
struct Position {
    int sx{}, sy{};
    float ox{}, oy{};
    Direction dir{Right};
    float x() const { return sx * 8 + ox; }
    float y() const { return sy * 8 + oy; }
    Rect bounds(float size = 16) const { return {x(),y(),size,size}; }
};

struct Body : Position {
    Rect hit;
    bool enabled{}, alive{};
    int boom{}, frame{}, animationStart{};
};

struct Bullet : Body {
    int owner{}, power{}, speed{};
};

struct Tank : Body {
    int index{-1}, hp{}, power{}, cooldown{}, tread{};
    std::array<Bullet,2> bullets{};
    Kind kind{};
    bool carrier{};
    int life{}, score{}, ice{}, stun{}, shield{};
    std::array<int,4> kills{};
    void spawn(int player, int waveIndex = 0);
    void die();
    void addScore(int points);
    bool fire();
};

struct Cell { Tile type{}; int hp{2}; };
struct Pickup {
    int x{}, y{}, time{}, born{};
    Jewel type{};
    Rect hit{};
};
struct Tally {
    int delay{}, phase{}, winner{-1};
    int shown[2][4]{};
    int total[2]{};
};

struct Game {
    // The Flash timeline and status counters run at 30 Hz. Live combat
    // integrates four smaller steps; reference playback uses the original step.
    int phase{};
    bool timeline{true};
    float stepSize{1.f};
    Button queuedRelease{};
    Scene scene{Scene::Logo};
    int tick{}, frame{}, players{1}, level{1}, highScore{20000};
    int gameTime{}, appeared{}, spawnDelay{}, endTimer{}, overTimer{}, kingTime{}, stopTime{};
    int pauseFrame{}, lossFrame{}, loadedAt{};
    int warnIndex{-1}, warnTime{}; // pending enemy spawn warning at its column
    bool spawnWarning{true};       // reference playback keeps the original timing
    bool lastPause{}, baseLost{}, newRecord{};
    double (*replayRandom)(int tick){};
    Button pending{};
    std::array<Tank,2> player{};
    std::array<Tank,20> enemies{};
    Cell map[26][26]{};
    Pickup item;
    std::array<int,6> store{};
    Tally tally;
    std::vector<Sound> sounds;
    std::mt19937 rng;
    bool waitForStart{};

    Game() { resetPlayers(); }
    void resetPlayers();
    int random(int n);
    int bestScore() const;
    Button buttonAt(float x, float y) const;
    void update120(Input input);
    void step(Input const& input); // one original timeline frame
    void enter(Scene next);
    void loadLevel();
    void count();
    void play(Input const& input);
    void updateAll(Input const& input);
    void updateTimers();
    void updateCombat(Input const& input);
    void showAll();
    int tile(int x, int y) const;
    void fortify(Tile type, bool repair);
    void drop();
    void apply(Tank& t, Jewel type);
    void move(Tank& t, Direction dir, float speed = -1);
    void hitTank(Bullet& b, Tank& target);
    void updateBullet(Bullet& b);
};
}
