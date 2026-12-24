#include "game.h"

int Game::GoalQuota() const {
    if (episode==4) return 3;
    return episode==2 || episode==7 || episode==8 ? 4 : 1;
}

std::string Game::ObjectiveText() const {
    const char* goal=episode==2?"MANUFACTURING UNITS DESTROYED":
        episode==4?"SHUTTLES RESCUED":episode==7?"ASSASSIN BOTS DESTROYED":
        episode==8?"RARE WEAPONS FOUND":"FINAL ROOMS CLEARED";
    return std::format("{} / {}   {}",objectives.size(),GoalQuota(),goal);
}

void Game::UpdateMission() {
    using Pickup=RoboPickup::Kind;
    auto& room=*FindRoom(roomX,roomY);
    bool final=episode==9 && room.Has(3);
    if (final && !completed) {
        if (!finalWave && enemies.empty()) finalWave=1;
        if (finalWave && finalWave<=1000 && ++finalWave%100==0) {
            XY pos{};
            float best=-1;
            for (int tries=0;tries<100;++tries) {
                auto p=tiles[Roll(0,int(tiles.size())-1)].pos;
                if (IsSolidAt(p,20)) continue;
                float dist=std::hypot(player.x-p.x,player.y-p.y);
                if (dist>best) { pos=p; best=dist; }
                if (best>400) break;
            }
            SpawnEnemy(RoboEnemy::Kind::Hulk,pos,34,1);
        }

    }

    bool dirty=CollectLoot();
    if (!roomCleared && enemies.empty() && (!final || finalWave>1000)) {
        roomCleared=true;
        if (cleared.emplace(roomX,roomY).second) {
            shield=std::min(1.f,shield+Bonus(17)/Capacity());
        }
        RefreshDoors();
        dirty=true;
    }
    std::erase_if(pickups,[&](auto& p) {
        bool chest=p.kind==Pickup::Chest;
        if (std::hypot(player.x-p.pos.x,player.y-p.pos.y)>=(chest?52.f:28.f)) return false;
        if (chest && !roomCleared) return false;
        if (p.kind==Pickup::Key) {
            ++keys;
            RefreshDoors();
        } else if (chest && room.Has(7)) {
            if (std::none_of(gear.begin()+bagStart,gear.begin()+stockStart,[](auto& it){return !it.id;})) {
                notice="BACKPACK FULL";
                noticeTicks=150;
                return false;
            }
            AddToBag(GenerateItem(false,true));
            notice="RARE WEAPON FOUND";
            noticeTicks=150;
        } else {
            for (int i=0;i<(chest?10:1);++i)
                credits+=Roll(20+10*episode,60+40*episode)*(100+Bonus(18))/100;
        }
        collected.emplace(roomX,roomY,p.index);
        dirty=true;
        return true;
    });
    if (roomCleared && (room.Has(3) || room.Has(4)) &&
        !std::ranges::any_of(bullets,[](auto& b){return b.enemy;}) &&
        !std::ranges::any_of(pickups,[](auto& p){return p.kind==Pickup::Chest;})) {
        if (objectives.emplace(roomX,roomY).second) {
            dirty=true;
            notice=ObjectiveText();
            noticeTicks=250;
        }
        if (int(objectives.size())>=GoalQuota()) {
            completed=dirty=true;
            currentMission=std::max(currentMission,std::min(10,episode+1));
            screen=RoboScreen::Complete;
            if (assets.winSound && !headless) PlayAudio(assets.winSound,.45f);
        }
    }
    if (dirty) SaveGame();
    if (shopPos.x && roomCleared && screen==RoboScreen::Game) {
        float distance=std::hypot(player.x-shopPos.x,player.y-shopPos.y);
        if (distance>52) shopReady=true;
        if (shopReady && distance<36) OpenShop();
    }
}

void Game::NextMission() {
    currentMission=std::max(currentMission,std::min(10,episode+1));
    episode=(episode+1)%10;
    completed=false;
    unlocked.clear();
    objectives.clear();
    collected.clear();
    roomLoot.clear(); broken.clear();
    drops.clear();
    cleared.clear();
    stockTicks=keys=noticeTicks=0;
    std::fill(gear.begin()+stockStart,gear.end(),Item{});
    shield=1;
    BuildEpisodeMap();
    screen=RoboScreen::Game;
    for (auto coord : roomCoords) {
        int x=int(coord.x), y=int(coord.y);
        if (FindRoom(x,y)->Has(0)) { EnterRoom(x,y); break; }
    }
}

void Game::LayoutMap() {
    auto [left,right]=std::ranges::minmax_element(roomCoords,{},[](XY p){return p.x;});
    auto [top,bottom]=std::ranges::minmax_element(roomCoords,{},[](XY p){return p.y;});
    float factor=std::min({1.f,670.f/(39*(right->x-left->x+1)),350.f/(29*(bottom->y-top->y+1))});
    mapScale={factor,factor};
    mapCells.clear();
    for (XY p : roomCoords) {
        int x=int(p.x), y=int(p.y);
        auto& room=*FindRoom(x,y);
        bool here=roomX==x && roomY==y;
        bool explored=cleared.contains({x,y});
        bool portal=!here && explored && (room.Has(0) || std::ranges::any_of(room.objects,[](auto& o){return o.type==28;}));
        XY pos{400+(p.x-(left->x+right->x)*.5f)*39*factor,
               277+(p.y-(top->y+bottom->y)*.5f)*29*factor};
        MapCell cell{pos,x,y,portal,explored?assets.mapRoom:assets.mapHidden};
        if (here) cell.marker=assets.mapHere;
        else if (portal) cell.marker=room.Has(0)?assets.mapShop:assets.mapPortal;
        else if (room.Has(3) || room.Has(4)) cell.marker=objectives.contains({x,y})?assets.mapComplete:assets.mapGoal;
        mapCells.push_back(cell);
    }
}
