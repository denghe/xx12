#include "game.h"

int Game::GoalQuota() const {
    if (episode==4) return 3;
    return episode==2 || episode==7 || episode==8 ? 4 : 1;
}

std::string Game::ObjectiveText() const {
    if (chinese) {
        static constexpr char const* goals[]{
            "抵达检修升降梯", "建立行动基地", "摧毁机器人生产线", "关闭主控电脑", "掩护穿梭机撤离",
            "控制甲板升降梯", "支援停靠区", "摧毁刺客机器人", "找到稀有武器", "控制指挥室"
        };
        return std::format("{}   {} / {}",goals[episode],objectives.size(),GoalQuota());
    }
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
        // GameLevel.update last room: progress 1..1000; INCOMING! at 100, then a
        // Sleeper teleports in every 100 ticks (lastRoomProgress <= 1000).
        if (finalWave>0 && finalWave<=1000) {
            ++finalWave;
            if (finalWave==100) {
                AddRewardText(Tr("INCOMING!", "敌军增援来袭！"),{255,72,62,255});
                PlaySfx(sndTrap);
            }
            if (finalWave<=1000 && finalWave%100==0) {
                XY pos{};
                float best=-1;
                for (int tries=0;tries<100;++tries) {
                    auto p=tiles[Roll(0,int(tiles.size())-1)].pos;
                    if (IsSolidAt(p,20)) continue;
                    float dist=std::hypot(player.x-p.x,player.y-p.y);
                    if (dist>best) { pos=p; best=dist; }
                    if (best>400) break;
                }
                SpawnEnemy(RoboEnemy::Kind::Hulk,pos,34,1,true);
            }
        }
    }

    bool dirty=CollectLoot();
    if (pendingTutorialInventory) {
        pendingTutorialInventory=false;
        if (screen==RoboScreen::Game) EnterHudScreen(RoboScreen::Inventory);
    }
    if (!roomCleared && enemies.empty() && (!final || finalWave>1000)) {
        roomCleared=true;
        if (cleared.emplace(roomX,roomY).second) {
            shield=std::min(1.f,shield+Bonus(17)/Capacity());
        }
        RefreshDoors();
        dirty=true;
    }
    // MainScene.metaUpdate: a cleared RespawnPoint room with no loose keys becomes
    // the spawn point used after the next death (spawnPoints.setPoint).
    if (roomHasRespawn && roomCleared && enemies.empty() && keys==0 &&
        std::none_of(pickups.begin(),pickups.end(),[](auto& p){return p.kind==Pickup::Key;})) {
        spawnRoomX=roomX; spawnRoomY=roomY;
    }
    std::erase_if(pickups,[&](auto& p) {
        bool chest=p.kind==Pickup::Chest;
        if (std::hypot(player.x-p.pos.x,player.y-p.pos.y)>=(chest?52.f:28.f)) return false;
        if (chest && !roomCleared) return false;
        if (p.kind==Pickup::Key) {
            ++keys;
            RefreshDoors();
            PlaySfx(sndPickupKey); // PickupKey
        } else if (chest && room.Has(7)) {
            if (std::none_of(gear.begin()+bagStart,gear.begin()+stockStart,[](auto& it){return !it.id;})) {
                notice=Tr("BACKPACK FULL", "背包已满");
                noticeTicks=150;
                return false;
            }
            // TreasureChestBase opens with treasureOpen, then the rare weapon is collected.
            PlaySfx(sndTreasureOpen);
            AddToBag(GenerateItem(false,true));
            PlaySfx(sndPickupWeapon);
            notice=Tr("RARE WEAPON FOUND", "找到稀有武器！");
            noticeTicks=150;
        } else {
            if (chest) PlaySfx(sndTreasureOpen);
            for (int i=0;i<(chest?10:1);++i)
                credits+=Roll(20+10*episode,60+40*episode)*(100+Bonus(18))/100;
            if (!chest) PlaySfx(sndPickup); // CashBase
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
            // CommWindow plays missionComplete when the level finishes.
            PlaySfx(sndMissionComplete);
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
    // New LevelGrid: spawn points, per-level trap/pickup limits and death state reset.
    spawnRoomX=spawnRoomY=-1000;
    hasHadTrap=hadWeaponPickup=hadItemPickup=false;
    ambushActive=false; ambushProgress=0;
    playerFalling=0; dying=false; deathTicks=0; respawnSeek=false;
    rewardTexts.clear(); pickupTexts.clear();
    enraged=false; traps.clear();
    BuildEpisodeMap();
    screen=RoboScreen::Game;
    for (auto coord : roomCoords) {
        int x=int(coord.x), y=int(coord.y);
        if (FindRoom(x,y)->Has(0)) { EnterRoom(x,y); break; }
    }
}

void Game::LayoutMap() {
    // Original Map.as draws the LevelGrid bitmap unscaled: 39x29 cells centred at (400,344).
    int minX=999, maxX=-999, minY=999, maxY=-999;
    for (XY p : roomCoords) {
        minX=std::min(minX,int(p.x)); maxX=std::max(maxX,int(p.x));
        minY=std::min(minY,int(p.y)); maxY=std::max(maxY,int(p.y));
    }
    if (roomCoords.empty()) { mapCells.clear(); return; }
    mapGridOrigin={400.f-(maxX-minX+1)*39.f*.5f,344.f-(maxY-minY+1)*29.f*.5f};
    mapCells.clear();
    mapTeleportCell=-1;
    mapTeleportProgress=0;
    for (XY p : roomCoords) {
        int x=int(p.x), y=int(p.y);
        auto& room=*FindRoom(x,y);
        XY leftTop{mapGridOrigin.x+(x-minX)*39.f,mapGridOrigin.y+(y-minY)*29.f};
        MapCell cell{};
        cell.pos={leftTop.x+17.5f,leftTop.y+13.5f};
        cell.leftTop=leftTop; cell.x=x; cell.y=y;
        cell.here=roomX==x && roomY==y;
        cell.visited=visited.contains({x,y});
        cell.portal=cell.visited && !cell.here;
        cell.shopPortal=cell.portal && room.Has(0);
        bool objectiveRoom=room.Has(3)||room.Has(4);
        cell.goal=objectiveRoom && !objectives.contains({x,y});
        cell.complete=objectiveRoom && objectives.contains({x,y});
        mapCells.push_back(cell);
    }
}
