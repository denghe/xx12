
#include "game.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace smc {
using enum Kind;
using std::abs;
using std::clamp;
using std::string;

static int levelNumber(string const& s) { return (s[0]-'1')*4 + s[2]-'1'; }
static int grid(float p) { return int(std::floor(p/tile)); }
static int color(string const& name) {
    if (name.ends_with("Gray")) return 2;
    if (name.ends_with("Blue")) return 1;
    return 0;
}
static Block classify(string const& s) {
    if (s.starts_with("brick")) return Block::Brick;
    if (s.starts_with("itemBlock")) return s.ends_with("Invisible") ? Block::Hidden : Block::Question;
    if (s == "groundCanon") return Block::Cannon;
    if (s == "bowserBridge") return Block::Bridge;
    if (s == "wavesLava" || s == "colorRed") return Block::Lava;
    if (s.starts_with("spring")) return Block::Spring;
    if (s.starts_with("ground") || s.starts_with("block") || s == "cloudFace" || s == "boxGray")
        return Block::Solid;
    return Block::Decor;
}
static Marker parse(int pos, int columns, string s) {
    Marker m{pos%columns, pos/columns};
    auto end = s.find("&&");
    m.name = s.substr(0,end);
    while (end != string::npos) {
        auto from = end+2;
        end = s.find("&&",from);
        auto part = s.substr(from,end-from);
        if (part == "shiftRight") m.shift = true;
        if (part.starts_with("pTransDest=")) m.dest = part.substr(11);
        if (part.starts_with("number=")) m.number = std::stoi(part.substr(7));
        if (part.starts_with("width=")) m.size = std::stoi(part.substr(6));
        if (part.starts_with("type=")) m.motion = part.substr(5);
    }
    return m;
}

void Game::read(std::istream& in) {
    string id, s;
    areas.clear();
    while (in >> id) {
        auto& a = areas.emplace_back();
        a.stage = levelNumber(id);
        in >> a.id >> a.time >> a.sky >> a.music >> a.columns;
        a.cells.resize(a.columns*15);
        int pos;
        while (in >> pos && pos >= 0) {
            in >> s;
            auto& c = a.cells.at(pos);
            c.art = s.substr(0,s.find("&&"));
            c.type = classify(c.art);
        }
        while (in >> pos && pos >= 0) {
            in >> s;
            auto m = parse(pos,a.columns,s);
            auto& c = a.cells.at(pos);
            if ((c.type == Block::Brick || c.type == Block::Question || c.type == Block::Hidden)
                && (m.name.starts_with("coin") || m.name.starts_with("mushroom") ||
                    m.name == "star" || m.name.starts_with("vine"))) {
                c.item = m.name;
                if (m.name.starts_with("vine")) c.item += m.dest;
                if (c.type == Block::Brick && m.name.starts_with("coin")) c.hits = 9;
            } else a.markers.push_back(m);
        }
    }
    if (areas.size() != 61) throw std::runtime_error("Missing level data");
}

Actor& Game::spawn(Kind kind, float x, float y, int variant) {
    auto& a = actors.emplace_back();
    a.kind = kind;
    a.startX = a.x = x;
    a.startY = a.y = y;
    a.variant = variant;
    a.vx = -1.1f;
    return a;
}

void Game::enterRoom(char id, int endpoint) {
    auto it = std::find_if(areas.begin(),areas.end(),[&](Area const& a) { return a.stage == stage && a.id == id; });
    if (it == areas.end()) throw std::runtime_error("Unknown area");
    room = *it;
    auto power = player.power, star = player.star;
    player = {};
    player.power = power;
    player.star = star;
    actors.clear();
    shots.clear();
    goal = room.columns*32.f;
    zone.clear();
    wave = maze = nextShot = nextSpawn = 0;
    bridgeDown = false;
    vineX = vineBase = 0;
    vineDest = 0;
    float entryX = 0, entryY = 0;
    for (auto const& m : room.markers) {
        auto const& n = m.name;
        float x = m.x(), y = m.y();
        if (n == "playerStart") { player.x = x; player.y = y; }
        else if (n == "halfwayPoint") { checkpoint = x; checkpointRoom = id; }
        else if (n == "levelExit") goal = x;
        else if ((n == "pipeTransporterGlobalVertEnd" && endpoint > 0 && m.number == endpoint)
                 || (n == "vineEnd" && endpoint == -1) || (n == "halfwayPoint" && endpoint == -2)) {
            entryX = x;
            entryY = y - (endpoint > 0 ? tile : 0);
        }
        else if (n.starts_with("coin")) spawn(Coin,x,y,n == "coinWater" ? 1 : n == "coinGray" ? 2 : n == "coinBlue" ? 3 : 0);
        else if (n.starts_with("enemyGoomba")) spawn(Goomba,x,y,color(n));
        else if (n.starts_with("enemyKoopa") || n.starts_with("enemyWinged")) {
            auto& a = spawn(n.starts_with("enemyWinged") ? Wing : Koopa,x,y,n.ends_with("Red") ? 1 : n.ends_with("Blue") ? 2 : 0);
            if (n.find("Horizontal") != string::npos) a.motion = "horizontal";
        }
        else if (n.starts_with("enemyBeetle")) spawn(Beetle,x,y,color(n));
        else if (n.starts_with("enemyPiranha")) spawn(Plant,x,y,color(n));
        else if (n.starts_with("enemyHamBro")) spawn(HammerBro,x,y,color(n)).hp = 2;
        else if (n.starts_with("enemyBowser")) spawn(Bowser,x,y,n.ends_with("Hammer")).hp = 10;
        else if (n.starts_with("enemyCheep")) spawn(Fish,x,y);
        else if (n == "enemyBloopa") spawn(Squid,x,y);
        else if (n == "bowserAxe") spawn(Axe,x,y);
        else if (n.starts_with("fireBar")) spawn(Bar,x,y-16,n.starts_with("fireBarLeft") ? -1 : 1).radius = n.ends_with("Long") ? 12.f : 6.f;
        else if (n == "lavaFireBall") spawn(LavaBall,x,y);
        else if (n.starts_with("platform")) {
            auto& a = spawn(Platform,x,y-16,n == "platformCloud");
            a.radius = float(m.size ? m.size : 6)*8;
            a.motion = m.motion;
        }
    }
    if (endpoint == -2) {
        for (auto const& m : room.markers) if (m.name == "halfwayPoint") { entryX = m.x(); entryY = m.y(); }
    }
    if (entryX > 0) {
        player.x = entryX;
        player.y = entryY;
        player.immune = 90;
    }
    for (int i=0; i<int(room.cells.size()); ++i) {
        auto& c = room.cells[i];
        if (c.art.starts_with("flagPoleTop")) goal = (i%room.columns)*32.f + 16;
    }
    camera = clamp(player.x-128,0.f,room.columns*32.f-width);
}

void Game::start() {
    checkpoint = 0;
    checkpointRoom = 'a';
    if (midway) {
        for (auto const& a : areas) if (a.stage == stage)
            for (auto const& m : a.markers) if (m.name == "halfwayPoint") checkpointRoom = a.id;
    }
    enterRoom(checkpointRoom,midway ? -2 : 0);
    timer = room.time*24;
    page(Screen::Ready);
}

void Game::collect() {
    score += 200;
    sound(54);
    if (++coins == 100) { coins = 0; ++lives; sound(57); }
}

void Game::loseLife() {
    if (screen != Screen::Playing) return;
    page(Screen::Dead);
    player.vy = -10;
    player.star = player.immune = 0;
    constexpr int death[] = {103,133,115,112,142,151};
    sound(death[hero]);
}

void Game::damage() {
    if (player.immune || player.star || screen != Screen::Playing) return;
    if (!player.power) { loseLife(); return; }
    --player.power;
    player.immune = 120;
    sound(hero == Simon ? 166 : 59);
}

void Game::win() {
    if (screen != Screen::Playing) return;
    page(Screen::Clear);
    score += player.y < 160 ? 5000 : player.y < 288 ? 2000 : 500;
    constexpr int clear[] = {106,102,99,114,109,111};
    sound(stage%4 == 3 ? 107 : clear[hero]);
    unlocked = std::max(unlocked,std::min(stage+1,31));
}

int Game::music() const {
    if (mute) return 0;
    if (screen == Screen::Title) return 51;
    if (screen == Screen::Select) return 68;
    if (screen == Screen::Ending) return 69;
    if (screen != Screen::Playing) return 0;
    if (player.star) return timer < 2400 ? 71 : 72;
    int index = water() ? 3 : room.music == "dungeon" ? 2 : room.music == "underGround" ? 1 : 0;
    constexpr int songs[][4] = {{51,81,77,82},{74,75,73,76},{65,66,64,67},
                                {94,96,93,97},{85,87,84,88},{90,91,89,92}};
    constexpr int fast[] = {79,80,78,83};
    return hero == Mario && timer < 2400 ? fast[index] : songs[hero][index];
}

Cell* Game::at(int col, int row) {
    if (col < 0 || row < 0 || col >= room.columns || row >= 15) return nullptr;
    return &room.cells[row*room.columns+col];
}

bool Game::solid(int col, int row) const {
    if (col < 0 || col >= room.columns) return true;
    if (row < 0 || row >= 15) return false;
    auto type = room.cells[row*room.columns+col].type;
    return type != Block::Empty && type != Block::Decor && type != Block::Lava && type != Block::Hidden;
}

void Game::hit(int col, int row) {
    auto c = at(col,row);
    if (!c || c->bump) return;
    if (c->type != Block::Brick && c->type != Block::Question && c->type != Block::Hidden) return;
    c->bump = 10;
    float x = col*32.f+16, y = row*32.f;
    for (auto& a : actors) if (abs(a.x-x)<29 && abs(a.y-y)<6 && a.kind <= Spiny) hurt(a,1);
    if (c->type == Block::Brick && c->item.empty()) {
        if (player.power || hero != Mario) {
            *c = {};
            sound(52);
            score += 50;
            for (int i=0; i<4; ++i) {
                auto& a = spawn(Debris,x,y+8);
                a.vx = i%2 ? 3.f : -3.f;
                a.vy = i<2 ? -9.f : -5.f;
            }
        } else sound(55);
        return;
    }
    if (c->hits) --c->hits;
    else c->type = Block::Used;
    if (c->item.starts_with("vine")) {
        vineX = x; vineBase = y; vineDest = c->item.back(); sound(131);
    } else if (c->item.empty() || c->item.starts_with("coin")) {
        collect();
        spawn(Points,x,y).vy = -8;
    } else {
        Kind kind = c->item == "star" ? Star : c->item.starts_with("mushroomGreen") ? Life :
                    player.power ? Flower : Mushroom;
        auto& a = spawn(kind,x,y+30);
        a.delay = 15;
        a.vx = kind == Flower ? 0.f : 2.f;
        sound(128);
    }
}

// Coordinates refer to the center of the feet. Sweep each axis separately.
bool Game::move(Body& b, float half, float h, bool main) {
    bool wall = false;
    float nx = b.x+b.vx;
    int col = grid(nx+(b.vx>0 ? half-.01f : -half));
    for (int j=grid(b.y-h+.1f); b.vx && j<=grid(b.y-.1f); ++j) if (solid(col,j)) {
        nx = b.vx>0 ? col*32.f-half : (col+1)*32.f+half;
        wall = true;
        break;
    }
    b.x = nx;
    b.grounded = false;
    float ny = b.y+b.vy;
    int row = grid(b.vy<0 ? ny-h : ny);
    int left = grid(nx-half+.1f), right = grid(nx+half-.1f);
    int center = grid(nx);
    for (int col2 : {center,left,right}) {
        auto c = at(col2,row);
        if (!solid(col2,row) && !(main && b.vy<0 && c && c->type == Block::Hidden && b.y-h >= (row+1)*tile)) continue;
        if (b.vy >= 0) {
            ny = row*32.f;
            b.vy = 0;
            b.grounded = true;
            if (main && c && c->type == Block::Spring) { b.vy = -17; b.grounded = false; sound(62); }
        } else {
            ny = (row+1)*32.f+h;
            if (main) hit(col2,row);
            b.vy = 0;
        }
        break;
    }
    b.y = ny;
    return wall;
}

void Game::shoot(Weapon type, float x, float y, float vx, float vy, int damage, int life) {
    shots.push_back({{x,y,vx,vy},type,0,damage,life});
}

void Game::fire(Input in) {
    auto& p = player;
    if (p.cooldown || p.climbing) return;
    float dir = float(p.face), x = p.x+dir*17, y = p.y-p.h*.59f;
    bool special = in.special && !previous.special;
    p.throwing = special;
    switch (hero) {
    case Mario:
        if (p.power < 2 || !in.attack || previous.attack) return;
        shoot(Weapon::Fire,x,y,dir*7,2);
        sound(61);
        break;
    case Link:
        if (special) {
            shoot(Weapon::Boomerang,x,y,dir*7,in.up ? -3.f : 0.f,2);
            sound(132);
        } else {
            if (!in.attack) return;
            if (p.power == 2) { shoot(Weapon::Sword,x,y,dir*8,0,2); sound(136); }
            else sound(137);
        }
        break;
    case Bill: {
        if (!in.attack) return;
        float vx = in.up && !in.left && !in.right ? 0.f : dir*10;
        float vy = in.up ? -10.f : in.down && !p.grounded ? 10.f : 0.f;
        if (!vx) x = p.x;
        shoot(Weapon::Bullet,x,y,vx,vy);
        if (p.power == 2) for (int j : {-1,1})
            shoot(Weapon::Bullet,x,y,vx+j*vy*.3f,vy-j*vx*.3f);
        sound(p.power == 2 ? 122 : p.power ? 118 : 119);
        break;
    }
    case Simon:
        if (special) { shoot(Weapon::WhipAxe,x,y,dir*4,-10,3); sound(161); }
        else {
            if (!in.attack) return;
            sound(p.power == 2 ? 162 : 167);
        }
        break;
    case Mega: {
        bool charged = !in.attack && p.charge >= 35;
        if (!charged && (!in.attack || previous.attack)) return;
        shoot(Weapon::Plasma,x,y,dir*9,0,charged ? 5 : p.power == 2 ? 2 : 1);
        sound(charged ? 140 : 146);
        break;
    }
    case Samus:
        if (!in.attack && !special) return;
        if (p.crouch || special) {
            shoot(Weapon::Bomb,p.x,p.y-10,0,0,3,48);
            sound(149);
        } else {
            shoot(Weapon::Beam,in.up ? p.x : x,y,in.up ? 0.f : dir*9,in.up ? -9.f : 0.f,
                  p.power == 2 ? 3 : 1,p.power ? 60 : 19);
            sound(p.power == 2 ? 160 : p.power ? 155 : 158);
        }
        break;
    }
    p.attack = hero == Simon ? 18 : 11;
    p.cooldown = hero == Bill ? (p.power ? 5 : 9) : hero == Simon ? 23 : hero == Mega ? 7 : 13;
}

void Game::updatePlayer(Input in) {
    auto& p = player;
    for (auto v : {&p.immune,&p.star,&p.cooldown,&p.attack,&p.slide,&p.buffer,&p.grace}) if (*v) --*v;
    int axis = int(in.right)-int(in.left);
    bool jump = in.jump && !previous.jump;
    if (p.grounded) { p.grace = 5; p.doubleJump = false; }
    if (jump) p.buffer = 6;
    if (axis && !p.slide) p.face = axis;
    if (vineX && abs(p.x-vineX)<25 && in.up && p.y<=vineBase+8) p.climbing = true;
    if (p.climbing) {
        if (jump || axis) p.climbing = false;
        else {
            p.x = vineX;
            p.vx = p.vy = 0;
            p.y = std::min(vineBase,p.y+3*(int(in.down)-int(in.up)));
            if (p.y<24 && vineDest >= 'a') enterRoom(vineDest);
            return;
        }
    }
    if (hero == Mega && p.grounded && in.down && jump) { p.slide = 24; p.buffer = 0; }
    p.crouch = p.slide || (in.down && p.grounded && hero != Link && hero != Mega);
    float stand = hero == Mario ? (p.power ? 60.f : 30.f) : hero == Link ? 30.f : hero == Mega ? 46.f : 60.f;
    if (!p.crouch && stand>p.h && (solid(grid(p.x-11),grid(p.y-stand)) || solid(grid(p.x+11),grid(p.y-stand))))
        p.crouch = true;
    p.h = p.crouch ? 30.f : stand;
    bool swim = water();
    float speed = swim ? 3.2f : hero == Mario ? (in.attack ? 5.6f : 3.5f) : 4.5f;
    if (p.crouch && hero != Samus) axis = 0;
    float accel = hero == Mario ? (axis ? .32f : .44f) : .76f;
    p.vx += clamp(axis*speed-p.vx,-accel,accel);
    if (p.slide) p.vx = 6.f*p.face;
    if (p.buffer && (swim || p.grace || (hero == Simon && !p.doubleJump))) {
        if (!p.grace) p.doubleJump = true;
        p.buffer = p.grace = 0;
        p.vy = swim ? -5.f : hero == Simon ? -11.8f : -12.7f;
        p.grounded = false;
        sound(hero == Samus ? 153 : p.power ? 138 : 62);
    }
    p.vy = std::min(p.vy+(swim ? .22f : p.vy<0 && !in.jump ? .95f : .51f),swim ? 4.f : 13.f);
    float oldY = p.y;
    if (move(p,12,p.h,true)) p.vx = 0;
    p.x = clamp(p.x,camera+12,room.columns*32.f-12);
    if (p.y < 0 || (swim && p.y < p.h+32)) { p.y = swim ? p.h+32 : 0; p.vy = 0; }
    for (auto& a : actors) {
        if (a.kind != Platform || a.removed || abs(p.x-a.x)>a.radius+10 || p.vy<0) continue;
        if (oldY <= a.y+4 && p.y >= a.y-1) {
            p.y = a.y;
            p.grounded = true;
            p.vy = 0;
            if (a.motion == "stepFall" || a.motion == "pully" || a.variant) a.active = true;
        }
    }
    p.aiming = in.up;
    p.downStab = hero == Link && in.down && !p.grounded;
    p.upStab = hero == Link && in.up && !p.grounded;
    fire(in);
    if (hero == Mega && in.attack) {
        if (++p.charge == 35) sound(141);
    } else p.charge = 0;
    camera = std::max(camera,std::min(p.x-214,room.columns*32.f-width));
    if (checkpoint && room.id == checkpointRoom && p.x>=checkpoint) midway = true;
}

void Game::hurt(Actor& a, int amount) {
    if (a.removed || a.immunity || a.kind > FlyingFish) return;
    a.hp -= amount;
    if (a.hp>0) { a.immunity = 9; sound(121); return; }
    a.removed = true;
    score += a.kind == Bowser ? 5000 : 100;
    sound(a.kind == Bowser ? 123 : 56);
    spawn(Spark,a.x,a.y-16);
}

void Game::updateShots() {
    auto& p = player;
    for (auto& s : shots) {
        using enum Weapon;
        ++s.age;
        --s.life;
        if (s.kind == WhipAxe || s.kind == Hammer) s.vy += .38f;
        if (s.kind == Boomerang && s.age>24) {
            float dx = p.x-s.x, dy = p.y-p.h*.5f-s.y;
            float d = std::hypot(dx,dy);
            if (d<12) { s.life = 0; continue; }
            s.vx = dx*9/d; s.vy = dy*9/d;
        }
        if (s.kind == Fire) {
            s.vy = std::min(s.vy+.55f,9.f);
            if (move(s,6,10)) s.life = 0;
            if (s.grounded) s.vy = -6;
        } else {
            s.x += s.vx;
            s.y += s.vy;
        }
        if (s.kind == Hammer || s.kind == Flame) {
            if (abs(s.x-p.x)<22 && abs(s.y-p.y+p.h/2)<p.h/2+8) { damage(); s.life = 0; }
            continue;
        }
        if (s.kind == Bomb) {
            if (s.life>6) continue;
            if (s.life == 6) {
                sound(148);
                if (abs(p.x-s.x)<46 && abs(p.y-s.y)<50) p.vy = -13;
                for (int i=-1;i<=1;++i) for (int j=-1;j<=1;++j) hit(grid(s.x)+i,grid(s.y)+j);
            }
        }
        if ((s.kind == Plasma || s.kind == Beam || s.kind == Bullet || s.kind == Sword)
            && solid(grid(s.x),grid(s.y))) {
            hit(grid(s.x),grid(s.y));
            if (s.damage<3) { s.life = 0; continue; }
        }
        float radius = s.kind == Bomb ? 34.f : s.damage>2 ? 16.f : 6.f;
        for (auto& a : actors) {
            if (a.removed || a.kind>FlyingFish || a.immunity || abs(s.x-a.x)>radius+16 ||
                abs(s.y-a.y+18)>radius+20 || (a.kind == Plant && a.y>a.startY+32)) continue;
            hurt(a,s.damage);
            if (s.kind != Boomerang && s.kind != Bomb && s.damage<3) { s.life = 0; break; }
        }
    }
    std::erase_if(shots,[&](auto& s) { return s.life<=0 || s.x<camera-80 || s.x>camera+620 || s.y>540; });
}

void Game::updateActors(Input in) {
    auto& p = player;
    for (size_t i=0, count=actors.size(); i<count; ++i) {
        auto& a = actors[i];
        if (a.removed || a.x>camera+580 || a.x<camera-100) continue;
        ++a.age;
        if (a.immunity) --a.immunity;
        if (a.delay) { --a.delay; a.y -= 2; continue; }
        auto walk = [&] {
            a.vy = std::min(a.vy+.48f,12.f);
            if (move(a,13,28)) a.vx = -a.vx;
            if (a.y>528) a.removed = true;
        };
        float phase = a.age*.036f;
        switch (a.kind) {
        case Platform: {
            bool riding = p.grounded && abs(p.y-a.y)<2 && abs(p.x-a.x)<a.radius+10;
            float x = a.x, y = a.y;
            if (a.variant) { if (a.active) a.x += 3; }
            else if (a.motion == "waveHorizontal") a.x = a.startX+std::sin(phase)*76;
            else if (a.motion == "waveVertical") a.y = a.startY+std::sin(phase)*86;
            else if (a.motion == "constantRise" || a.motion == "constantFall") {
                a.y += a.motion == "constantRise" ? -2.f : 2.f;
                if (a.y<0) a.y += 512;
                if (a.y>512) a.y -= 512;
            } else if (a.active) a.y += a.motion == "pully" ? 1.2f : 2.5f;
            if (riding && abs(a.y-y)<10) {
                if (!solid(grid(p.x+a.x-x+(a.x>x ? 12 : -12)),grid(p.y-4))) p.x += a.x-x;
                if (!solid(grid(p.x),grid(a.y-p.h))) p.y = a.y;
            }
            continue;
        }
        case Bar:
            for (int j=1; j<int(a.radius); ++j) {
                float dx = std::sin(phase)*j*16*a.variant, dy = std::cos(phase)*j*16;
                if (abs(p.x-a.x-dx)<17 && abs(p.y-p.h/2-a.y-dy)<p.h/2+5) damage();
            }
            continue;
        case LavaBall:
            a.y = a.startY - 190*std::max(0.f,std::sin(phase));
            if (abs(p.x-a.x)<23 && abs(p.y-p.h/2-a.y)<p.h/2+12) damage();
            continue;
        case Flat: case Spark: case Points: case Debris:
            a.y += a.vy; a.x += a.vx;
            if (a.kind == Points || a.kind == Debris) a.vy += .6f;
            if (a.age > (a.kind == Debris ? 50 : a.kind == Points ? 24 : 12)) a.removed = true;
            continue;
        case Coin: case Axe: case Flower: break;
        case Mushroom: case Life: case Star:
            if (a.kind == Star && a.grounded) a.vy = -8;
            walk();
            break;
        case Plant:
            a.y = a.startY + clamp(24+std::cos(phase)*70,0.f,48.f);
            if (abs(p.x-a.x)<46 && a.y>a.startY+35) a.age = 0;
            if (a.y>a.startY+34) continue;
            break;
        case Wing:
            if (a.variant==1 || !a.motion.empty()) {
                if (a.motion.empty()) a.y = a.startY + std::sin(phase)*90;
                else a.x = a.startX + std::sin(phase)*80;
            } else { if (a.grounded) a.vy = -7; walk(); }
            break;
        case Fish: case Squid:
            a.x -= a.kind == Fish ? 1.6f : .9f;
            a.y = clamp(a.startY+std::sin(phase)*(a.kind == Fish ? 45 : 98),70.f,448.f);
            break;
        case Bullet: a.x += a.vx; break;
        case FlyingFish:
            a.x += a.vx;
            a.y += a.vy;
            a.vy += .31f;
            if (a.y>530) a.removed = true;
            break;
        case Cloud:
            a.x = camera+260+std::sin(phase*.6f)*162;
            if (a.age%120 == 0) spawn(Spiny,a.x,a.y).vy = -4;
            break;
        case HammerBro: case Bowser: {
            bool boss = a.kind == Bowser;
            a.x = a.startX + std::sin(phase)*(boss ? 60 : 26);
            a.y = a.startY - std::max(0.f,std::sin(phase*.9f))*65;
            if ((!boss || a.variant) && a.age%100<42 && a.age%14==0)
                shoot(Weapon::Hammer,a.x,a.y-48,p.x<a.x ? -3.f : 3.f,-9);
            if (boss && a.age%100==30) { shoot(Weapon::Flame,a.x,a.y-32,-4,0,1,150); sound(124); }
            break;
        }
        case Shell:
            if (a.vx) for (auto& other : actors)
                if (&a!=&other && other.kind<=Spiny && !other.removed &&
                    abs(other.x-a.x)<29 && abs(other.y-a.y)<30) {
                    hurt(other,5);
                    break;
                }
            walk();
            break;
        default:
            if (a.kind == Koopa && a.variant == 1 && a.grounded &&
                !solid(grid(a.x+(a.vx>0 ? 16 : -16)),grid(a.y+1))) a.vx = -a.vx;
            walk();
        }
        if (a.removed || a.immunity) continue;
        float dx = a.x-p.x, dy = p.y-a.y;
        float h = a.kind == Bowser ? 58.f : a.kind == Plant || a.kind == HammerBro ? 42.f : 29.f;
        if (a.kind <= FlyingFish && (hero == Link || hero == Simon)) {
            bool swing = p.attack && !p.throwing && (hero == Link || p.attack<=9);
            float reach = hero == Simon ? 86.f+p.power*16 : 49.f;
            if ((swing && dx*p.face>=-6 && abs(dx)<reach && abs(dy-p.h*.5f+h*.5f)<h*.5f+14) ||
                (abs(dx)<22 && ((p.downStab && dy<0 && dy>-h-26) || (p.upStab && dy>0 && dy<p.h+24)))) {
                hurt(a,2+p.power);
                if (p.downStab) p.vy = -10;
                continue;
            }
        }
        if (abs(dx)>(a.kind == Bowser ? 36 : 24) || dy<=-h || dy>=p.h) continue;
        if (a.kind == Axe) {
            bridgeDown = true;
            sound(125);
            for (auto& c : room.cells) if (c.type == Block::Bridge) c = {};
            for (auto& enemy : actors) if (enemy.kind == Bowser) hurt(enemy,99);
            a.removed = true;
            win();
        } else if (a.kind>=Coin && a.kind<=Star) {
            if (a.kind == Coin) collect();
            else {
                score += 1000;
                if (a.kind == Life) { ++lives; sound(57); }
                else if (a.kind == Star) { p.star = 600; sound(60); }
                else { p.power = std::min(2,p.power+1); sound(60); }
            }
            a.removed = true;
        } else if (p.star) hurt(a,99);
        else if (a.kind == Shell && !a.vx) {
            a.vx = dx>0 ? 8.f : -8.f;
            a.immunity = 12;
            sound(56);
        } else if (p.vy>0 && dy < -h+16 && a.kind!=Plant && a.kind!=Spiny && a.kind!=Bowser && !water()) {
            p.vy = in.jump ? -11.f : -7.f;
            p.grounded = false;
            score += 100;
            sound(130);
            if (a.kind == Wing) a.kind = Koopa;
            else if (a.kind == Koopa || a.kind == Beetle || a.kind == Shell) {
                if (a.kind == Beetle) a.variant += 3;
                a.kind = Shell;
                a.vx = 0;
            } else { a.kind = Flat; a.vx = a.vy = 0; a.age = 0; }
            a.immunity = 8;
        } else damage();
    }
    std::erase_if(actors,[&](auto const& a) { return a.removed || a.x<camera-100; });
}

void Game::triggers(Input in) {
    auto& p = player;
    if (auto c = at(grid(p.x),grid(p.y-2)); c && c->type == Block::Lava) loseLife();
    if (screen != Screen::Playing) return;
    if (p.y>528) {
        for (auto const& m : room.markers) if (m.name == "vineTransferPit") {
            enterRoom(m.dest.front(),-1);
            return;
        }
        loseLife();
        return;
    }
    if (p.x>=goal-8 && goal < room.columns*32 && stage%4 != 3) { win(); return; }
    string current;
    float last = -1;
    for (auto const& m : room.markers) {
        auto const& n = m.name;
        if (m.x()<=p.x && m.x()>last && (n.starts_with("spawn") || n.starts_with("lakitu") ||
            n.starts_with("flyingCheep") || n == "bowserFireBallStart")) {
            last = m.x();
            current = n.ends_with("End") ? "" : n;
        }
        if (abs(m.x()-p.x)>40) continue;
        bool vertical = n == "pipeTransporterGlobalVert" && in.down && p.grounded &&
                        abs(m.x()-p.x)<22 && abs(m.y()-32-p.y)<4;
        bool horizontal = n == "pipeTransporterGlobalHorz" && in.right &&
                          abs(m.x()-p.x)<34 && abs(m.y()-p.y)<34;
        if (vertical || horizontal) {
            sound(59);
            if (m.dest.size() == 3) {
                stage = levelNumber(m.dest);
                unlocked = std::max(stage,unlocked);
                midway = false;
                start();
            } else {
                char dest = m.dest == "0" ? room.id : m.dest.at(0);
                enterRoom(dest,m.number);
            }
            return;
        }
        if (n.starts_with("teleporter") && p.x>=m.x() && p.x<m.x()+8) {
            if (n == "teleporterCheckPoint" && abs(p.y-m.y())<40) maze |= 1<<m.number;
            if (n.starts_with("teleporterStart") && (stage == 31 || (maze & (1<<m.number)))) {
                for (auto const& target : room.markers)
                    if (target.name == "teleporterEnd" && target.number == m.number) {
                        float x = target.x()+10, y = target.y();
                        if (x<p.x) enterRoom(room.id);
                        p.x = x; p.y = y; p.vy = 0;
                        camera = std::max(0.f,x-214);
                        maze = 0;
                        return;
                    }
            }
        }
    }
    if (zone != current) {
        if (zone == "lakituStart") for (auto& a : actors) if (a.kind == Cloud) a.removed = true;
        zone = current;
        nextSpawn = 0;
    }
    if (!zone.empty() && --nextSpawn<=0) {
        nextSpawn = 105;
        if (zone == "lakituStart") {
            spawn(Cloud,camera+460,105);
            nextSpawn = 10000;
        } else if (zone == "flyingCheepStart") {
            auto& a = spawn(FlyingFish,p.x+80+(frame*71)%245,492);
            a.vx = -2; a.vy = -12-(frame%4);
            nextSpawn = 48;
        } else if (zone == "bowserFireBallStart") {
            shoot(Weapon::Flame,camera+530,270+frame%110,-4,0,1,150);
            sound(124);
        } else {
            spawn(Bullet,camera+528,150+frame%230,zone.find("Gray")!=string::npos).vx = -4;
            sound(53);
        }
    }
    if (--nextShot<=0) {
        nextShot = 30;
        for (int i=grid(camera); i<=grid(camera+width); ++i) for (int j=0;j<15;++j) {
            auto c = at(i,j);
            if (c && c->type == Block::Cannon && abs(i*32+16-p.x)>96) {
                float x = i*32.f+16;
                spawn(Bullet,x,j*32.f+30).vx = x<p.x ? 4.f : -4.f;
                sound(53);
                nextShot = 100;
                return;
            }
        }
    }
}

void Game::tick(Input in) {
    ++ticks;
    ++frame;
    bool ok = (in.jump && !previous.jump) || (in.enter && !previous.enter);
    bool back = in.back && !previous.back;
    bool pause = (in.pause && !previous.pause) || (in.enter && !previous.enter);
    int dx = int(in.right && !previous.right)-int(in.left && !previous.left);
    int dy = int(in.down && !previous.down)-int(in.up && !previous.up);
    switch (screen) {
    case Screen::Title:
        if (back) quit = true;
        if (dx && unlocked) { stage = (stage+dx+unlocked+1)%(unlocked+1); sound(126); }
        if (ok) {
            lives = 3; score = coins = 0; midway = false; player = {};
            page(Screen::Select); sound(105);
        }
        break;
    case Screen::Select:
        if (back) { page(Screen::Title); break; }
        if (dx || dy) { hero = Hero((hero+dx+dy*3+6)%6); sound(126); }
        if (ok) {
            constexpr int intro[] = {104,101,98,113,108,110};
            sound(intro[hero]);
            start();
        }
        break;
    case Screen::Ready:
        if (ok || frame>=85) page(Screen::Playing);
        break;
    case Screen::Playing:
        if (back || pause) { page(Screen::Paused); sound(58); break; }
        if (--timer == 2400) sound(70);
        if (timer<=0) { loseLife(); break; }
        for (int i=grid(camera); i<=grid(camera+width); ++i)
            for (int j=0;j<15;++j) if (auto c = at(i,j); c && c->bump) --c->bump;
        if (room.music == "intro") { in = {}; in.right = true; }
        updatePlayer(in);
        triggers(in);
        if (screen == Screen::Playing) { updateShots(); updateActors(in); }
        break;
    case Screen::Paused:
        if (back) { page(Screen::Title); break; }
        if (dy) { menu = (menu+dy+3)%3; sound(126); }
        if (ok || pause) {
            if (menu == 0) page(Screen::Playing);
            else if (menu == 1) { player = {}; page(Screen::Select); }
            else page(Screen::Title);
            sound(58);
        }
        break;
    case Screen::Dead:
        if (frame>18) { player.y += player.vy; player.vy += .44f; }
        if (frame>112 || (frame>40 && ok)) {
            player = {};
            if (--lives<=0) { page(Screen::Over); sound(100); }
            else page(Screen::Select);
        }
        break;
    case Screen::Clear:
        if (!bridgeDown) {
            if (player.y<384) player.y += 4;
            else if (player.x<goal+211) {
                player.x += 2;
                player.y = player.x>goal+31 ? 416.f : 384.f;
                camera = std::min(room.columns*32.f-width,std::max(camera,player.x-290));
            }
        }
        if (timer>0) { score += 50; timer = std::max(0,timer-24); }
        if (frame>235 || (frame>50 && ok)) {
            score += 50*((timer+23)/24);
            midway = false;
            player.star = 0;
            if (stage == 31) page(Screen::Ending);
            else { ++stage; page(Screen::Select); }
        }
        break;
    case Screen::Over: case Screen::Ending:
        if (ok || back) { stage = 0; page(Screen::Title); }
        break;
    }
    previous = in;
}
}


