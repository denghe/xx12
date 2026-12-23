#include "game.h"
#include <algorithm>
#include <cmath>

namespace tank {
namespace {
constexpr int dx[]{0,0,-1,1}, dy[]{-1,1,0,0};
bool blocked(int type) { return type == Stone || type == Gold || type == Sea; }
void decrease(int& n) { if (n > 0) --n; }
}

void Tank::spawn(int who, int waveIndex) {
    index = who;
    enabled = alive = true;
    frame = 1;
    animationStart = tread = boom = cooldown = stun = ice = 0;
    ox = oy = 0;
    if (index < 0) {
        sx = (waveIndex+1)%3*12;
        sy = -1;
        dir = Down;
        hp = kind == Huge ? 4 : 1;
        power = kind == Cannon ? 1 : 0;
    } else {
        sx = index ? 16 : 8;
        sy = 25;
        dir = Up;
        hp = 1;
        shield = 400;
    }
    hit = bounds();
}

void Tank::die() {
    alive = false;
    hp = 0;
    boom = 30;
}

void Tank::addScore(int points) {
    life += (score+points)/20000 - score/20000;
    score += points;
}

bool Tank::fire() {
    if (!alive || cooldown) return false;
    for (int i=0; i<(power < 2 ? 1 : 2); ++i) {
        auto& b = bullets[i];
        if (b.enabled) continue;
        b = {};
        b.enabled = b.alive = true;
        b.owner = index;
        b.power = power;
        b.speed = power < 1 ? 2 : 4;
        static_cast<Position&>(b) = *this;
        b.ox += 6 + 4*dx[dir];
        b.oy += 6 + 4*dy[dir];
        b.hit = b.bounds(4);
        b.frame = 1;
        cooldown = 4;
        return true;
    }
    return false;
}

int Game::tile(int x, int y) const {
    return x < 0 || y < 0 || x >= 26 || y >= 26 ? -1 : int(map[y][x].type);
}

void Game::move(Tank& t, Direction dir, float speed) {
    if (speed < 0) speed = t.index >= 0 ? 1.f : t.kind == Fast ? 1.5f : .75f;
    speed *= stepSize;
    if (timeline) t.tread ^= 1;
    int vx = dx[dir], vy = dy[dir], sign = vx+vy;
    float pos = vx ? t.x() : t.y();
    float leading = pos + (sign < 0 ? 1-std::ceil(speed) : 14+std::ceil(speed));
    // movtank computes this strip *before* aligning at a turn. A tank/tank
    // collision returns without refreshing rbody, unlike a wall collision.
    Rect edge = vx ? Rect{leading,t.y()+1,1,14} : Rect{t.x()+1,leading,14,1};
    if (t.dir != dir) {
        t.dir = dir;
        if (vx) t.oy = 0; else t.ox = 0;
    }
    if (sign < 0 ? pos >= speed : pos+speed <= 192) {
        auto overlaps = [&](Tank const& other) {
            return &other != &t && other.alive && edge.intersects({other.x()+1,other.y()+1,14,14});
        };
        for (auto& e : enemies) if (overlaps(e)) return;
        for (int i=0; i<players; ++i) if (overlaps(player[i])) return;
        float& offset = vx ? t.ox : t.oy;
        int& segment = vx ? t.sx : t.sy;
        float next = offset + sign*speed;
        if (next < -4 || next >= 4) {
            segment += sign;
            offset = next - sign*8;
        } else {
            int x = t.sx + (vx < 0 ? -1 : vx*2);
            int y = t.sy + (vy < 0 ? -1 : vy*2);
            if (next*sign <= 0 || (!blocked(tile(x,y)) && !blocked(tile(x+!vx,y+!vy))))
                offset = next;
        }
    }
    t.hit = t.bounds();
}

void Game::fortify(Tile type, bool repair) {
    for (int y=23; y<26; ++y) for (int x=11; x<=14; ++x) {
        if (y != 23 && x != 11 && x != 14) continue;
        map[y][x].type = type;
        if (repair) map[y][x].hp = 2;
    }
}

void Game::drop() {
    for (int attempt=0; attempt<1000; ++attempt) {
        int x = item.x = random(25), y = item.y = random(20)+2;
        // CIJewel's first search uses the as-yet uninitialized body size (0).
        item.hit.x = float(x*8);
        item.hit.y = float(y*8);
        auto touches = [&](Tank const& t) { return t.alive && item.hit.intersects(t.hit); };
        if (std::any_of(enemies.begin(),enemies.end(),touches) ||
            std::any_of(player.begin(),player.end(),touches)) continue;
        auto open = [&](int i,int j) { return tile(i,j) != Sea && tile(i,j) != Gold; };
        if (open(x,y) || open(x+1,y) || open(x,y+1) || open(x+1,y+1)) break;
    }
    item.hit.w = item.hit.h = 16;
    item.type = Jewel(random(6));
    item.time = 2000;
    item.born = tick;
}

void Game::apply(Tank& t, Jewel type) {
    switch (type) {
    case Life: ++t.life; break;
    case Star: if (t.power < 3) ++t.power; break;
    case Stop: stopTime = 1000; break;
    case Cap: t.shield += 1000; break;
    case Tnt:
        for (auto& e : enemies) if (e.alive && e.hit.y >= 0) {
            e.die();
            sounds.push_back(Edie);
        }
        break;
    case King: kingTime = 2000; fortify(Gold,false); break;
    }
}

void Game::hitTank(Bullet& b, Tank& target) {
    if (target.index >= 0) {
        if (b.owner >= 0) target.stun = 401;
        else if (target.power >= 3) target.power = 2;
        else if (target.power == 2) target.power = 0;
        else {
            target.die();
            target.power = 1;
            --target.life;
        }
        sounds.push_back(target.hp ? Dehp : Pdie);
    } else {
        if (target.carrier) {
            target.carrier = false;
            drop();
            sounds.push_back(Crtjew);
        }
        if (--target.hp <= 0) {
            auto& p = player[b.owner];
            p.addScore((target.kind+1)*100);
            ++p.kills[target.kind];
            target.die();
            sounds.push_back(Edie);
        } else sounds.push_back(Dehp);
    }
}

void Game::updateBullet(Bullet& b) {
    int vx = dx[b.dir], vy = dy[b.dir];
    float lead = (vx ? b.x() : b.y()) + (vx+vy > 0 ? 3 : 0);
    bool impact = vx+vy > 0 ? lead >= 207 : lead <= 0;
    if (impact && b.owner >= 0) sounds.push_back(Hitgld);
    if (!impact) {
        for (int i=0; i<20+players; ++i) {
            auto& t = i < 20 ? enemies[i] : player[i-20];
            if (!t.alive || t.index == b.owner) continue;
            if (b.enabled && b.hit.intersects(t.hit)) {
                if (t.index >= 0 && t.shield > 0) {
                    b.alive = b.enabled = false;
                    break;
                }
                hitTank(b,t);
                impact = true;
                break;
            }
            for (auto& other : t.bullets) {
                if (b.enabled && other.alive && b.hit.intersects(other.hit)) {
                    b.enabled = b.alive = other.enabled = other.alive = false;
                }
            }
        }
        // Simultaneously chip both cells across the firing lane. The AS code
        // still tests the map after cancelling two shots or hitting a shield.
        if (!impact) for (int i=0; i<2; ++i) {
            int x = vx ? int(std::floor(lead/8)) : b.sx+i;
            int y = vy ? int(std::floor(lead/8)) : b.sy+i;
            int type = tile(x,y);
            if (type != Gold && type != Stone) continue;
            auto& c = map[y][x];
            if (type == Stone && !c.hp) continue;
            if (b.power >= 3 || (type == Stone && --c.hp == 0)) c.type = Empty;
            if (b.owner >= 0) sounds.push_back(c.type == Gold ? Hitgld : Delstn);
            impact = true;
        }
        if (!impact) {
            b.ox += b.speed*vx*stepSize;
            b.oy += b.speed*vy*stepSize;
            b.hit = b.bounds(4);
        }
    }
    if (impact) {
        b.alive = false;
        b.boom = 10;
        if (b.hit.intersects({96,192,16,16})) {
            if (!overTimer) { overTimer = 1; sounds.push_back(Pdie); }
            baseLost = true;
            for (int y=24; y<26; ++y) for (int x=12; x<14; ++x) map[y][x].type = Empty;
        }
    }
}

void Game::updateAll(Input const& input) {
    if (timeline) updateTimers();
    for (int i=0; i<players; ++i) {
        auto& t = player[i];
        if (t.life > 0 && !t.enabled) t.spawn(i);
    }
    updateCombat(input);
}

void Game::updateTimers() {
    ++gameTime;
    if (overTimer) ++overTimer;
    else if (endTimer) ++endTimer;
    decrease(kingTime);
    decrease(stopTime);
    decrease(item.time);
    int alive = 0;
    for (auto& e : enemies) alive += e.alive;
    if (appeared < 20) {
        decrease(spawnDelay);
        if (warnIndex >= 0) {
            if (--warnTime <= 0) {
                enemies[warnIndex].spawn(-1,warnIndex);
                ++appeared;
                warnIndex = -1;
                warnTime = 0;
                spawnDelay = level > 30 ? 0 : (6-(level-1)/5)*50;
            }
        } else if (!spawnDelay && alive < std::min(10,4+(level-1)/10)) {
            if (spawnWarning) {
                warnIndex = appeared;
                warnTime = spawnWarnTicks;
            } else {
                enemies[appeared].spawn(-1,appeared);
                ++appeared;
                spawnDelay = level > 30 ? 0 : (6-(level-1)/5)*50;
            }
        }
    } else if (!alive && !endTimer) endTimer = 1;

    bool lost = true;
    for (int i=0; i<players; ++i) {
        auto& t = player[i];
        if (t.alive) { decrease(t.stun); decrease(t.shield); decrease(t.ice); }
        if (t.life > 0) lost = false;
    }
    if (lost && !overTimer) overTimer = 1;
}

void Game::updateCombat(Input const& input) {
    for (int i=0; i<players; ++i) {
        auto& t = player[i];
        if (!t.alive) continue;
        if (item.time && item.hit.intersects(t.hit)) {
            if (input.store || input.p[i].store) ++store[item.type];
            else apply(t,item.type);
            item.time = 0;
            t.addScore(500);
            sounds.push_back(Fruit);
        }
        if (t.hit.y > 192) { move(t,Up,.5f); continue; }
        auto keys = input.p[i];
        if (!t.stun) {
            bool moving = false;
            if (!overTimer) {
                if (keys.left) { move(t,Left); moving = true; }
                if (keys.right) { move(t,Right); moving = true; }
                if (keys.up) { move(t,Up); moving = true; }
                if (keys.down) { move(t,Down); moving = true; }
            }
            if (tile(t.sx,t.sy)==Ice || tile(t.sx+1,t.sy)==Ice ||
                tile(t.sx,t.sy+1)==Ice || tile(t.sx+1,t.sy+1)==Ice) {
                if (moving) t.ice = 50;
                else if (t.ice) move(t,t.dir);
            } else t.ice = 0;
        }
        if (!overTimer && keys.fire && t.fire()) sounds.push_back(Shot);
    }
    if (players == 2 && input.borrow) {
        for (int i=0; i<2; ++i) if (player[i].life <= 0 && player[1-i].life > 1) {
            ++player[i].life;
            --player[1-i].life;
        }
    }
    for (auto& e : enemies) if (e.alive) {
        if (e.hit.y < 0) move(e,Down,.5f);
        else if (!stopTime) {
            auto dir = e.dir;
            if (timeline) {
                int n = random(1000);
                if (n < 200) e.fire();
                if (n >= 960) dir = Direction((n-960)/10);
            }
            move(e,dir);
        }
    }
    auto advance = [&](Tank& t) {
        for (auto& b : t.bullets) if (b.alive) updateBullet(b);
        if (timeline) decrease(t.cooldown);
    };
    for (auto& e : enemies) advance(e);
    for (int i=0; i<players; ++i) advance(player[i]);
}

void Game::showAll() {
    auto animate = [&](Tank& t) {
        for (auto& b : t.bullets) if (b.enabled) {
            if (b.alive) b.frame = 1+b.dir;
            else if (b.boom) {
                if (b.frame <= 4) { b.frame += 4; b.animationStart = tick; }
                if (timeline && !--b.boom) b.enabled = false;
            }
        }
        if (!t.enabled) return;
        if (t.alive) {
            if (t.frame == 1) t.animationStart = tick;
            t.frame = 3+t.dir*2+t.tread+(t.index < 0 ? 0 : t.power*8);
        } else if (t.boom) {
            if (t.frame >= 3) { t.frame = 2; t.animationStart = tick; }
            if (timeline && !--t.boom) t.enabled = false;
        }
    };
    for (auto& e : enemies) animate(e);
    for (int i=0; i<players; ++i) animate(player[i]);
    if (timeline && kingTime > 0 && kingTime < 400 && kingTime%30 == 0)
        fortify(kingTime%60 == 0 ? Gold : Stone,true);
}
}
