#include "game.h"
#include "crashlog.h"

namespace {
constexpr int dx[]{0,1,0,-1}, dy[]{-1,0,1,0};
constexpr float kDeg = 3.14159265f / 180.f;
constexpr XY entrance[]{{400,50},{750,300},{400,550},{50,300}};
bool Touches(XY p, float radius, XY center, XY half) {
    float x = std::max(0.f, std::abs(p.x-center.x)-half.x);
    float y = std::max(0.f, std::abs(p.y-center.y)-half.y);
    return x*x + y*y < radius*radius;
}
}

Block* Game::BlockAt(XY p, float radius) {
    for (auto& b : blocks)
        if (b.hp >= 0 && Touches(p, radius, b.pos, b.half)) return &b;
    return nullptr;
}

bool Game::IsSolidAt(XY p, float r, bool flying) const {
    if (p.x < 10+r || p.x > 790-r || p.y < 14+r || p.y > 586-r) return true;
    for (auto& b : blocks)
        if (b.hp >= 0 && Touches(p,r,b.pos,b.half)) return true;
    if (flying) return false;
    for (int y = int((p.y-r-14)/52); y <= std::min(10,int((p.y+r-14)/52)); ++y) {
        for (int x = int((p.x-r-10)/52); x <= std::min(14,int((p.x+r-10)/52)); ++x) {
            if (floorGrid[y*15+x] == '.' && Touches(p,r,{36.f+x*52,40.f+y*52},{26,26})) return true;
        }
    }
    return false;
}

XY Game::FreePosition(XY p, float r, bool flying) const {
    if (!IsSolidAt(p,r,flying)) return p;
    float best = 1e9f;
    XY result = p;
    for (auto& cell : tiles) {
        float d = std::hypot(cell.pos.x-p.x,cell.pos.y-p.y);
        if (d < best && !IsSolidAt(cell.pos,r,flying)) {
            best = d;
            result = cell.pos;
        }
    }
    return result;
}

void Game::MoveActor(XY& p, XY delta, float r, bool flying) {
    // Sweep each axis in small steps so a dash slides along a blocked edge.
    int steps = std::max(1,int(std::ceil(std::max(std::abs(delta.x),std::abs(delta.y))/3.f)));
    for (int i = 0; i < steps; ++i) {
        XY next{p.x + delta.x/steps, p.y};
        if (!IsSolidAt(next,r,flying)) p = next;
        next = {p.x,p.y + delta.y/steps};
        if (!IsSolidAt(next,r,flying)) p = next;
    }
}

void Game::BuildRoutes() {
    int origin = int((player.y-14)/52)*15 + int((player.x-10)/52);
    if (origin == routeOrigin) return;
    routeOrigin = origin;
    distanceField.fill(999);
    nextCell.fill(-1);
    for (int i=0;i<165;++i) {
        XY center{36.f+i%15*52,40.f+i/15*52};
        flyable[i]=!IsSolidAt(center,20,true);
        walkable[i]=flyable[i] && floorGrid[i]!='.';
    }
    auto obstruct=[&](XY pos) {
        int i=int((pos.y-14)/52)*15+int((pos.x-10)/52);
        if (i>=0 && i<165) flyable[i]=walkable[i]=false;
    };
    for (auto& e : enemies) if (!e.speed) obstruct(e.pos);
    for (auto& p : pickups) if (p.kind==RoboPickup::Kind::Chest) obstruct(p.pos);
    std::array<int,165> queue{};
    queue[0] = origin;
    distanceField[origin] = 0;
    int end = 1;
    for (int i=0; i<end; ++i) {
        int id = queue[i];
        for (int d : {3,0,2,1}) {
            int x=id%15+dx[d], y=id/15+dy[d], next=y*15+x;
            if (x<0 || x>=15 || y<0 || y>=11 || distanceField[next]!=999) continue;
            distanceField[next] = distanceField[id]+1;
            nextCell[next]=id;
            if (walkable[next]) queue[end++] = next;
        }
    }
}

void Game::RefreshDoors() {
    for (int d=0; d<4; ++d) {
        auto target = FindRoom(roomX+dx[d],roomY+dy[d]);
        doorLocked[d] = target && target->Has(1) && !unlocked.contains({target->x,target->y});
        roomDoorOpen[d] = target && roomCleared && (!doorLocked[d] || keys>0);
    }
}

void Game::EnterAdjacentRoom(int d) {
    if (d<0 || d>=4 || !roomDoorOpen[d]) return;
    int x=roomX+dx[d], y=roomY+dy[d];
    if (doorLocked[d]) {
        if (!keys) return;
        --keys;
        unlocked.emplace(x,y);
    }
    if (controlHelp.active) { ++controlHelp.rc; if (controlHelp.rc>=2) controlHelp.active=false; }
    EnterRoom(x,y,d);
    CheckLevelUp();
}

void Game::EnterRoom(int x, int y, int from) {
    RoboCrashCheckpoint(std::format("enter room target={},{} from={} before room={},{} enemies={} bullets={} blocks={} pickups={}",
        x,y,from,roomX,roomY,enemies.size(),bullets.size(),blocks.size(),pickups.size()));
    auto room = FindRoom(x,y);
    if (!room) {
        RoboCrashCheckpoint(std::format("enter room missing target={},{}",x,y));
        return;
    }
    roomX=x; roomY=y;
    roomTicks=0;
    if (commWindow.active) { StopCommVoice(); commWindow = {}; }
    traps.clear();
    enraged=false;
    playerVelocity={};
    recoil={};
    enemies.clear(); bullets.clear(); pickups.clear(); effects.clear(); particles.clear();
    StopPropAmbient();
    blocks.clear(); tiles.clear();
    roomTraps.clear();
    routeOrigin = -1;
    nextEnemyId = 0;
    constexpr int pits[]{0,1,2,3,4,1,0,3,4,2};
    pitIndex = pits[episode];
    if (room->layout < 0 || room->layout >= int(std::size(floorLayouts))) {
        RoboCrashCheckpoint(std::format("enter room invalid layout room={},{} layout={}",x,y,room->layout));
        return;
    }
    floorGrid = floorLayouts[room->layout];
    for (int i=0; i<165; ++i) {
        if (floorGrid[i]=='.') continue;
        int left=10+i%15*52, top=14+i/15*52;
        tiles.push_back({{left+26.f,top+26.f},floorGrid[i]-'A',xx::Frame(assets.floor.tex,left,top,52,52)});
    }
    roomDecals.clear();
    if (room->layout>=0 && room->layout<int(std::size(layoutDecals))) roomDecals=layoutDecals[room->layout];
    roomLights.clear();
    if (room->layout>=0 && room->layout<int(std::size(layoutLights))) {
        for (auto const& def : layoutLights[room->layout]) {
            RoboRoomLightState s;
            s.kind=def.kind; s.image=def.image; s.pos={def.x,def.y};
            s.rotation=def.rotation; s.scaleX=def.scaleX; s.scaleY=def.scaleY;
            s.randTicks=Roll(0,1000); s.cutoff=Roll(2,9);
            roomLights.push_back(s);
        }
    }
    for (auto& o : room->objects) {
        if (o.type!=40 || broken.contains({x,y,o.y*800+o.x})) continue;
        if (o.prop < 0 || o.prop >= int(assets.props.size())) {
            RoboCrashCheckpoint(std::format("enter room invalid prop room={},{} prop={} object={},{}",x,y,o.prop,o.x,o.y));
            continue;
        }
        auto size = assets.props[o.prop].Size();
        blocks.push_back({{float(o.x),float(o.y)},{size.x*.5f,size.y*.5f},o.prop});
    }
    // decalSet LaserTile / FlameThrowerTile: solid 52x52 floor hazards, updated from room entry.
    if (room->layout>=0 && room->layout<int(std::size(layoutTraps))) {
        for (auto const& def : layoutTraps[room->layout]) {
            RoboTileTrap t;
            t.kind=def.kind; t.pos={def.x,def.y};
            t.rotation=def.rotation; t.scaleX=def.scaleX; t.scaleY=def.scaleY;
            t.phaseA=Roll(0,100); t.phaseB=Roll(0,100);
            roomTraps.push_back(t);
            blocks.push_back({{def.x,def.y},{26.f,26.f},def.kind==1 ? -1 : -2});
        }
        // LaserTile.target(): first other LaserTile in the firing column (dx==0) or row (dy==0).
        auto axis=[](float v) { return v<-.9f ? -1 : v>.9f ? 1 : 0; };
        for (int i=0;i<int(roomTraps.size());++i) {
            auto& a=roomTraps[i];
            if (a.kind!=1) continue;
            float angle=a.rotation+180.f+(a.scaleY<0 ? 180.f : 0.f);
            float rad=angle*kDeg;
            int dirX=axis(std::sin(rad)), dirY=axis(std::cos(rad));
            int squareX=int((a.pos.x-10)/52), squareY=int((a.pos.y-14)/52);
            for (int j=0;j<int(roomTraps.size());++j) {
                if (j==i || roomTraps[j].kind!=1) continue;
                auto& b=roomTraps[j];
                if ((dirX==0 && int((b.pos.x-10)/52)==squareX) ||
                    (dirY==0 && int((b.pos.y-14)/52)==squareY)) { a.target=j; break; }
            }
        }
    }
    player = FreePosition(from<0 ? XY{400,300} : entrance[(from+2)%4],14);
    legPosition=player;
    UpdateMounts();
    shopPos=shuttlePos={};
    roomHasRespawn=false; roomHasShip=false; respawnPos={};
    shopReady=false;
    finalWave=0;
    bool safe=cleared.contains({x,y});
    using Kind = RoboEnemy::Kind;
    for (auto& o : room->objects) {
        XY pos{float(o.x),float(o.y)};
        if (o.type==39) shopPos=pos;
        if (o.type==31) shuttlePos=pos;
        if (o.type==28) { roomHasRespawn=true; respawnPos=pos; }
        if (o.type==5 || o.type==6 || o.type==10) {
            int index=int(&o-room->objects.data());
            if (!collected.contains({x,y,index}))
                pickups.push_back({o.type==10 ? RoboPickup::Kind::Key : o.type==5 ? RoboPickup::Kind::Chest :
                                   RoboPickup::Kind::Cash,FreePosition(pos,14),index});
        }
        if (safe) continue;
        switch (o.type) {
        case 24: SpawnEnemy(Kind::Droid,pos,24); break;
        case 0: case 32: case 34: case 36: case 38: SpawnEnemy(Kind::Hulk,pos,o.type); break;
        case 1: case 12: case 13: case 30: case 35: SpawnEnemy(Kind::Spider,pos,o.type); break;
        case 2: case 4: SpawnEnemy(Kind::Alien,pos,o.type); break;
        case 11: case 14: case 15: case 25: case 26: case 27: case 29: case 33: case 37:
            SpawnEnemy(Kind::Droid,pos,o.type); break;
        }
    }
    ApplyDifficulty();
    if (enemyDensity != 1.f && !enemies.empty()) {
        auto baseCount=enemies.size();
        if (enemyDensity < 1.f) {
            auto keep=std::max<size_t>(1,size_t(std::ceil(baseCount*enemyDensity)));
            if (keep<enemies.size()) enemies.resize(keep);
        } else {
            auto target=std::min<size_t>(64,size_t(std::ceil(baseCount*enemyDensity)));
            auto originals=enemies;
            for (size_t i=enemies.size(); i<target; ++i) {
                auto const& source=originals[i%originals.size()];
                float angle=float(i)*.9f;
                SpawnEnemy(source.kind,{source.pos.x+std::cos(angle)*18.f,source.pos.y+std::sin(angle)*18.f},
                    source.originalType,source.toughness);
            }
        }
        RoboCrashCheckpoint(std::format("enemy density applied factor={:.2f} base={} final={}",
            enemyDensity,baseCount,enemies.size()));
    }
    roomCleared=enemies.empty() && !(episode==9 && room->Has(3) && !completed);
    if (roomCleared) cleared.emplace(x,y);
    RefreshDoors();
    roomHasShip = episode==0 && room->Has(0);
    for (int i=0;i<8;++i) shipGlowPhase[i]=Roll(0,100);
    for (int i=0;i<4;++i) respawnGlowPhase[i]=Roll(0,100);
    for (int i=0;i<3;++i) shopGlowPhase[i]=Roll(0,100);
    for (int d=0;d<4;++d) doorOpen[d]=roomDoorOpen[d]?100.f:0.f;
    // GameLevel constructor: doorClose plays when entering a room whose cleared exits are open.
    if (from>=0 && std::any_of(roomDoorOpen.begin(),roomDoorOpen.end(),[](bool open){return open;})) PlaySfx(sndDoorClose);
    UpdateCavernAmbient();
    StartPropAmbient();
    RoboCrashCheckpoint(std::format("enter room ready room={},{} layout={} tiles={} blocks={} enemies={} pickups={} doors={} floor={}",
        roomX,roomY,room->layout,tiles.size(),blocks.size(),enemies.size(),pickups.size(),
        std::count(roomDoorOpen.begin(),roomDoorOpen.end(),true),floorGrid.size()));
    if (started) {
        visited.insert({x,y});
        TriggerHelp();
        SaveGame();
    }
}
