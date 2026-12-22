#pragma once
#include <algorithm>
#include <array>
#include <deque>
#include <istream>
#include <random>
#include <string>
#include <vector>

namespace smc {
constexpr int width = 854, height = 480, tile = 32;
constexpr int stageCount = 32;
enum Hero { Mario, Link, Bill, Simon, Mega, Samus };
enum class PipePhase { None, Down, Right, Wait, Up };
struct PipeTravel {
    PipePhase phase{};
    float edge{};
    std::string dest;
    int endpoint{}, delay{};
    explicit operator bool() const { return phase!=PipePhase::None; }
};
enum class Screen { Title, Select, Ready, Playing, Paused, Dead, Clear, Over, Ending };
enum class Block { Empty, Decor, Solid, Brick, Question, Hidden, Used, Spring, Lava, Bridge, Cannon };
enum class Kind {
    Goomba, Koopa, Beetle, Shell, Wing, Plant, Fish, Squid, HammerBro, Bowser, Spiny, Bullet,
    Cloud, FlyingFish, Coin, Mushroom, Life, Flower, Star, Platform, Bar, LavaBall, Axe,
    Points, Fallen, Debris, Flat, ScorePop, SwordShard
};
enum class Weapon { Fire, Sword, Boomerang, Bullet, WhipAxe, Plasma, Beam, Bomb, Hammer, Flame };

struct Input {
    bool left{}, right{}, up{}, down{}, jump{}, attack{}, special{}, enter{}, pause{}, back{}, mute{};
    bool operator==(Input const&) const = default;
};
struct Cell {
    Block type{};
    std::string art, item;
    int bump{}, hits{}, spring{};
    bool shift{};
    int hp = 34, lastSwing{};
};
struct Marker {
    int col{}, row{};
    std::string name, dest, motion;
    int number{}, size{};
    bool shift{};
    float x() const { return float(col*tile + (shift ? 32 : 16)); }
    float y() const { return float((row+1)*tile); }
};
struct Area {
    int stage{}, time{}, columns{};
    char id{};
    std::string sky, music;
    std::vector<Cell> cells;
    std::vector<Marker> markers;
};
struct Body {
    float x{}, y{}, vx{}, vy{};
    bool grounded{};
};
struct Actor : Body {
    Kind kind{}, original{};
    float startX{}, startY{}, radius{};
    int wait{}, jumpWait{}, windup{}, variant{}, age{}, hp{}, delay{}, immunity{};
    int id{}, lastSwing{}, stun{}, flash{}, white{};
    bool armored() const {
        return kind==Kind::Beetle || kind==Kind::Bullet || (kind==Kind::Shell && variant>=3);
    }
    bool removed{}, active{}, braking{};
    void advanceScore() {
        // FlyingCoin requests ScorePop's slow variant.
        y = startY-age*(variant==200 ? 58.f : 125.f)/60;
        if (y<startY-(variant==200 ? 42 : 80)) removed = true;
    }
    std::string motion;
};
struct Shot : Body {
    Weapon kind{};
    int age{}, life{90}, power{};
    float targetY{}, waveCenter{};
    int waveSign{}, chargeLevel{};
    bool impact{};
    float scale() const {
        return kind==Weapon::Bullet && power==2 && !impact ? (age>=34 ? 1.6f : 1+age*.018f) : 1.f;
    }
    std::vector<int> hitObjects;
    int damage() const;
    bool piercesKill() const { return kind==Weapon::WhipAxe || (kind==Weapon::Plasma && chargeLevel==2); }
};
struct Player : Body {
    int face = 1, power{}, immune{}, star{}, cooldown{}, attack{}, charge{}, slide{}, grace{}, buffer{};
    bool crouch{}, doubleJump{}, throwing{}, aiming{}, climbing{}, downStab{}, upStab{};
    float h = 30, flipY = -1;
    bool flipping{}, aimingDown{}, movingAim{}, skid{}, jumped{};
    int recoilTicks{}, recoilOffset{}, machineTime{}, machineShots{};
    int springCell = -1, landedAt{};
    bool springBoost{}, invertedWave{};
    int attackAge{}, motionAge{}, motion{}, walkFrame{}, paddle{}, transform{}, previousPower{};
    void animate(Hero hero);
};
struct Selection {
    int cursorTick{}, chosenTick = -1, animTick{}, candle{}, simonPhase{};
    float marioY = 200, marioVy = -700, megaY = 378, simonX = 291, candleY = 143, candleVy{};
    bool chosen() const { return chosenTick >= 0; }
    void advance(struct Game& g);
};
struct Offset { float x, y; };
Offset barOffset(int ticks, int side, int segment);
struct Game {
    std::minstd_rand rng{std::random_device{}()};
    std::vector<Area> areas;
    Area room;
    std::deque<Actor> actors;
    std::vector<Shot> shots;
    std::vector<int> sounds;
    Player player;
    PipeTravel pipe;
    Selection selection;
    std::array<int,6> powers{};
    Input previous{};
    Hero hero = Mario;
    Screen screen = Screen::Title;
    int stage{}, unlocked{}, lives = 3, coins{}, score{}, ticks{}, frame{}, timer{}, menu{};
    float bridgeLeft{}, bridgeRight{};
    float camera{}, goal{}, exitX{}, exitY{}, checkpoint{}, vineX{}, vineBase{};
    char checkpointRoom{}, vineDest{};
    bool midway{}, quit{}, mute{}, bridgeDown{}, playerHidden{};
    // FlagPole.initiate, rcvFlag and updateStats. The flag ends the slide.
    static constexpr float poleBase = height-3*tile, poleHeight = tile*9.3f;
    static constexpr float flagTop = poleBase-poleHeight+tile/2, flagBottom = poleBase-tile*1.25f;
    static constexpr float dropStep = 220.f/60;
    static constexpr int dropTicks = int((flagBottom-flagTop)/dropStep)+1, holdTicks = 18;
    float flagY = flagTop;
    int flagScore{}, conversionTicks{}, castleTicks{}, fireworks{};
    static constexpr int winSongMs[] = {5400,7390,3730,4080,5480,4250};
    bool onPole() const { return screen==Screen::Clear && !bridgeDown && frame<dropTicks; }
    int actorId{}, swingId{1}, thrustReset{};
    int wave{}, maze{}, nextShot{}, nextSpawn{};
    std::string zone;
    void read(std::istream& in);
    void tick(Input in);
    int music() const;
    void start();
    void enterRoom(char id, int endpoint = 0);
    void loseLife();
    void damage();
    void win();
    void flagTouch();
    void updateFlagExit();
    void collect();
    void hit(int col, int row, int damage = 0);
    void updatePlayer(Input in);
    void updateActors(Input in);
    void updateShots();
    void fire(Input in);
    void flame(Actor const& boss, bool offscreen);
    void shoot(Weapon type, float x, float y, float vx, float vy, int life = 90);
    void defeat(Actor& a, int points);
    void hurt(Actor& a, int amount, int hitSound, bool stun);
    void melee();
    void impact(Shot& s);
    void triggers(Input in);
    void updatePipe();
    Actor& spawn(Kind kind, float x, float y, int variant = 0);
    Cell* at(int col, int row);
    bool solid(int col, int row) const;
    bool move(Body& b, float half, float h, bool main = false);
    bool water() const { return room.music == "water"; }
    // Clamp the camera inside rooms wider than the viewport; centre narrow rooms.
    float cameraAt(float x, float offset = width * .5f) const {
        float span = room.columns * float(tile);
        if (span <= width) return (span - width) * .5f;
        return std::clamp(x - offset, 0.f, span - width);
    }
    void sound(int id) { sounds.push_back(id); }
    void page(Screen s) { screen = s; frame = 0; menu = 0; if (s == Screen::Select) selection = {}; }
};
}

