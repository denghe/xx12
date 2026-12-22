
#include "game.h"
#include "swf_geometry.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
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
            c.shift = s.find("&&shiftRight") != string::npos;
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
    a.id = ++actorId;
    // HealthValue.as, Enemy.overwriteInitialStats. Bowser calls super()
    // before setting throwHammers. Projector 6-4 confirms 600, not 900.
    switch (kind) {
    case Goomba: case Spiny: a.hp = 100; break;
    case Wing: case Koopa: a.hp = 125; break;
    case Shell: a.hp = variant>=3 ? 160 : 125; break;
    case Beetle: a.hp = 160; break;
    case Fish: case Plant: a.hp = 75; break;
    case FlyingFish: a.hp = 50; break;
    case Squid: a.hp = 175; break;
    case HammerBro: case Cloud: a.hp = 200; break;
    case Bowser: a.hp = hero==Mario ? 5*250 : 600; break;
    default: break; // BulletBill is armored and inherits the zero default.
    }
    a.startX = a.x = x;
    a.startY = a.y = y;
    a.variant = variant;
    a.vx = -65.f/60;
    if (kind==Squid) { a.vx = 0; a.vy = 80.f/60; a.wait = 12; }
    if (kind==HammerBro || kind==Bowser) {
        a.vx = kind==Bowser ? -30.f/60 : 30.f/60;
        a.jumpWait = kind==Bowser ? 60 : std::uniform_int_distribution<int>(36,120)(rng);
    }
    return a;
}

void Game::enterRoom(char id, int endpoint) {
    auto it = std::find_if(areas.begin(),areas.end(),[&](Area const& a) { return a.stage == stage && a.id == id; });
    if (it == areas.end()) throw std::runtime_error("Unknown area");
    room = *it;
    pipe = {};
    auto power = player.power, star = player.star;
    player = {};
    player.power = power;
    player.star = star;
    actors.clear();
    shots.clear();
    actorId = thrustReset = 0;
    swingId = 1;
    goal = room.columns*32.f;
    exitX = exitY = 0;
    zone.clear();
    wave = maze = nextShot = nextSpawn = 0;
    bridgeDown = false;
    flagY = flagTop;
    flagScore = conversionTicks = castleTicks = fireworks = 0;
    playerHidden = false;
    bridgeLeft = float(room.columns*32);
    bridgeRight = 0;
    vineX = vineBase = 0;
    vineDest = 0;
    float entryX = 0, entryY = 0;
    for (auto const& m : room.markers) {
        auto const& n = m.name;
        float x = m.x(), y = m.y();
        if (n == "playerStart") { player.x = x; player.y = y; }
        else if (n == "halfwayPoint") { checkpoint = x; checkpointRoom = id; }
        else if (n == "levelExit") { exitX = x; exitY = y; }
        else if ((n == "pipeTransporterGlobalVertEnd" && endpoint > 0 && m.number == endpoint)
                 || (n == "vineEnd" && endpoint == -1) || (n == "halfwayPoint" && endpoint == -2)) {
            entryX = x;
            entryY = y + (endpoint > 0 ? swf::pipeVertical.top : 0.f);
        }
        else if (n.starts_with("coin")) spawn(Coin,x,y,n == "coinWater" ? 1 : n == "coinGray" ? 2 : n == "coinBlue" ? 3 : 0);
        else if (n.starts_with("enemyGoomba")) spawn(Goomba,x,y,color(n));
        else if (n.starts_with("enemyKoopa") || n.starts_with("enemyWinged")) {
            auto& a = spawn(n.starts_with("enemyWinged") ? Wing : Koopa,x,y,n.ends_with("Red") ? 1 : n.ends_with("Blue") ? 2 : 0);
            if (n.find("Horizontal") != string::npos) { a.motion = "horizontal"; a.vy = -25.f/60; }
        }
        else if (n.starts_with("enemyBeetle")) spawn(Beetle,x,y,color(n));
        else if (n.starts_with("enemyPiranha")) spawn(Plant,x,y,color(n)).y += 46;
        else if (n.starts_with("enemyHamBro")) spawn(HammerBro,x,y,color(n));
        else if (n.starts_with("enemyBowser")) spawn(Bowser,x,y,n.ends_with("Hammer"));
        else if (n.starts_with("enemyCheep")) {
            // Cheep.calcColor/calcMovement/calcPosition randomize "green".
            bool gray = std::bernoulli_distribution{}(rng);
            bool wave = std::bernoulli_distribution{}(rng);
            std::uniform_int_distribution<int> offset(-2,2);
            x += offset(rng)*32.f;
            y = clamp(y+offset(rng)*32.f,128.f,384.f);
            auto& fish = spawn(Fish,x,y,gray ? 2 : 0);
            fish.vx = gray ? -50.f/60 : -100.f/60;
            fish.vy = wave ? -20.f/60 : 0;
        }
        else if (n == "enemyBloopa") spawn(Squid,x,y);
        else if (n == "bowserAxe") spawn(Axe,x,y);
        else if (n.starts_with("fireBar")) spawn(Bar,x,y-16,n.starts_with("fireBarLeft") ? -1 : 1).radius = n.ends_with("Long") ? 12.f : 6.f;
        else if (n == "lavaFireBall") spawn(LavaBall,x,480+16).wait = 45;
        else if (n.starts_with("platform")) {
            auto& a = spawn(Platform,x,y-32,n == "platformCloud");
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
        if (endpoint>0) {
            // Character.exitPipeVert uses DisplayObject.height, not hHeight.
            // Stand heights measured on the projector at all three pStates.
            constexpr int heights[] = {32,32,70,60,48,66};
            pipe.phase = PipePhase::Up;
            pipe.edge = entryY;
            player.h = -(hero==Mario && power ? swf::bigMario[0] : swf::standing[hero]).top;
            player.y += hero==Mario && power ? 64 : heights[hero];
            sound(59);
        } else player.immune = 90;
    }
    for (int i=0; i<int(room.cells.size()); ++i) {
        auto& c = room.cells[i];
        if (c.type==Block::Bridge) {
            float x = (i%room.columns)*32.f;
            bridgeLeft = std::min(bridgeLeft,x+96);
            bridgeRight = std::max(bridgeRight,x+32);
        }
        if (c.art.starts_with("flagPoleTop")) goal = (i%room.columns)*32.f + 16;
    }
    camera = clamp(player.x-width*.5f,0.f,room.columns*32.f-width);
}

void Game::start() {
    checkpoint = 0;
    checkpointRoom = 'a';
    if (midway) {
        for (auto const& a : areas) if (a.stage == stage)
            for (auto const& m : a.markers) if (m.name == "halfwayPoint") checkpointRoom = a.id;
    }
    enterRoom(checkpointRoom,midway ? -2 : 0);
    timer = room.time*117; // 390 ms at 60 Hz, stored in fifths of a tick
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
    player.vx = hero==Bill || hero==Simon ? -player.face*150.f/60 : 0;
    player.vy = hero==Mario ? -500.f/60 : hero==Bill ? -300.f/60 : hero==Simon ? -200.f/60 : 0;
    player.grounded = false;
    if (hero==Link) player.face = 1;
    player.transform = 0;
    player.star = player.immune = 0;
    constexpr int death[] = {103,133,115,166,142,151};
    sound(death[hero]);
}

void Game::damage() {
    if (pipe) return;
    if (player.immune || player.star || player.transform || screen != Screen::Playing) return;
    if (!player.power) { loseLife(); return; }
    player.previousPower = player.power;
    player.power = 0;
    player.transform = -60; // Character.freezeTmrDur, then noDamageTmrDur
    player.immune = 150;
    sound(hero == Simon ? 166 : 59);
}

void Game::flagTouch() {
    // FlagPole.touchPlayer uses the midpoint before changing the player's pose.
    float fraction = (poleBase-player.y+player.h*.5f)/poleHeight;
    flagScore = fraction>=.9f ? 5000 : fraction>=.65f ? 2000 : fraction>=.4f ? 800 : fraction>=.2f ? 400 : 100;
    score += flagScore;
    auto power = player.power;
    auto y = player.y;
    player = {};
    player.power = power;
    player.y = y;
    player.x = goal-(hero==Simon ? 20 : hero==Samus ? 15 : 0);
    player.vy = dropStep;
    player.climbing = true;
    player.animate(hero);
    camera = clamp(player.x-width/2,0.f,room.columns*32.f-width);
    std::erase_if(actors,[](Actor const& a) { return a.kind<=FlyingFish; });
    shots.clear();
    sound(127);
    page(Screen::Clear);
}

void Game::updateFlagExit() {
    auto& p = player;
    auto bounds = hero==Mario && p.power ? swf::bigMario[0] : swf::standing[hero];
    if (frame<=dropTicks) {
        flagY = std::min(flagBottom,flagTop+frame*dropStep);
        if (!p.grounded) move(p,-bounds.left,-bounds.top);
        // Character.updateStats keeps Link and Mega Man animating at the base.
        if (!p.grounded || hero==Link || hero==Mega) p.animate(hero);
        if (frame==dropTicks) {
            p.vy = 0;
            // Mario.stopFlagPoleSlide mirrors and locks climbStart for 300 ms.
            p.climbing = hero==Mario;
            if (hero==Mario) p.face = -1;
            else if (!p.grounded) {
                p.jumped = hero==Bill;
                p.flipping = hero==Samus;
                if (p.flipping) {
                    p.jumped = true;
                    p.flipY = height; // Samus.stopFlagPoleSlide sets flipStart to GLOB_STG_BOT
                }
            }
            if (hero!=Mario) p.animate(hero);
            p.motionAge = 0;
        }
        return;
    }
    constexpr int release = dropTicks+holdTicks;
    if (frame<release) {
        if (hero!=Mario && !p.grounded) updatePlayer({});
        return;
    }
    if (frame==release && hero==Mario) {
        p.x += 6; // Mario.FLAG_POLE_X_OFS
        p.face = 1;
        p.climbing = false;
    }
    if (frame==release+15) { // Character.MUSIC_DEL_TMR_DUR
        constexpr int clear[] = {106,102,99,114,109,111};
        sound(clear[hero]);
    }
    if (!playerHidden) {
        updatePlayer({.right=true});
        // HitTester.animObjHitTest uses inclusive HRect overlap. The exit's
        // origin is a tile to the right of the doorway in 1-1.
        constexpr auto door = swf::levelExit;
        if (p.x+bounds.right>=exitX+door.left && p.x+bounds.left<=exitX+door.right &&
            p.y>=exitY+door.top && p.y-p.h<=exitY+door.bottom) {
            playerHidden = true;
            p.vx = p.vy = 0;
            unlocked = std::max(unlocked,std::min(stage+1,31));
        }
    }
}

void Game::win() {
    if (screen != Screen::Playing) return;
    page(Screen::Clear);
    score += player.y < 160 ? 5000 : player.y < 288 ? 2000 : 500;
    sound(107);
    unlocked = std::max(unlocked,std::min(stage+1,31));
}

int Game::music() const {
    if (mute) return 0;
    if (screen == Screen::Title) return 51;
    if (screen == Screen::Select) return selection.chosen() ? 0 : 68;
    if (screen == Screen::Ending) return 69;
    if (screen != Screen::Playing) return 0;
    if (player.star>78) return timer < 11700 ? 71 : 72;
    int index = water() ? 3 : room.music == "dungeon" ? 2 : room.music == "underGround" ? 1 : 0;
    constexpr int songs[][4] = {{51,81,77,82},{74,75,73,76},{65,66,64,67},
                                {94,96,93,97},{85,87,84,88},{90,91,89,92}};
    constexpr int fast[] = {79,80,78,83};
    return hero == Mario && timer < 11700 ? fast[index] : songs[hero][index];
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

void Game::hit(int col, int row, int damage) {
    auto c = at(col,row);
    if (!c || c->bump) return;
    if (c->type != Block::Brick && c->type != Block::Question && c->type != Block::Hidden) return;
    if (damage && c->item.empty() && (c->hp-=damage)>0) return;
    // Brick.startBounce / updateGround integrate y before vy.
    // -150 px/s and 1000 px/s^2 return to the tile at tick 19.
    c->bump = 19;
    float x = col*32.f+16, y = row*32.f;
    for (size_t i=0,n=actors.size();i<n;++i) {
        auto& a = actors[i];
        if (abs(a.x-x)<29 && abs(a.y-y)<6 && a.kind<=Spiny) defeat(a,100);
    }
    if (c->type == Block::Brick && c->item.empty()) {
        if (damage || player.power || hero != Mario) {
            int variant = color(c->art);
            *c = {};
            sound(52);
            score += 50;
            for (int i=0; i<4; ++i) {
                auto& a = spawn(Debris,x+(i%2 ? 8 : -8),y+(i<2 ? 8 : 24),variant);
                a.vx = (i%2 ? 100.f : -100.f)/60;
                a.vy = (i<2 ? -600.f : -300.f)/60;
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
        spawn(Points,x,y+16).vy = -620.f/60;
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
    // The spring extends 62 px above its bottom registration point.
    if (main && b.vy>=0) for (int col2 : {center,left,right}) {
        auto c = at(col2,row+1);
        float top = row*32.f+2;
        if (c && c->type==Block::Spring && b.y<=top && ny>=top) {
            player.springCell = (row+1)*room.columns+col2;
            c->spring = 12;
            b.y = top;
            b.vy = 0;
            return wall;
        }
    }
    for (int col2 : {center,left,right}) {
        auto c = at(col2,row);
        if (!solid(col2,row) && !(main && b.vy<0 && c && c->type == Block::Hidden && b.y-h >= (row+1)*tile)) continue;
        if (b.vy >= 0) {
            ny = row*32.f;
            b.vy = 0;
            b.grounded = true;

        } else {
            // Simon.groundAbove switches to stand and refreshes hHeight before snapping.
            if (main && hero==Simon && !player.attack) player.h = h = -swf::standing[Simon].top;
            ny = (row+1)*32.f+h;
            if (main) hit(col2,row);
            // Character.groundAbove displaces the jumper down at 100 px/s.
            b.vy = main && player.jumped ? 100.f/60 : 0.f;
        }
        break;
    }
    b.y = ny;
    return wall;
}

void Game::shoot(Weapon type, float x, float y, float vx, float vy, int life) {
    shots.push_back({{x,y,vx,vy},type,0,life,player.power});
}

void Game::flame(Actor const& boss, bool offscreen) {
    int roll = std::uniform_int_distribution<int>(0,99)(rng);
    float target = boss.startY-(roll<33 ? 16 : roll<66 ? 48 : 80);
    shoot(Weapon::Flame,offscreen ? camera+width+24 : boss.x-32-24,
          offscreen ? target : boss.y-48,-160.f/60,0,240);
    shots.back().targetY = target;
    sound(124);
}

void Game::fire(Input in) {
    auto& p = player;
    if (p.cooldown || p.climbing) return;
    float dir = float(p.face);
    bool special = in.special && !previous.special;
    if ((hero==Link || hero==Simon) && p.attack) return;
    int duration = 0;
    // Projectile coordinates are relative to player.nx/ny, not the bounds
    // of the rendered image. Convert AS speeds from pixels/s to pixels/tick.
    switch (hero) {
    case Mario:
        if (p.power < 2 || !in.attack || previous.attack || p.crouch ||
            std::count_if(shots.begin(),shots.end(),[](auto& s) { return s.kind==Weapon::Fire; })>=2) return;
        shoot(Weapon::Fire,p.x+dir*10,p.y-42,dir*475/60,300.f/60);
        duration = 5;
        sound(61);
        break;
    case Link:
        if (special) {
            float speed = (p.power==2 ? 400.f : 300.f)/60;
            int vertical = int(in.down)-int(in.up);
            bool straight = vertical && !in.right && !in.left;
            if (vertical && !straight) speed /= std::numbers::sqrt2_v<float>;
            shoot(Weapon::Boomerang,p.x+(straight ? 0 : dir*13.5f),
                  p.y-32*(in.up ? 1.f : in.down ? (straight ? 0.f : .4f) : .7f),
                  straight ? 0 : dir*speed,vertical*speed);
            duration = p.grounded ? 9 : 12;
            sound(132);
        } else {
            if (!in.attack) return;
            duration = 13; // ATK_DUR plus attack-2 and attackEnd at 30 Hz
            sound(137);
        }
        break;
    case Bill: {
        // Bill.pressAtkBtn is edge-triggered. Only the machine gun repeats.
        if (!in.attack) { p.machineTime = p.machineShots = 0; return; }
        bool repeat = previous.attack;
        if (repeat) {
            if (p.power!=1) return;
            p.machineTime += 1000;
            if (p.machineTime<110*60) return;
            p.machineTime -= 110*60;
            // After six timer shots the 50 ms delay expires before the next 110 ms tick.
            if (p.machineShots==6) { p.machineShots = 0; return; }
        } else p.machineTime = p.machineShots = 0;
        float speed = (p.power==2 ? 400.f : p.power ? 380.f : 340.f)/60;
        bool flip = !p.grounded && p.jumped, fall = !p.grounded && !flip;
        int v = p.crouch ? 0 : int(in.down)-int(in.up);
        bool diag = v && p.movingAim;
        int dx = 35, dy = 45;
        if (flip) {
            dx = diag ? 19 : v ? 0 : 25;
            dy = diag ? (v<0 ? 39 : 6) : v<0 ? 45 : v>0 ? 0 : 25;
        } else if (fall) {
            dx = v && !diag ? 0 : 25;
            dy = v<0 ? (diag ? 61 : 78) : v>0 ? 26 : 45;
        } else if (p.crouch) { dx = 36; dy = 15; }
        else if (v<0) { dx = diag ? 27 : 9; dy = diag ? 69 : 93; }
        else if (diag) { dx = 30; dy = 26; }
        // Bill.pressAtkBtn fills the remaining projectile slots in this order.
        constexpr int limits[] = {4,6,10};
        int slots = limits[p.power]-int(std::count_if(shots.begin(),shots.end(),[](auto& s){ return s.kind==Weapon::Bullet; }));
        if (slots<=0) { p.machineShots = 0; return; }
        if (repeat) ++p.machineShots;
        // Bill.shoot starts TD_TMR (60 ms) before restarting SHOOT_TMR (250 ms).
        if (p.grounded) {
            p.recoilTicks = 4;
            p.recoilOffset = 2 + (!p.crouch && p.movingAim && (v || p.attack));
        }
        for (int lane : {0,1,-1,-2,2}) {
            float offset = 6.f*abs(lane);
            float spread = lane*60.f/60, diagonal = lane*50.f/60;
            float vx = diag ? dir*(speed*.75f-v*diagonal) : v ? spread : dir*speed;
            float vy = diag ? v*speed*.75f+diagonal : v ? v*speed : spread;
            shoot(Weapon::Bullet,p.x+dir*(dx-(v && !diag ? 0 : offset)),p.y-dy-v*offset,vx,vy);
            if (p.power<2 || --slots==0) break;
        }
        sound(p.power == 2 ? 122 : p.power ? 118 : 119);
        duration = 15;
        break;
    }
    case Simon:
        if (!special && !in.attack) return;
        if (!special) sound(p.power == 2 ? 162 : 167);
        duration = 21;
        break;
    case Mega: {
        if (p.slide) return;
        // 550 + 250 ms for a weak release, another 300 + 350 ms for full.
        bool charged = !in.attack && p.power && p.charge>=48;
        if (!charged && std::count_if(shots.begin(),shots.end(),[](auto& s){ return s.kind==Weapon::Plasma; })>=3) return;
        if (!charged && (!in.attack || previous.attack)) return;
        shoot(Weapon::Plasma,p.x+dir*38,p.y-(p.grounded ? 27 : 35),dir*430/60,0);
        shots.back().chargeLevel = charged ? (p.charge>=87 ? 2 : 1) : 0;
        duration = 12;
        sound(charged ? 140 : 146);
        break;
    }
    case Samus:
        if (!in.attack && !special) return;
        if (p.crouch || special) {
            shoot(Weapon::Bomb,p.x,p.y-12,0,0,144);
            sound(149);
        } else {
            float speed = (p.power==2 ? 400.f : 500.f)/60;
            shoot(Weapon::Beam,p.x+dir*(in.up ? 4 : 25),p.y-(in.up ? 72 : p.grounded ? 44 : 30),
                  in.up ? 0.f : dir*speed,in.up ? -speed : 0.f,p.power ? 60 : 12);
            if (p.power==2) {
                p.invertedWave = !p.invertedWave;
                auto& beam = shots.back();
                beam.waveCenter = in.up ? beam.x : beam.y;
                beam.waveSign = p.invertedWave ? 1 : -1;
            }
            sound(p.power == 2 ? 160 : p.power ? 155 : 158);
        }
        duration = p.grounded && !p.movingAim ? 3 : 9;
        break;
    }
    if (hero==Link || hero==Simon) ++swingId;
    p.throwing = special;
    p.attack = duration;
    p.attackAge = 0;
    p.cooldown = hero == Bill ? 0 : hero == Simon ? 23 : hero == Mega ? 7 : 13;
}

// Track animation time independently of rendering. A 115 ms interval is 69/10 ticks.
void Player::animate(Hero hero) {
    int next = climbing ? 1 : crouch ? 2 : downStab ? 3 : upStab ? 4 : flipping ? 5 :
               !grounded ? 6 : vx != 0 ? 7 : 0;
    if (next != motion) {
        motion = next;
        motionAge = walkFrame = 0;
    } else {
        ++motionAge;
        // Keep accumulated float error at 100 px/s from crossing Mario's timer boundary.
        float speed = std::round(abs(vx)*60000)/1000;
        int interval = speed<=50 ? 115 : speed<=100 ? 100 : speed<=150 ? 75 : speed<=220 ? 50 : 0;
        if (hero==Mario && next==7) {
            int period = interval ? interval*3 : 100;
            if (motionAge*50/period != (motionAge-1)*50/period) walkFrame = (walkFrame+1)%3;
        }
    }
}

void Game::updatePlayer(Input in) {
    auto& p = player;
    for (auto v : {&p.immune,&p.star,&p.cooldown,&p.attack,&p.slide,&p.buffer,&p.grace,&p.recoilTicks}) if (*v) --*v;
    if (p.springCell>=0) {
        auto& c = room.cells[p.springCell];
        p.springBoost |= in.jump && !previous.jump;
        --c.spring;
        constexpr int heights[] = {62,46,30,46};
        p.y = float((p.springCell/room.columns+1)*32-heights[(12-c.spring)/3%4]);
        if (!c.spring) {
            p.vy = (p.springBoost ? -1000.f : -500.f)/60;
            p.jumped = true;
            p.springCell = -1;
            p.springBoost = false;
            sound(62);
        }
        return;
    }
    if (p.attack) ++p.attackAge;
    if (p.paddle) p.paddle += p.paddle>0 ? -1 : 1;
    int axis = int(in.right)-int(in.left);
    p.movingAim = axis != 0;
    p.aimingDown = in.down;
    bool jump = in.jump && !previous.jump;
    if (p.grounded) { p.grace = 5; p.doubleJump = false; }
    if (jump) p.buffer = 6;
    if (axis && !p.slide && (hero!=Mario || p.grounded || water())) p.face = axis;
    if (vineX && abs(p.x-vineX)<25 && in.up && p.y<=vineBase+8) p.climbing = true;
    if (p.climbing) {
        if (jump || axis) p.climbing = false;
        else {
            p.x = vineX;
            p.vx = p.vy = 0;
            p.y = std::min(vineBase,p.y+3*(int(in.down)-int(in.up)));
            if (in.up || in.down) p.animate(hero);
            if (p.y<24 && vineDest >= 'a') enterRoom(vineDest);
            return;
        }
    }
    if (hero == Mega && p.grounded && in.down && jump) { p.slide = water() ? 27 : 25; p.buffer = 0; }
    bool wasLow = p.crouch;
    p.crouch = p.slide || (in.down && p.grounded && hero!=Link && hero!=Mega &&
               !(hero==Bill && axis) && !(hero==Mario && !p.power));
    auto stand = hero==Mario && p.power ? swf::bigMario[0] : swf::standing[hero];
    // A short airborne HRect (e.g. Bill's somersault) is not a crouch.
    if (wasLow && p.grounded && !p.crouch && -stand.top>p.h && (solid(grid(p.x+stand.left),grid(p.y+stand.top)) ||
        solid(grid(p.x+stand.right),grid(p.y+stand.top)))) p.crouch = true;
    if (hero==Bill && wasLow!=p.crouch) p.recoilTicks = 0;
    bool swim = water();
    // Per-character setStats and movement functions, in px/s and px/s?.
    // Samus.setStats clamps WALK_SPEED (180) to vxMax (150).
    constexpr float speed[] = {150,175,150,150,150,150};
    constexpr float jumpPower[] = {650,530,550,550,580,500};
    constexpr float gravity[] = {1400,1000,1000,1500,1100,700};
    constexpr float wetGravity[] = {350,500,500,750,500,400};
    constexpr float maxFall[] = {600,600,600,0,700,450};
    if (p.crouch && hero != Samus) axis = 0;
    if (hero==Mario) {
        if (axis) {
            p.vx += axis*400.f/3600;
            if (p.grounded && axis*p.vx<0) p.vx *= std::pow(.0001f,1.f/60);
        } else if (p.grounded || p.crouch) {
            p.vx *= std::pow(.05f,1.f/60);
            if (abs(p.vx)<40.f/60) p.vx = 0;
        }
        float cap = !swim && (in.attack || abs(p.vx)>150.f/60) ? 300.f/60 : 150.f/60;
        p.vx = clamp(p.vx,-cap,cap);
        if (!in.attack && axis && abs(p.vx)>150.f/60) p.vx *= std::pow(.02f,1.f/60);
    } else if (hero==Link || hero==Mega) {
        if (axis) p.vx = clamp(p.vx+axis*600.f/3600,-speed[hero]/60,speed[hero]/60);
        else {
            p.vx *= std::pow(1e-7f,1.f/60);
            if (abs(p.vx)<1.f/60) p.vx = 0;
        }
    } else p.vx = axis*speed[hero]/60;
    if (room.music=="intro") p.vx = std::min(p.vx,90.f/60);
    p.skid = axis*p.vx<0;
    if (p.slide) p.vx = (swim ? 225.f : 300.f)*p.face/60;
    if (p.buffer && ((swim && hero==Mario) || p.grace || (hero == Simon && !p.doubleJump))) {
        if (!p.grace) p.doubleJump = true;
        p.buffer = p.grace = 0;
        float impulse = jumpPower[hero];
        if (hero==Mario && abs(p.vx)>=300.f/60) impulse = 700;
        if (swim && hero==Mario) impulse = 200;
        if (swim && hero==Mega) impulse = 550;
        p.vy = -impulse/60;
        p.jumped = true;
        if (hero==Bill) p.crouch = false;
        if (hero==Samus && axis) { p.flipY = p.y-60; p.flipping = true; }
        if (hero==Mario && swim) p.paddle = abs(p.vx)*60>100 ? 36 : -45;
        p.grounded = false;
        sound(hero == Samus ? 153 : p.power ? 138 : 62);
        if (hero==Simon && !p.attack) {
            // Simon.pressJmpBtn selects FL_CROUCH on either jump at the
            // launch position. checkState switches to FL_JUMP on the next step.
            p.animate(hero);
            p.motionAge = 0;
            return;
        }
    }
    if (p.vy<0 && !in.jump && p.jumped && hero!=Bill && hero!=Simon)
        p.vy *= std::pow(hero==Mega ? .000001f : .0001f,1.f/60);
    p.vy += (swim ? wetGravity[hero] : gravity[hero])/3600;
    if (maxFall[hero]) p.vy = std::min(p.vy,(hero==Mario && swim ? 400 : maxFall[hero])/60);
    float oldY = p.y;
    auto bounds = p.crouch ? swf::low[hero] : p.grounded || (hero==Bill && !p.jumped) ||
                  (hero==Simon && p.vy>=0 && !p.attack) ? stand :
                  hero==Mario && p.power ? swf::bigMario[1] : swf::air[hero];
    p.h = -bounds.top;
    float half = -bounds.left;
    if (move(p,half,p.h,true)) p.vx = 0;
    p.x = clamp(p.x,camera+half,room.columns*32.f-half);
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
    bool down = p.downStab, up = p.upStab;
    p.downStab = hero == Link && in.down && !p.grounded;
    p.upStab = hero == Link && in.up && !p.grounded;
    if (p.downStab!=down || p.upStab!=up) { ++swingId; thrustReset = 0; }
    if (thrustReset && !--thrustReset && p.downStab) ++swingId;
    if (p.grounded) { p.jumped = false; p.flipping = false; p.flipY = -1; }
    if (hero==Link && p.attack && !p.throwing && p.attackAge==9 && p.power==2) {
        shoot(Weapon::Sword,p.x+p.face*21,p.y-13,p.face*500.f/60,0);
        sound(136);
    }
    if (hero==Simon && p.attack && p.throwing && p.attackAge==14) {
        shoot(Weapon::WhipAxe,p.x+p.face*22,p.y-(p.crouch ? 45 : 60),p.face*250.f/60,-560.f/60);
        sound(161);
    }
    fire(in);
    if (hero==Samus && !p.grounded) {
        if (p.aiming || p.attack || (p.vy>=0 && p.y>p.flipY)) p.flipping = false;
        else if (p.vy<0 && p.y<p.flipY) p.flipping = true;
    }
    p.animate(hero);
    if (hero == Mega && p.power && in.attack) {
        if (++p.charge == 33) sound(141);
    } else p.charge = 0;
    // Level.scrollScreen and Mario.flagDelayTmrLsr keep his 6px dismount offset.
    float scrollX = width*.5f+(screen==Screen::Clear && hero==Mario ? 6 : 0);
    camera = clamp(p.x-scrollX,0.f,room.columns*32.f-width);
    if (checkpoint && room.id == checkpointRoom && p.x>=checkpoint) midway = true;
}

// DamageValue.as. A projectile retains the pState it had when fired.
int Shot::damage() const {
    using enum Weapon;
    constexpr int plasma[][3] = {{25,50,75},{34,50,100}};
    switch (kind) {
    case Fire: return 250;
    case Sword: return 50;
    case Bullet: return power ? 30 : 25;
    case WhipAxe: return 60;
    case Plasma: return plasma[power==2][chargeLevel];
    case Beam: return 40;
    case Bomb: return 100;
    default: return 0;
    }
}

static swf::Rect placed(swf::Rect r, Body const& b, bool left=false, float scale=1) {
    return {b.x+(left ? -r.right : r.left)*scale, b.y+r.top*scale,
            b.x+(left ? -r.left : r.right)*scale, b.y+r.bottom*scale};
}

static swf::Rect enemyRect(Actor const& a) {
    auto r = swf::enemies[int(a.kind)];
    if (a.kind==Squid && !a.active) r = swf::squidSmall;
    if (a.kind==Spiny && !a.active) r = swf::spineBall;
    if (a.kind==Shell && a.variant>=3) r = swf::enemies[int(Beetle)];
    return placed(r,a,a.vx<0);
}

static bool overlaps(swf::Rect a, swf::Rect b) {
    return a.left<=b.right && a.right>=b.left && a.top<=b.bottom && a.bottom>=b.top;
}

void Game::defeat(Actor& a, int points) {
    if (a.removed) return;
    a.removed = true;
    score += points;
    sound(a.kind==Bowser ? 123 : 56);
    spawn(ScorePop,a.x,enemyRect(a).top-50,points);
    if (a.kind==Plant) return;
    // Enemy.die flips the frozen cel and launches it away from the player.
    auto& body = actors.emplace_back(a);
    body.kind = Fallen;
    body.original = a.kind;
    body.removed = false;
    body.white = body.flash = body.stun = 0;
    body.vx = water() || a.kind==Bowser || a.kind==FlyingFish ? 0.f :
              (player.x>a.x ? -100.f : 100.f)/60;
    body.vy = -200.f/60;
}

void Game::hurt(Actor& a, int amount, int hitSound, bool stun) {
    if (a.removed || a.armored()) return;
    a.hp -= amount;
    if (a.hp<=0) {
        defeat(a,a.kind==Bowser ? 5000 : a.kind==HammerBro ? 1000 : a.kind==Goomba ? 100 : 200);
        return;
    }
    if (hitSound) sound(hitSound);
    // Enemy.stunAtk stops movement but allows further hits. Boss and Lakitu
    // resume their timers immediately. Bill uses neither stun nor flashWhite.
    if (stun) {
        a.flash = 24;
        if (a.kind!=Bowser && a.kind!=Cloud) a.stun = std::max(a.stun,24);
    }
}

void Game::melee() {
    auto& p = player;
    if (pipe || (hero!=Link && hero!=Simon)) return;
    bool swing = p.attack && !p.throwing && (hero==Link ? p.attackAge<9 : p.attackAge>=14);
    if (!swing && !((p.downStab || p.upStab) && p.motionAge>0)) return;
    auto rect = hero==Simon ? (p.crouch ? swf::lowWhip : swf::whip) :
                p.downStab ? swf::thrustDown : p.upStab ? swf::thrustUp : swf::sword;
    auto r = placed(rect[p.power],p,p.face<0);
    constexpr int sword[] = {34,50,75}, whip[] = {34,50,80};
    int amount = (hero==Link ? sword : whip)[p.power];
    // Link/Simon.ATK_VEC contains each target at most once per swing.
    for (size_t i=0,n=actors.size();i<n;++i) {
        auto& a = actors[i];
        if (a.removed || a.kind>FlyingFish || a.lastSwing==swingId ||
            (a.kind==Plant && a.y>=a.startY+46)) continue;
        auto enemy = enemyRect(a);
        if (!overlaps(r,enemy)) continue;
        a.lastSwing = swingId;
        hurt(a,amount,hero==Link ? 134 : 165,true);
        if (p.downStab) {
            p.y = std::min(p.y,enemy.top);
            p.vy = -300.f/60; p.jumped = true;
            thrustReset = 18;
        } else if (p.upStab && p.vy<0) p.vy = 0;
    }
    for (int y=grid(r.top);y<=grid(r.bottom);++y) for (int x=grid(r.left);x<=grid(r.right);++x) {
        auto c = at(x,y);
        if (!c || c->lastSwing==swingId || (c->type!=Block::Brick && c->type!=Block::Question)) continue;
        c->lastSwing = swingId;
        hit(x,y,amount);
        if (p.downStab) p.vy = -300.f/60;
        if (p.upStab && p.vy<0) p.vy = 0;
    }
}

void Game::impact(Shot& s) {
    using enum Weapon;
    s.impact = true;
    if (s.kind==Bullet || s.kind==Beam) s.life = 3; // 50 ms end cel
    else if (s.kind==Fire) s.life = 6;
    else {
        s.life = 0;
        if (s.kind==Sword) for (int x : {-1,1}) for (int y : {-1,1}) {
            auto& a = spawn(SwordShard,s.x+x*10,s.y+y*10);
            a.vx = x*115.f/60;
            a.vy = y*115.f/60;
        }
    }
}

void Game::updateShots() {
    auto& p = player;
    for (auto& a : actors) {
        if (a.flash) --a.flash;
        if (a.white) --a.white;
    }
    for (auto& s : shots) {
        using enum Weapon;
        ++s.age;
        --s.life;
        if (s.impact) continue;
        if (s.kind == WhipAxe) s.vy += 1500.f/3600;
        if (s.kind == Hammer) s.vy = std::min(500.f/60,s.vy+500.f/3600);
        if (s.kind == Flame) {
            float d = s.targetY-s.y;
            s.y += abs(d)>5 ? std::copysign(3.f,d) : d;
        }
        if (s.kind == Boomerang && s.age>24) {
            float dx = p.x-s.x, dy = p.y-p.h*.5f-s.y;
            float d = std::hypot(dx,dy);
            if (d<12) { s.life = 0; continue; }
            s.vx = dx*9/d; s.vy = dy*9/d;
        }
        if (s.kind == Fire) {
            s.vy = std::min(s.vy+1350.f/3600,300.f/60);
            s.y += 8; // Fireball pivot is the centre, move expects feet.
            bool wall = move(s,8,16);
            s.y -= 8;
            if (wall || (!s.grounded && !s.vy)) { sound(55); impact(s); continue; }
            if (s.grounded) s.vy = -270.f/60;
        } else {
            s.x += s.vx;
            s.y += s.vy;
        }
        if (s.kind==Beam && s.waveSign) {
            float wave = std::sin((s.age-1)*25.f/60)*30*s.waveSign;
            (s.vy ? s.x : s.y) = s.waveCenter+wave;
        }
        if (s.kind == Hammer || s.kind == Flame) {
            if (abs(s.x-p.x)<22 && abs(s.y-p.y+p.h/2)<p.h/2+8) { damage(); s.life = 0; }
            continue;
        }
        auto r = swf::shots[int(s.kind)];
        if (s.kind==Plasma) r = swf::plasma[(s.power==2 ? 3 : 0)+s.chargeLevel];
        if (s.kind==Beam && s.power==2) r = swf::waveBeam;
        r = placed(r,s,s.vx<0,s.scale());
        auto firstHit = [&](int id) {
            if (std::find(s.hitObjects.begin(),s.hitObjects.end(),id)!=s.hitObjects.end()) return false;
            s.hitObjects.push_back(id);
            return true;
        };
        if (s.kind==Bomb) {
            if (s.life>24) continue;
            if (s.life==24) sound(148);
            if (!pipe && p.vy>=0 && overlaps(r,placed(p.crouch ? swf::low[Samus] : swf::standing[Samus],p))
                && firstHit(0)) {
                p.grounded = false;
                p.vy = -230.f/60;
            }
        }
        // Enemy.confirmedHitProj, Projectile.confirmedHit and HIT_OBJS_DCT.
        for (size_t i=0,n=actors.size();i<n && !s.impact;++i) {
            auto& a = actors[i];
            if (a.removed || a.kind>FlyingFish || (a.kind==Plant && a.y>=a.startY+46) ||
                !overlaps(r,enemyRect(a))) continue;
            if (s.kind==Boomerang) {
                if (firstHit(a.id)) {
                    a.stun = a.kind==Bowser ? 12 : a.kind==Cloud ? 102 : 180;
                    a.flash = 0;
                    s.age = std::max(24,s.age);
                    sound(134);
                }
                continue;
            }
            if (s.kind==Bomb && !firstHit(a.id)) continue;
            int hitSound = s.kind==Bullet ? 121 : s.kind==Sword ? 134 : s.kind==Plasma ? 144 :
                           s.kind==WhipAxe ? 165 : s.kind==Fire ? 0 : 152;
            bool stun = s.kind==Sword || s.kind==WhipAxe || s.kind==Beam || s.kind==Bomb;
            if (a.armored()) {
                if (s.kind==Fire) sound(55);
                if (s.kind==Beam && a.hp>0) sound(150);
            } else {
                if (s.kind==Plasma) a.white = 2;
                hurt(a,s.damage(),hitSound,stun);
            }
            if (s.kind!=Bomb && (!s.piercesKill() || a.hp>0)) impact(s);
        }
        // Level.checkCollisions tests only active bricks for most weapons.
        // Short/long beams also stop at ordinary terrain. Wave ignores it.
        if (s.impact || s.kind==Fire || s.kind==Boomerang) continue;
        for (int y=grid(r.top);y<=grid(r.bottom) && !s.impact;++y)
            for (int x=grid(r.left);x<=grid(r.right) && !s.impact;++x) {
                auto c = at(x,y);
                if (!c) continue;
                if (c->type!=Block::Brick && c->type!=Block::Question) {
                    if (s.kind==Beam && s.power!=2 && solid(x,y)) impact(s);
                    continue;
                }
                if (s.kind==Bomb && !firstHit(-1-y*room.columns-x)) continue;
                hit(x,y,s.damage());
                if (s.kind!=Bomb && !(s.piercesKill() && (c->type==Block::Empty || c->type==Block::Used)))
                    impact(s);
            }
    }
    std::erase_if(shots,[&](auto& s) { return s.life<=0 || s.x<camera-80 || s.x>camera+620 || s.y>540; });
}

Offset barOffset(int ticks, int side, int segment) {
    float angle = ticks*(106.f/60)*(std::numbers::pi_v<float>/180)*side;
    return {std::sin(angle)*segment*16,-std::cos(angle)*segment*16};
}

void Game::updateActors(Input in) {
    auto& p = player;
    melee();
    for (size_t i=0, count=actors.size(); i<count; ++i) {
        auto& a = actors[i];
        if (a.removed || a.x>camera+580 || a.x<camera-100) continue;
        bool stopped = a.stun>0;
        if (!stopped && a.kind!=Fallen) ++a.age;
        if (a.stun) --a.stun;
        if (a.immunity) --a.immunity;
        if (a.delay) { --a.delay; a.y -= 2; continue; }
        auto walk = [&] {
            float gravity = (a.kind==Goomba || a.kind==Spiny) ? 1400.f : 1300.f;
            a.vy = std::min(a.vy+gravity/3600,(a.kind==Spiny ? 325.f : 800.f)/60);
            if (move(a,13,28)) a.vx = -a.vx;
            if (a.y>528) a.removed = true;
        };
        float phase = a.age*.036f;
        if (!stopped) switch (a.kind) {
        case SwordShard:
            a.x += a.vx; a.y += a.vy;
            if (abs(a.y-a.startY)>=40) a.removed = true;
            continue;
        case Platform: {
            bool riding = !pipe && p.grounded && abs(p.y-a.y)<2 && abs(p.x-a.x)<a.radius+10;
            float x = a.x, y = a.y;
            if (a.variant) { if (a.active) a.x += 120.f/60; }
            else if (a.motion == "waveHorizontal") a.x = a.startX+std::sin(a.age*1.5f/60)*60;
            else if (a.motion == "waveVertical") a.y = a.startY+std::sin(a.age/60.f)*150;
            else if (a.motion == "constantRise" || a.motion == "constantFall") {
                float top = stage%4==3 ? 64.f : -16.f;
                a.y += (a.motion == "constantRise" ? -110.f : 110.f)/60;
                if (a.y<top) a.y = 480;
                else if (a.y>480) a.y = top;
            } else if (a.active) a.y += a.motion == "pully" ? 1.2f : 250.f/60;
            if (riding && abs(a.y-y)<10) {
                if (!solid(grid(p.x+a.x-x+(a.x>x ? 12 : -12)),grid(p.y-4))) p.x += a.x-x;
                if (!solid(grid(p.x),grid(a.y-p.h))) p.y = a.y;
            }
            continue;
        }
        case Bar:
            for (int j=0; j<int(a.radius); ++j) {
                auto [dx,dy] = barOffset(a.age,a.variant,j);
                if (abs(p.x-a.x-dx)<17 && abs(p.y-p.h/2-a.y-dy)<p.h/2+5) damage();
            }
            continue;
        case LavaBall:
            if (a.wait) {
                if (--a.wait) continue;
                a.vy = -700.f/60;
            }
            a.vy = std::min(400.f/60,a.vy+800.f/3600);
            a.y += a.vy;
            if (a.y>=a.startY) {
                a.y = a.startY;
                a.vy = 0;
                a.wait = std::uniform_int_distribution<int>(45,120)(rng);
            }
            if (abs(p.x-a.x)<23 && abs(p.y-p.h/2-a.y)<p.h/2+12) damage();
            continue;
        case ScorePop:
            a.advanceScore();
            continue;
        case Points:
            a.vy += 1550.f/3600;
            a.y += a.vy;
            if (a.vy>0 && a.y>=a.startY-70) {
                spawn(ScorePop,a.x,a.y+8,200);
                a.removed = true;
            }
            continue;
        case Debris:
            a.vy += 1600.f/3600;
            a.y += a.vy;
            a.x += a.vx;
            if (a.y>height+8) a.removed = true;
            continue;
        case Fallen: {
            float gravity = a.original==Goomba ? 1400.f : a.original==HammerBro || a.original==Bullet ? 1250.f :
                a.original==FlyingFish ? 650.f : a.original==Koopa || a.original==Wing ||
                a.original==Shell || a.original==Beetle ? 1300.f : 500.f;
            a.vy += gravity/3600;
            a.x += a.vx;
            a.y += a.vy;
            if (a.y>height+80) a.removed = true;
            continue;
        }
        case Flat:
            if (a.age > 12) a.removed = true;
            continue;
        case Coin: case Axe: case Flower: break;
        case Mushroom: case Life: case Star:
            if (a.kind == Star && a.grounded) a.vy = -8;
            walk();
            break;
        case Plant:
            if (a.wait) --a.wait;
            else if (a.active) {
                a.y += 75.f/60;
                if (a.y >= a.startY+46) { a.y = a.startY+46; a.active = false; a.wait = 120; }
            } else if (a.y<a.startY+46 || (a.x<camera+width && !(abs(p.x-a.x)<64 && p.y>a.startY-160))) {
                a.y -= 75.f/60;
                if (a.y <= a.startY) { a.y = a.startY; a.active = true; a.wait = 120; }
            }
            if (a.y>=a.startY+46) continue;
            break;
        case Wing:
            if (a.variant==1 || !a.motion.empty()) {
                float wave = std::sin((a.age-1)*1.5f/60)*85;
                if (a.motion.empty()) a.y = a.startY+wave;
                else {
                    a.vx = a.startX+wave-a.x;
                    a.x += a.vx;
                    a.y += a.vy;
                    if (a.y<=a.startY-16 || a.y>=a.startY+16) a.vy = -a.vy;
                }
            } else { if (a.grounded) a.vy = -400.f/60; walk(); }
            break;
        case Fish:
            a.x += a.vx;
            a.y += a.vy;
            if (abs(a.y-a.startY)>32) {
                a.y = clamp(a.y,a.startY-32,a.startY+32);
                a.vy = -a.vy;
            }
            break;
        case Squid:
            // Bloopa alternates sinking, chase and braking. Its frame
            // changes with the state, independent of the walk timers.
            a.x += a.vx;
            a.y += a.vy;
            if (a.wait) --a.wait;
            if (!a.wait && !a.active && (p.y<a.y || a.y>368)) {
                a.active = true;
                a.startY = a.y;
                a.variant = p.x>a.x ? 1 : -1;
                a.vx = a.vy = 0;
            }
            if (a.active) {
                a.vy -= 700.f/3600;
                a.vx += a.variant*700.f/3600;
                if (a.startY-a.y>50 || a.y<128) a.braking = true;
                if (a.braking) {
                    float decay = std::pow(.000001f,1.f/60);
                    a.vx *= decay;
                    a.vy *= decay;
                    if (abs(a.vy)<50.f/60) {
                        a.vx = 0;
                        a.vy = 80.f/60;
                        a.active = a.braking = false;
                        a.wait = 12;
                    }
                }
            }
            break;
        case Bullet: a.x += a.vx; break;
        case FlyingFish:
            a.x += a.vx;
            a.y += a.vy;
            a.vy += 375.f/3600;
            if (a.y>height+32 && a.vy>0) a.removed = true;
            break;
        case Spiny:
            walk();
            if (!a.active && a.grounded) {
                a.active = true;
                a.vx = (a.x>p.x ? -65.f : 65.f)/60;
            }
            break;
        case Cloud:
            a.x = camera+260+std::sin(phase*.6f)*162;
            if (a.age%120 == 0) {
                auto& spine = spawn(Spiny,a.x,a.y);
                spine.vx = 0;
                spine.vy = -300.f/60;
            }
            break;
        case HammerBro: case Bowser: {
            bool boss = a.kind == Bowser;
            auto interval = [&](int lo,int hi) { return std::uniform_int_distribution<int>(lo,hi)(rng); };
            bool chase = boss ? p.x>a.x && a.grounded : a.age>=1620 && p.x<a.x;
            if (chase) a.vx = boss ? 62.f/60 : -60.f/60;
            else a.vx = clamp(a.vx,-30.f/60,30.f/60);
            if (a.jumpWait) --a.jumpWait;
            if (!a.jumpWait && a.grounded && !chase) {
                bool high = a.y==416 || (a.y!=160 && interval(0,1));
                a.vy = -(boss ? 280.f : high ? 625.f : 200.f)/60;
                a.active = high;
                if (!boss) a.startY = a.y;
                a.grounded = false;
            }
            a.vy += (boss ? 500.f : 1250.f)/3600;
            if (!boss) a.vy = std::min(a.vy,500.f/60);
            bool pass = !boss && (a.active ? a.vy<0 : a.vy>0) && a.y-a.startY<=64 && a.y<height-32*2.9f;
            if (pass) { a.x += a.vx; a.y += a.vy; }
            else if (move(a,boss ? 14.5f : 10.f,boss ? 48.f : 36.f)) a.vx = -a.vx;
            if (a.grounded && !a.jumpWait) a.jumpWait = boss ? interval(24,180) : interval(36,120);
            if (boss && bridgeRight-bridgeLeft>=29) {
                float lo = bridgeLeft+14.5f, hi = bridgeRight-14.5f;
                if (a.x<lo || a.x>hi) {
                    a.vx = a.x<lo ? abs(a.vx) : chase ? 0 : -abs(a.vx);
                    a.x = clamp(a.x,lo,hi);
                }
            }
            if (!boss && !chase && abs(a.x-a.startX)>=16) {
                a.x = clamp(a.x,a.startX-16,a.startX+16);
                a.vx = a.x>a.startX ? -30.f/60 : 30.f/60;
            }
            if (a.windup) {
                if (!--a.windup) {
                    if (boss) {
                        flame(a,false);
                        a.vx = interval(0,1) ? .5f : -.5f;
                    } else {
                        int dir = p.x<a.x ? -1 : 1;
                        shoot(Weapon::Hammer,a.x+dir*15,a.y-48*1.2f,dir*120.f/60,-200.f/60);
                        shots.back().power = a.variant;
                    }
                }
            } else if (boss && a.variant) {
                if (!a.wait && std::count_if(shots.begin(),shots.end(),[](auto& s){return s.kind==Weapon::Hammer;})<6) {
                    shoot(Weapon::Hammer,a.x-29*.75f,a.y-64*1.2f,-120.f/60,-200.f/60);
                    shots.back().power = 1;
                    a.wait = interval(3,12);
                }
                if (a.wait) --a.wait;
            } else {
                if (!a.wait) a.wait = boss ? interval(90,210) : interval(18,72);
                if (!--a.wait) {
                    a.windup = boss ? 27 : 15;
                    if (boss) a.vx = 0;
                }
            }
            break;
        }
        case Shell:
            if (!a.vx && a.age>=297 && a.variant<3) {
                a.kind = Koopa;
                a.vx = (p.x<a.x ? -65.f : 65.f)/60;
                a.age = 0;
            }
            if (a.vx) for (auto& other : actors)
                if (&a!=&other && other.kind<=Spiny && !other.removed &&
                    abs(other.x-a.x)<29 && abs(other.y-a.y)<30) {
                    defeat(other,200);
                    break;
                }
            walk();
            break;
        default:
            if (a.kind == Koopa && a.variant == 1 && a.grounded &&
                !solid(grid(a.x+(a.vx>0 ? 16 : -16)),grid(a.y+1))) a.vx = -a.vx;
            walk();
        }
        if (pipe || a.removed || a.immunity || stopped) continue;
        float dx = a.x-p.x, dy = p.y-a.y;
        float h = a.kind == Bowser ? 58.f : a.kind == Plant || a.kind == HammerBro ? 42.f : 29.f;
        if (abs(dx)>(a.kind == Bowser ? 36 : 24) || dy<=-h || dy>=p.h) continue;
        if (a.kind == Axe) {
            bridgeDown = true;
            sound(125);
            for (auto& c : room.cells) if (c.type == Block::Bridge) c = {};
            for (auto& enemy : actors) if (enemy.kind == Bowser) {
                defeat(enemy,5000);
                break;
            }
            a.removed = true;
            win();
        } else if (a.kind>=Coin && a.kind<=Star) {
            if (a.kind == Coin) collect();
            else {
                score += 1000;
                if (a.kind!=Life) spawn(ScorePop,a.x,a.y-32,1000);
                if (a.kind == Life) { ++lives; sound(57); }
                // Character.starPwrTmr1/2/3 run for 9500, 1200 and 1300 ms.
                else if (a.kind == Star) { p.star = 720; sound(60); }
                else {
                    p.previousPower = p.power;
                    if (p.power<2) p.transform = 60;
                    p.power = std::min(2,p.power+1);
                    sound(60);
                }
            }
            a.removed = true;
        } else if (p.star) defeat(a,a.kind==Bowser ? 5000 : 200);
        else if (a.kind == Shell && !a.vx) {
            a.vx = (dx>0 ? 360.f : -360.f)/60;
            a.immunity = 12;
            sound(56);
        } else if (p.vy>0 && dy < -h+16 && a.kind!=Plant && a.kind!=Spiny && a.kind!=Bowser && !water()) {
            p.vy = in.jump ? -11.f : -7.f;
            p.grounded = false;
            score += 100;
            sound(130);
            if (a.kind == Wing) {
                a.kind = Koopa;
                a.vx = (a.vx>0 ? 65.f : -65.f)/60;
                a.vy = 0;
            }
            else if (a.kind == Koopa || a.kind == Beetle || a.kind == Shell) {
                if (a.kind == Beetle) a.variant += 3;
                a.kind = Shell;
                a.age = 0;
                a.vx = 0;
            } else { a.kind = Flat; a.vx = a.vy = 0; a.age = 0; }
            a.immunity = 8;
        } else damage();
    }
    std::erase_if(actors,[&](auto const& a) { return a.removed || a.x<camera-100; });
}

// Character.enterPipeVert / enterPipeHorz and updateStats. The leading
// edge sets the start plane. Transfer begins only after the trailing edge passes it.
void Game::updatePipe() {
    auto& p = player;
    constexpr float step = 50.f/60;
    switch (pipe.phase) {
    case PipePhase::Down:
        p.y += step;
        if (p.y-p.h<=pipe.edge) return;
        break;
    case PipePhase::Right: {
        p.x += step;
        ++p.motionAge;
        if (hero==Mario) p.walkFrame = (p.motionAge*10/69)%3;
        auto rect = hero==Mario && p.power ? swf::bigMario[0] : swf::standing[hero];
        if (p.x+rect.left<=pipe.edge) return;
        break;
    }
    case PipePhase::Wait:
        if (--pipe.delay) return;
        if (pipe.dest.size()==3) {
            stage = levelNumber(pipe.dest);
            unlocked = std::max(stage,unlocked);
            midway = false;
            start();
        } else enterRoom(pipe.dest=="0" ? room.id : pipe.dest.at(0),pipe.endpoint);
        return;
    case PipePhase::Up:
        p.y -= step;
        if (p.y<=pipe.edge) {
            p.y = pipe.edge;
            p.grounded = true;
            pipe = {};
        }
        return;
    case PipePhase::None: return;
    }
    playerHidden = true;
    pipe.phase = PipePhase::Wait;
    pipe.delay = 30; // EventManager.levelTransfer, PIPE_LEV_TRANS_DELAY = 500 ms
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
    if (goal<room.columns*tile && stage%4!=3) {
        auto bounds = hero==Mario && p.power ? swf::bigMario[0] : swf::standing[hero];
        if (p.y<poleBase-poleHeight) {
            if (p.x+bounds.right>=goal) { p.x = goal-bounds.right; p.vx = 0; }
        } else if (p.x+bounds.right>=goal-6) { // FlagPole.width = 12
            flagTouch();
            return;
        }
    }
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
        constexpr auto v = swf::pipeVertical, h = swf::pipeHorizontal;
        auto stand = hero==Mario && p.power ? swf::bigMario[0] : swf::standing[hero];
        bool vertical = n=="pipeTransporterGlobalVert" && in.down && p.grounded &&
                        p.x>=m.x()+v.left && p.x<=m.x()+v.right && abs(m.y()+v.top-p.y)<.01f;
        bool horizontal = n=="pipeTransporterGlobalHorz" && in.right && p.grounded &&
                          p.x+stand.right>=m.x()+h.left && p.x+stand.left<=m.x()+h.right &&
                          p.y>m.y()+h.top && p.y-p.h<m.y()+h.bottom;
        if (vertical || horizontal) {
            pipe = {vertical ? PipePhase::Down : PipePhase::Right,
                    vertical ? p.y : p.x+stand.right,m.dest,m.number};
            auto old = p;
            p = {};
            p.x = old.x; p.y = old.y; p.power = old.power; p.star = old.star;
            p.face = horizontal ? 1 : old.face;
            p.grounded = true;
            p.crouch = vertical && hero==Mario && p.power;
            p.h = -(p.crouch ? swf::low[Mario] : stand).top;
            if (horizontal && old.motion==7) {
                p.motionAge = old.motionAge;
                p.walkFrame = old.walkFrame;
            }
            sound(59);
            updatePipe();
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
                        camera = std::max(0.f,x-width*.5f);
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
            auto& a = spawn(FlyingFish,camera+float(std::uniform_int_distribution<int>(0,width-1)(rng)),height+32);
            float speed = hero==Mario && abs(p.vx)>150.f/60 ? 250.f : std::uniform_real_distribution<float>(50,250)(rng);
            a.vx = std::copysign(speed/60,p.vx ? p.vx : p.x-a.x);
            a.vy = -555.f/60;
            nextSpawn = 48;
        } else if (zone == "bowserFireBallStart") {
            for (auto& boss : actors) if (boss.kind==Bowser && boss.x>camera+width) {
                flame(boss,true);
                break;
            }
        } else {
            float y = p.y+32.f*std::uniform_int_distribution<int>(-2,2)(rng);
            while (y>448) y -= 32;
            while (y<96) y += 32;
            spawn(Bullet,camera+528,y,zone.find("Gray")!=string::npos).vx = -170.f/60;
            sound(53);
        }
    }
    if (--nextShot<=0) {
        nextShot = 30;
        for (int i=grid(camera); i<=grid(camera+width); ++i) for (int j=0;j<15;++j) {
            auto c = at(i,j);
            if (c && c->type == Block::Cannon && abs(i*32+16-p.x)>96) {
                float x = i*32.f+16;
                spawn(Bullet,x,j*32.f+32).vx = (x<p.x ? 170.f : -170.f)/60;
                sound(53);
                nextShot = 100;
                return;
            }
        }
    }
}

// CharacterSelectScreen.loopTmrLsr runs at 60 Hz. The render timer is
// shared by all clips and keeps its phase across changes of selection.
void Selection::advance(Game& g) {
    constexpr int duration[] = {102,102,117,120,102,120};
    int elapsed = g.frame-chosenTick;
    if (elapsed >= duration[g.hero]) {
        g.start();
        return;
    }
    bool render = g.frame%6 == 0;
    if (render) ++animTick;
    if (g.hero == Mario && (marioY < 200 || marioVy != 0)) {
        marioVy += 2000.f/60;
        marioY += marioVy/60;
        if (marioY > 200) { marioY = 200; marioVy = 0; }
    } else if (g.hero == Mega && animTick >= 2 && !(render && animTick == 2)) {
        megaY -= 600.f/60;
    } else if (g.hero == Simon) {
        if (simonPhase == 0) {
            if (render) candle ^= 1;
            if (simonX > 291-38) simonX -= 130.f/60;
            else {
                simonX = 291-38;
                simonPhase = 1;
                animTick = 0;
                g.sound(g.player.power == 2 ? 162 : 167);
            }
        } else if (simonPhase == 1) {
            if (render) {
                if (animTick < 2) candle ^= 1;
                else if (animTick == 2) { candle = 3; g.sound(164); }
                else if (candle < 6) ++candle;
            }
            if (candle == 6) {
                candleVy += 2000.f/60;
                candleY += candleVy/60;
                if (candleY >= 167) { candleY = 167; simonPhase = 2; animTick = 0; }
            }
        } else if (simonPhase == 2) {
            simonX = std::min(288.f,simonX+130.f/60);
            // Walk frame widths and the heart width from symbols 605 and 28.
            constexpr int widths[] = {24,30,24,32};
            if (candle == 6 && simonX+widths[animTick%4]/2 > 293-12) {
                candle = -1;
                g.sound(163);
            }
            if (simonX == 288) simonPhase = 3;
        }
    }
}

void Game::tick(Input in) {
    ++frame;
    bool ok = (in.jump && !previous.jump) || (in.enter && !previous.enter);
    bool back = in.back && !previous.back;
    bool pause = (in.pause && !previous.pause) || (in.enter && !previous.enter);
    if (screen != Screen::Paused && !(screen==Screen::Playing && (player.transform || back || pause))) ++ticks;
    int dx = int(in.right && !previous.right)-int(in.left && !previous.left);
    int dy = int(in.down && !previous.down)-int(in.up && !previous.up);
    switch (screen) {
    case Screen::Title:
        if (back) quit = true;
        if (dx && unlocked) { stage = (stage+dx+unlocked+1)%(unlocked+1); sound(126); }
        if (ok) {
            lives = 3; score = coins = 0; midway = false; player = {}; powers = {};
            page(Screen::Select);
        }
        break;
    case Screen::Select: {
        auto& sel = selection;
        if (sel.chosen()) { sel.advance(*this); break; }
        if (back) { page(Screen::Title); break; }
        if ((dx || dy) && frame-sel.cursorTick >= 3) {
            constexpr Hero down[] = {Link,Bill,Mega,Bill,Simon,Mega};
            constexpr Hero up[] = {Samus,Mario,Simon,Samus,Samus,Simon};
            hero = dx ? Hero((hero+dx+6)%6) : dy>0 ? down[hero] : up[hero];
            player.power = powers[hero];
            sel.cursorTick = frame;
            sound(126);
        }
        if (ok) {
            sel.chosenTick = frame;
            constexpr int intro[] = {105,101,98,113,108,110};
            if (hero == Mario) sound(player.power ? 138 : 62);
            if (hero == Bill) sound(116);
            if (hero == Mega) sound(147);
            sound(intro[hero]);
        }
        break;
    }
    case Screen::Ready: {
        constexpr int duration[] = {120,108,132,120,120,150};
        if (ok || frame>=duration[hero]) page(Screen::Playing);
        break;
    }
    case Screen::Playing:
        if (back || pause) { page(Screen::Paused); sound(58); break; }
        if (player.transform) {
            // Level.moveDuringFreezeTmrHandeler keeps ScorePop moving.
            for (auto& a : actors) if (a.kind==Kind::ScorePop) {
                ++a.age;
                a.advanceScore();
            }
            std::erase_if(actors,[](auto const& a){ return a.removed; });
            player.transform += player.transform>0 ? -1 : 1;
            break;
        }
        if (pipe) {
            updatePipe();
            if (pipe) { updateShots(); updateActors({}); }
            break;
        }
        if (room.music!="intro") timer -= 5;
        if (timer<=11700 && timer>11695) sound(70);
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
            else if (menu == 1) { powers[hero] = player.power; page(Screen::Select); }
            else page(Screen::Title);
            sound(58);
        }
        break;
    case Screen::Dead: {
        // Link hides after the cross, Mega Man after particle separation.
        // Bill and Simon start their final wait only after landing.
        constexpr int duration[] = {15+180,180+39,360,360,18+150,180};
        int end = duration[hero];
        if (hero==Mario && frame>15) {
            player.vy = std::min(540.f/60,player.vy+1200.f/3600);
            player.y += player.vy;
        } else if (hero==Bill || hero==Simon) {
            if (!player.landedAt) {
                player.vy += (hero==Bill ? 1000.f : 1500.f)/(water() ? 7200 : 3600);
                if (move(player,13.5f,30)) player.vx = 0;
                if (player.grounded) {
                    player.landedAt = frame;
                    if (hero==Simon) sound(112);
                }
            }
            if (player.landedAt) end = std::min(end,player.landedAt+(hero==Bill ? 90 : 28+102));
        }
        if (frame>=end || (frame>40 && ok)) {
            player = {};
            powers[hero] = 0;
            if (--lives<=0) { page(Screen::Over); sound(100); }
            else page(Screen::Select);
        }
        break;
    }
    case Screen::Clear:
        if (!bridgeDown) {
            updateFlagExit();
            if (!playerHidden) break;
            // StatManager.convertTimeToScore starts on doorway contact. Its
            // 10 ms timer removes one displayed second per event.
            if (!conversionTicks) {
                int last = ((timer+116)/117)%10;
                if (last==1 || last==3 || last==6) fireworks = last;
            }
            if (timer>0) {
                int n = std::min((timer+116)/117, (conversionTicks+1)*5/3-conversionTicks*5/3);
                timer = std::max(0,timer-117*n);
                score += 50*n;
            } else {
                // Firework.cleanUp starts the next one after 400 ms.
                if (castleTicks<fireworks*24 && castleTicks%24==0) { score += 500; sound(53); }
                ++castleTicks;
            }
            ++conversionTicks;
            // Level waits for both the music tail and the normal/fireworks timer.
            int musicEnd = dropTicks+holdTicks+15+((winSongMs[hero]+1000)*60+999)/1000;
            int end = fireworks ? fireworks*24+60 : 120;
            if (!ok && (castleTicks<end || frame<musicEnd)) break;
        }
        if (timer>0) { score += 50; timer = std::max(0,timer-117); }
        if (frame>235 || (frame>50 && ok)) {
            score += 50*((timer+116)/117);
            midway = false;
            player.star = 0;
            powers[hero] = player.power;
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


