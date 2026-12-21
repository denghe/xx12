#pragma once
#include <array>
#include <deque>
#include <istream>
#include <string>
#include <vector>

namespace smc {
constexpr int width = 512, height = 480, tile = 32;
constexpr int stageCount = 32;
enum Hero { Mario, Link, Bill, Simon, Mega, Samus };
enum class Screen { Title, Select, Ready, Playing, Paused, Dead, Clear, Over, Ending };
enum class Block { Empty, Decor, Solid, Brick, Question, Hidden, Used, Spring, Lava, Bridge, Cannon };
enum class Kind {
    Goomba, Koopa, Beetle, Shell, Wing, Plant, Fish, Squid, HammerBro, Bowser, Spiny, Bullet,
    Cloud, FlyingFish, Coin, Mushroom, Life, Flower, Star, Platform, Bar, LavaBall, Axe,
    Points, Spark, Debris, Flat
};
enum class Weapon { Fire, Sword, Boomerang, Bullet, WhipAxe, Plasma, Beam, Bomb, Hammer, Flame };

struct Input {
    bool left{}, right{}, up{}, down{}, jump{}, attack{}, special{}, enter{}, pause{}, back{};
};
struct Cell {
    Block type{};
    std::string art, item;
    int bump{}, hits{};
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
    Kind kind{};
    float startX{}, startY{}, radius{};
    int variant{}, age{}, hp = 1, delay{}, immunity{};
    bool removed{}, active{};
    std::string motion;
};
struct Shot : Body {
    Weapon kind{};
    int age{}, damage{1}, life{90};
};
struct Player : Body {
    int face = 1, power{}, immune{}, star{}, cooldown{}, attack{}, charge{}, slide{}, grace{}, buffer{};
    bool crouch{}, doubleJump{}, throwing{}, aiming{}, climbing{}, downStab{}, upStab{};
    float h = 30;
};
struct Game {
    std::vector<Area> areas;
    Area room;
    std::deque<Actor> actors;
    std::vector<Shot> shots;
    std::vector<int> sounds;
    Player player;
    Input previous{};
    Hero hero = Mario;
    Screen screen = Screen::Title;
    int stage{}, unlocked{}, lives = 3, coins{}, score{}, ticks{}, frame{}, timer{}, menu{};
    float camera{}, goal{}, checkpoint{}, vineX{}, vineBase{};
    char checkpointRoom{}, vineDest{};
    bool midway{}, quit{}, mute{}, bridgeDown{};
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
    void collect();
    void hit(int col, int row);
    void updatePlayer(Input in);
    void updateActors(Input in);
    void updateShots();
    void fire(Input in);
    void shoot(Weapon type, float x, float y, float vx, float vy, int damage = 1, int life = 90);
    void hurt(Actor& a, int amount);
    void triggers(Input in);
    Actor& spawn(Kind kind, float x, float y, int variant = 0);
    Cell* at(int col, int row);
    bool solid(int col, int row) const;
    bool move(Body& b, float half, float h, bool main = false);
    bool water() const { return room.music == "water"; }
    void sound(int id) { sounds.push_back(id); }
    void page(Screen s) { screen = s; frame = 0; menu = 0; }
};
}

