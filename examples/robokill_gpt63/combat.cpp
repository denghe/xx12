#include "game.h"
#include "crashlog.h"

namespace {
constexpr float pi = 3.14159265f;
using FX = RoboEffect::Kind;
using State = RoboEnemy::State;
using Kind = RoboEnemy::Kind;
float Distance(XY a, XY b) { return std::hypot(a.x-b.x,a.y-b.y); }
XY Offset(XY p, float angle, float distance) {
    return {p.x + std::cos(angle)*distance,p.y + std::sin(angle)*distance};
}
}

void Game::LoadCombatAssets() {
    auto sequence = [&](auto& frames, std::string_view base, int count, int first=1) {
        for (int i=first; i<first+count; ++i)
            frames.push_back(LoadFrame(std::format("{}{:03}.png",base,i)));
    };
    assets.floor=LoadFrame("floor_base.jpg");
    assets.spawnSound=LoadSound("enemySpawn_enemySpawn_embed.opus");
    assets.gasSound=LoadSound("gasTankDestroy_gasTankDestroy_embed.opus");
    for (auto [type,clip] : std::initializer_list<std::pair<int,const char*>>{
        {0,"hulkFire"},{27,"shooteyGruntFire"},{38,"shieldGunnerFire"},{30,"grenadeShoot"},{11,"turretFire"},{26,"bigTurretFire"},{14,"hoverFire"},{15,"spiderGunnerFire"},
        {25,"hunterFire"},{29,"bigHoverFire"},{33,"laserEnemyFire"},{34,"sleeperFire"}})
        assets.attackSounds[type]=LoadSound(std::format("{}_{}_embed.opus",clip,clip));
    assets.walls=LoadFrame("walls.png");
    for (int i=0; i<5; ++i) assets.pits[i]=LoadFrame(std::format("pit_{:02}.jpg",i+1));
    for (int i=0; i<17; ++i) assets.tiles[i]=LoadFrame(std::format("floor_tile_{:02}.png",i+1));
    // FFDec uses numeric filenames for bitmaps shared by several SymbolClass entries.
    for (int i=0; i<29; ++i)
        assets.props[i]=LoadFrame(i==11 ? "145.png" : i==14 ? "240.png" : std::format("prop_{:02}.png",i+1));
    auto& body=assets.bodies;
    sequence(body[0],"hulk_head",4);
    body[1].push_back(LoadFrame("442.png"));
    sequence(body[1],"charge_shield",7,2);
    sequence(body[12],"spider",16);
    sequence(body[13],"swarm",16);
    sequence(assets.legs,"grunt_legs",20);
    sequence(assets.ring,"ringanim",11);
    sequence(assets.smoke,"smoke_c",15);
    sequence(assets.trail,"inertia_trail_",4);
    for (auto [type,name] : std::initializer_list<std::pair<int,const char*>>{
        {2,"401"},{4,"grunt_head"},{11,"249"},{14,"fly_bot"},{15,"spidergunner"},
        {24,"coms_tower"},{25,"hunter_head"},{26,"turrettop_2"},{27,"grunt_head_2"},{29,"flybot_2"},
        {30,"spider_spit"},{32,"walker"},{33,"minelayer"},{34,"sleeper"},
        {35,"hoverswarm"},{36,"inertia"},{37,"401"},{38,"442"}})
        body[type].push_back(LoadFrame(std::string(name)+".png"));
    sequence(assets.shots[30],"spider_shot",4);
    for (auto [type,name] : std::initializer_list<std::pair<int,const char*>>{
        {0,"pulsebullet_H"},{11,"droidshot"},{14,"droidshot"},{15,"spidergunnershot"},
        {25,"hunter_bullet"},{26,"big_turret_bullet"},{29,"droidshot"},{32,"sleeperbullet"},
        {33,"85"},{34,"sleeperbullet"},{36,"droidshot"}})
        assets.shots[type].push_back(LoadFrame(std::string(name)+".png"));
    assets.rocketSound=LoadSound("rocketShoot_rocketShoot_embed.opus");
    assets.beam=LoadFrame("85.png");
    assets.turretBase=LoadFrame("turretmedium.png");
    assets.light=LoadFrame("sleeper_light.png");
    assets.glow=LoadFrame("minelayerglow.png");
    assets.flash=LoadFrame("gun_flash_2.png");
    assets.flame=LoadFrame("gastankdestroy.png");
}

void Game::SpawnEnemy(Kind kind, XY pos, int type, int toughness) {
    RoboEnemy e;
    e.kind=kind; e.originalType=type; e.id=++nextEnemyId;
    e.radius=kind==Kind::Hulk ? 20.f : kind==Kind::Spider ? 12.f : 15.f;
    e.flying=type==14 || type==29 || type==35 || type==37 || type==36;
    e.pos=e.spritePos=FreePosition(pos,e.radius,e.flying);
    e.legPos=e.pos;
    e.animTime=float(e.id%11)*.07f;
    e.speed=kind==Kind::Spider ? 61.f : kind==Kind::Hulk ? 26.f : 39.f;
    if (type==11 || type==26 || type==2 || type==37 || type==24) e.speed=0;
    if (type==34) e.state=State::Idle;
    if (type==35) e.speed=160;
    SetToughness(e,toughness);
    e.heading=std::atan2(player.y-e.pos.y,player.x-e.pos.x);
    e.legAngle=e.heading+pi*.5f;
    e.phase=Roll(0,1000);
    e.offset=Roll(0,type==11 || type==26 || type==32?199:1000);
    e.rearOffset=Roll(0,199);
    if (type==0) e.delay=Roll(50,150);
    if (type==14 || type==15 || type==29) e.delay=Roll(0,299);
    if (type==33) e.period=Roll(200,260);
    enemies.push_back(e);
}

void Game::UpdateEnemy(RoboEnemy& e, float dt) {
    int t=e.originalType;
    float dist=Distance(e.pos,player);
    float aimAngle=std::atan2(player.y-e.pos.y,player.x-e.pos.x);
    if (e.frozen>0) { --e.frozen; return; }
    ++e.ticks;
    e.animTime+=dt;
    e.flashTimer=std::max(0.f,e.flashTimer-dt);
    e.attackPulse=std::max(0.f,e.attackPulse-dt);
    e.angle=aimAngle+pi*.5f;
    float wave=std::sin(e.animTime*5);
    bool spawner=t==2 || t==37;
    if (t==34 && e.state==State::Idle) {
        e.glow=.22f+.18f*wave;
        if (e.hp==e.maxHp) { ++e.phase; return; }
        e.state=State::Chase;
        effects.push_back({FX::Charge,e.pos,.45f,.45f,52,{255,95,50,210}});
    }
    e.direct=ClearRectangle(int((e.pos.y-14)/52)*15+int((e.pos.x-10)/52),routeOrigin,e.flying);
    if (t==32 && e.ticks==1) e.mounts={Offset(e.pos,aimAngle,16),Offset(e.pos,aimAngle,-16)};
    Attack(e,aimAngle,dist);
    e.angle=e.heading+pi*.5f;
    MoveEnemy(e,aimAngle,dist);
    if (t==36 && e.ticks%5==0)
        effects.push_back({FX::Trail,e.pos,.22f,.22f,23,{140,220,255,210},e.angle});
    if (Distance(e.pos,player)<e.radius+14) {
        HitPlayer(Capacity()*.1f+e.hp,e.pos);
        e.contact=true;
        e.hp=-1;
    }
    e.spritePos=Offset(e.pos,aimAngle,-e.attackPulse*21);
    if (e.flying) e.spritePos.y+=wave*3.f;
    if (spawner) {
        e.angle=e.animTime*(t==37?-1.f:1.f);
        e.spriteScale=1.f+.045f*wave;
    }

    if (t==35) e.angle+=.25f*std::sin(e.animTime*14);
    if (t==29) e.spritePos.y+=std::sin(e.animTime*2.4f)*4;
    if (t==38) e.spriteScale=e.state==State::Attack?1.15f:1.f+.06f*wave;
    if (t==33) e.glow=std::clamp((200-e.cycle)/160.f,0.f,1.f);
    if (t==34) e.glow=std::min(1.f,e.cycle/100.f);
    e.frame=t==0 ? e.ticks/4 : int(e.legPhase);
}

void Game::HitEnemy(RoboEnemy& e,RoboBullet const& shot) {
    e.hp-=shot.damage;
    if (e.originalType==13 || e.originalType==35) enraged=true;
    if (e.originalType==12) e.runAway=2;
    e.flashTimer=.06f;
    if ((shot.mods&Item::Freeze) && e.originalType!=25 && e.originalType!=34 && !e.wasFrozen) {
        e.frozen=100;
        e.wasFrozen=true;
    }
    if ((shot.mods&Item::Knockback) && e.speed>0 && e.originalType!=32)
        MoveActor(e.pos,{std::sin(shot.angle)*10,-std::cos(shot.angle)*10},e.radius,e.flying);
}

void Game::DamageBlock(Block& block, int amount) {
    int f=block.frame;
    bool gas=f==6 || f==7 || f==18;
    if (block.hp<0 || (f>3 && !gas)) return;
    block.hp-=amount;
    if (block.hp>=0) return;
    routeOrigin=-1;
    if (gas) {
        if (assets.gasSound && !headless) PlayAudio(assets.gasSound,.25f);
        Blast(block.pos,100,10,false);
    }
    else {
        effects.push_back({FX::Explosion,block.pos,.36f,.36f,54,{255,201,145,230}});
        DropLoot(block.pos,0,true);
    }
    broken.emplace(roomX,roomY,int(block.pos.y)*800+int(block.pos.x));
}

void Game::Blast(XY pos, float radius, float damage, bool enemy) {
    effects.push_back({FX::Explosion,pos,.5f,.5f,radius*2,{255,191,107,255}});
    if (assets.explosion && !headless) PlayAudio(assets.explosion,.28f);
    if (enemy) {
        if (Distance(player,pos)<radius) HitPlayer(damage,pos);
    } else {
        for (auto& e : enemies) if (Distance(e.pos,pos)<radius) {
            e.hp-=damage; e.flashTimer=.12f;
        }
        for (auto& b : blocks) if (Distance(b.pos,pos)<radius) DamageBlock(b,10);
    }
}

void Game::StepCombat(float dt) {
    if ((gameTicks % 30) == 0)
        RoboCrashCheckpoint(std::format("combat begin tick={} room={},{} enemies={} bullets={} blocks={} effects={} player={:.1f},{:.1f}",
            gameTicks,roomX,roomY,enemies.size(),bullets.size(),blocks.size(),effects.size(),player.x,player.y));
    BuildRoutes();
    for (auto& fx : effects) fx.life-=dt;
    std::erase_if(effects,[](auto& fx){return fx.life<=0;});
    std::vector<std::tuple<int,XY,int>> pending;
    for (auto& e : enemies) {
        if (e.hp<0) continue;
        UpdateEnemy(e,dt);
        if (e.hp<0 || e.frozen) continue;
        if (e.originalType==12 && e.created && e.toughness && e.ticks%80==0 && enemies.size()+pending.size()<48)
            pending.emplace_back(13,e.pos,e.toughness-1);
        if ((e.originalType==2 || e.originalType==37) && (e.ticks+e.offset)%200==0 &&
            e.created<15 && enemies.size()+pending.size()<48) {
            int child=e.originalType==37?35:e.cycle?13:4;
            if (child==4 && std::ranges::any_of(enemies,[](auto& other){return other.originalType==13 || other.originalType==35;})) e.cycle=child=13;
            pending.emplace_back(child,Offset(e.pos,e.created*2.4f,36),e.toughness);
            if (assets.spawnSound && !headless) PlayAudio(assets.spawnSound,.18f);
            ++e.created;
            effects.push_back({FX::Spawn,e.pos,.55f,.55f,76,{100,220,255,250}});
        }
    }
    for (auto [type,pos,toughness] : pending) SpawnEnemy(type==4?Kind::Alien:Kind::Spider,pos,type,toughness);
    pending.clear();
    for (auto& b : bullets) {
        b.age+=dt;
        b.life-=dt;
        b.frame=int(b.age*24);
        ++b.ticks;
        if (b.beamDuration) {
            float progress=float(b.ticks)/b.beamDuration;
            float head=std::min(1.f,3*progress), tail=std::clamp(1.5f*progress-.5f,0.f,1.f);
            XY d{b.target.x-b.origin.x,b.target.y-b.origin.y};
            b.pos={b.origin.x+d.x*(head+tail)*.5f,b.origin.y+d.y*(head+tail)*.5f};
            float projectileHeight=1.f;
            if (!b.enemy && b.item>=0 && b.item<int(assets.projectiles.size()) && assets.projectiles[b.item].tex)
                projectileHeight=std::max(1.f,assets.projectiles[b.item].Size().y);
            b.beamScale={1,(head-tail)*std::hypot(d.x,d.y)/(b.enemy?71.f:projectileHeight)};
            if (b.ticks==b.beamDuration/3+1) {
                if (b.enemy) {
                    if (Distance(player,b.pos)<52) HitPlayer(b.damage,b.origin);
                } else {
                    for (auto& e : enemies) if (Distance(e.pos,b.target)<50) {
                        if ((e.originalType==1 || e.originalType==38) && e.state==State::Idle) continue;
                        HitEnemy(e,b);
                    }
                    for (auto& block : blocks) if (Distance(block.pos,b.target)<50) DamageBlock(block,5);
                }
                effects.push_back({FX::Hit,b.target,.16f,.16f,32});
            }
            if (b.ticks>b.beamDuration) b.life=0;
            continue;
        }
        if (b.missile && b.ticks>1) {
            b.velocity.x+=7*std::sin(b.angle);
            b.velocity.y-=7*std::cos(b.angle);
        }
        int count=std::max(1,int(std::ceil(std::hypot(b.velocity.x,b.velocity.y)*dt/3)));
        for (int i=0;i<count && b.life>0;++i) {
            b.pos.x+=b.velocity.x*dt/count;
            b.pos.y+=b.velocity.y*dt/count;
            bool wallX=b.pos.x<10 || b.pos.x>790;
            bool wallY=b.pos.y<14 || b.pos.y>586;
            if (wallX || wallY) {
                if (b.source!=15 || b.bounced) { b.life=0; break; }
                if (b.ticks<10) continue;
                if (wallX) b.velocity.x=-b.velocity.x;
                if (wallY) b.velocity.y=-b.velocity.y;
                b.pos={std::clamp(b.pos.x,10.f,790.f),std::clamp(b.pos.y,14.f,586.f)};
                b.angle=std::atan2(b.velocity.y,b.velocity.x)+pi*.5f;
                b.bounced=true;
                continue;
            }
            if (auto block=BlockAt(b.pos,3)) {
                constexpr int boxDamage[]{1,1,10,5,4};
                auto weaponDamage=b.weaponIndex>=0 && b.weaponIndex<int(std::size(boxDamage)) ? boxDamage[b.weaponIndex] : boxDamage[0];
                DamageBlock(*block,b.enemy ? (b.source==26 || b.source==25?5:1) : weaponDamage);
                effects.push_back({FX::Hit,b.pos,.16f,.16f,18});
                b.life=0;
                break;
            }
            if (b.enemy) {
                if (Distance(player,b.pos)<17) {
                    HitPlayer(b.damage,b.pos);
                    effects.push_back({FX::Hit,b.pos,.18f,.18f,21});
                    b.life=0;
                }
                continue;
            }
            for (auto& e : enemies) {
                if (e.hp<0 || Distance(e.pos,b.pos)>e.radius+3 || std::ranges::find(b.hits,e.id)!=b.hits.end()) continue;
                if ((e.originalType==1 || e.originalType==38) && e.state==State::Idle && !b.explosive) {
                    b.angle+=pi+(Roll(0,1)?1:-1)*Roll(20,40)*pi/180;
                    float speed=std::hypot(b.velocity.x,b.velocity.y);
                    b.velocity={std::sin(b.angle)*speed,-std::cos(b.angle)*speed};
                    b.hits.push_back(e.id);
                    effects.push_back({FX::Charge,e.pos,.18f,.18f,48,{130,228,255,220}});
                    break;
                }
                if (!b.explosive) HitEnemy(e,b);
                effects.push_back({FX::Hit,b.pos,.19f,.19f,20});
                if (!b.piercing) { b.life=0; break; }
                b.hits.push_back(e.id);
            }
        }
        if (b.life<=0) {
            if (b.explosive) Blast(b.pos,b.splashRadius,b.damage,b.enemy);
            if (b.missile) effects.push_back({FX::Explosion,b.pos,.32f,.32f,44});
            if (b.source==30 && !enemies.empty() && enemies.size()<48) {
                SpawnEnemy(Kind::Spider,b.pos,13,1);
                effects.push_back({FX::Spawn,enemies.back().pos,.36f,.36f,48,{164,230,94,245}});
            }
        }
    }
    std::erase_if(bullets,[](auto& b){return b.life<=0;});
    std::erase_if(blocks,[](auto& b){return b.hp<0;});
    for (auto& e : enemies) if (e.hp<0) {
        effects.push_back({FX::Explosion,e.pos,.42f,.42f,e.radius*3,{255,170,100,245}});
        if (e.originalType==12 && !e.created) Shoot(e,e.heading,0,0,1,true);
        if (e.originalType==30 && !e.contact) for (int i=0;i<3;++i)
            pending.emplace_back(13,Offset(e.pos,i*2*pi/3,26),e.toughness+1);
        ++score;
        int t=e.originalType;
        if (!e.speed) routeOrigin=-1;
        if (!e.contact && !e.flying) DropLoot(e.pos,t==13?0:t==25 || t==32 || t==34?2:1);
        if (!e.contact && level-1<=(episode+1)*3+2)
            queuedXP+=e.xpReward;
        if (assets.explosion && !headless) PlayAudio(assets.explosion,.25f);
    }
    std::erase_if(enemies,[](auto& e){return e.hp<0;});
    for (auto [type,pos,toughness] : pending) SpawnEnemy(Kind::Spider,pos,type,toughness);
    for (auto pos : traps) {
        constexpr int types[]{13,13,11,0,15,29,35,36,32,36};
        int type=types[episode];
        for (int n=0;n<(episode==1 || episode==6?4:1);++n)
            SpawnEnemy(type==13 || type==35?Kind::Spider:Kind::Droid,pos,type,episode==9?2:1);
        enraged=true;
        roomCleared=false;
        RefreshDoors();
    }
    traps.clear();
    for (auto& fx : effects) {
        float progress=1-fx.life/fx.maxLife;
        fx.frame=std::clamp(int(progress*100),0,99);
        fx.size=fx.radius*(.65f+.5f*progress);
    }
    if ((gameTicks % 30) == 0)
        RoboCrashCheckpoint(std::format("combat end tick={} room={},{} enemies={} bullets={} blocks={} effects={} player={:.1f},{:.1f}",
            gameTicks,roomX,roomY,enemies.size(),bullets.size(),blocks.size(),effects.size(),player.x,player.y));
}

void Game::DrawCombat() {
    auto frameAt = [](auto& frames, int index) -> xx::Frame* {
        return index >= 0 && index < int(frames.size()) ? &frames[index] : nullptr;
    };
    auto vectorFrameAt = [](std::vector<xx::Frame>& frames, int index) -> xx::Frame* {
        return index >= 0 && index < int(frames.size()) ? &frames[index] : nullptr;
    };
    if (auto* frame=frameAt(assets.pits,pitIndex)) DrawFrameStage(*frame,{0,0},{0,0});
    for (auto& tile : tiles) DrawFrameStage(tile.base,tile.pos);
    for (auto& tile : tiles) if (auto* frame=frameAt(assets.tiles,tile.frame))
        DrawFrameStage(*frame,tile.pos,{.5f,.5f},{1,1},{160,173,185,255});
    DrawFrameStage(assets.walls,{0,0},{0,0});
    constexpr XY doors[]{{400,28},{772,300},{400,572},{28,300}};
    for (int d=0; d<4; ++d) if (doorLocked[d] || roomDoorOpen[d]) {
        DrawFrameStage(assets.door,doors[d],{.5f,.5f},{.8f,.8f},
            roomDoorOpen[d]?xx::RGBA8{125,255,182,255}:xx::RGBA8{255,89,65,255},d*pi*.5f);
    }
    if (shopPos.x) DrawFrameStage(assets.shop,shopPos);
    if (shuttlePos.x) DrawFrameStage(assets.shuttle,shuttlePos);
    for (auto& b : blocks) if (auto* frame=frameAt(assets.props,b.frame)) DrawFrameStage(*frame,b.pos);
    for (auto& e : enemies) {
        int t=e.originalType;
        auto* frames=t>=0 && t<int(assets.bodies.size()) ? &assets.bodies[t] : nullptr;
        auto color=e.frozen ? xx::RGBA8{90,215,255,255} : e.flashTimer>0 ? xx::RGBA8{255,128,105,255}:xx::RGBA8_White;
        if ((t==4 || t==27 || t==25 || t==0 || (t==34 && e.state!=State::Idle) || t==1 || t==38) && !assets.legs.empty())
            DrawFrameStage(assets.legs[std::clamp(int(e.legPhase)%int(assets.legs.size()),0,int(assets.legs.size())-1)],e.legPos,{.5f,.5f},{1,1},color,e.legAngle);
        if ((t==15 || t==30) && !assets.bodies[12].empty())
            DrawFrameStage(assets.bodies[12][std::clamp(e.frame%int(assets.bodies[12].size()),0,int(assets.bodies[12].size())-1)],e.legPos,{.5f,.5f},{1,1},color,e.legAngle);
        if (t==32 && !assets.legs.empty()) for (auto pos : e.mounts)
            DrawFrameStage(assets.legs[std::clamp(int(e.legPhase)%int(assets.legs.size()),0,int(assets.legs.size())-1)],pos,{.5f,.5f},{1,1},color,e.legAngle);
        if (t==11 || t==26) DrawFrameStage(assets.turretBase,e.pos);
        xx::Frame* body=nullptr;
        if (frames && !frames->empty()) {
            if ((t==1 || t==38) && e.state==State::Idle && !assets.bodies[1].empty())
                body=&assets.bodies[1][std::clamp(std::min(e.cycle,e.period-e.cycle),0,int(assets.bodies[1].size())-1)];
            else body=&(*frames)[std::clamp(e.frame%int(frames->size()),0,int(frames->size())-1)];
        }
        if (body) DrawFrameStage(*body,e.spritePos,{.5f,.5f},{e.spriteScale,e.spriteScale},color,e.angle);
        if (t==32 && !assets.bodies[11].empty()) for (auto pos : e.mounts)
            DrawFrameStage(assets.bodies[11][0],pos,{.5f,.5f},{.65f,.65f},color,e.heading+pi*.5f);
        if (e.hp<e.maxHp) {
            float w=32*e.hp/e.maxHp;
            DrawRectStage({e.pos.x,e.pos.y-28},{32,3},{25,14,18,230});
            DrawRectStage({e.pos.x-16+w*.5f,e.pos.y-28},{w,3},{108,231,142,255});
        }
    }
    for (auto& b : bullets) {
        if (b.beamDuration) continue;
        int shotIndex=b.missile?30:b.enemy?b.source:0;
        auto* frames=shotIndex>=0 && shotIndex<int(assets.shots.size()) ? &assets.shots[shotIndex] : nullptr;
        xx::Frame* sprite=nullptr;
        if (!b.enemy) sprite=frameAt(assets.projectiles,b.item);
        else if (frames && !frames->empty()) sprite=&(*frames)[std::clamp(b.frame%int(frames->size()),0,int(frames->size())-1)];
        if (!sprite) sprite=&assets.enemyBullet;
        DrawFrameStage(*sprite,b.pos,{.5f,.5f},{1,1},xx::RGBA8_White,b.angle);
    }
    // Flash stores light masks as opaque RGB on black. Batch them with additive blending.
    auto previousBlend=blend;
    BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
    for (auto& b : bullets) if (b.beamDuration) {
        if (b.enemy) DrawFrameStage(assets.beam,b.pos,{.5f,.5f},b.beamScale,xx::RGBA8_White,b.angle);
        else if (auto* frame=frameAt(assets.projectiles,b.item)) DrawFrameStage(*frame,b.pos,{.5f,.5f},b.beamScale,xx::RGBA8_White,b.angle);
    }
    for (auto& e : enemies) if (e.glow>0.f) {
        DrawFrameStage(e.originalType==33?assets.glow:assets.light,e.spritePos,{.5f,.5f},{1,1},
            {255,255,255,uint8_t(255*e.glow)},e.angle);
    }
    for (auto& fx : effects) {
        auto color=fx.color;
        color.a=uint8_t(color.a*fx.life/fx.maxLife);
        auto sprite=[&](xx::Frame& image,float size) {
            if (!image.tex) return;
            float ratio=size/image.Size().y;
            DrawFrameStage(image,fx.pos,{.5f,.5f},{ratio,ratio},color,fx.angle);
        };
        switch (fx.kind) {
        case FX::Trail: if (auto* frame=vectorFrameAt(assets.trail,fx.frame*4/100)) sprite(*frame,fx.radius); break;
        case FX::Muzzle: sprite(assets.flash,fx.radius); break;
        case FX::Explosion:
            if (fx.frame<42) sprite(assets.flame,fx.size);
            if (auto* frame=vectorFrameAt(assets.smoke,fx.frame*15/100)) sprite(*frame,fx.size);
            break;
        case FX::Spawn: case FX::Charge: if (auto* frame=vectorFrameAt(assets.ring,fx.frame*11/100)) sprite(*frame,fx.size); break;
        case FX::Acid: if (!assets.shots[30].empty()) sprite(assets.shots[30][std::clamp(fx.frame*4/100,0,int(assets.shots[30].size())-1)],fx.radius); break;
        case FX::Hit: sprite(assets.flash,fx.size); break;
        }
    }
    BlendFunc(previousBlend);
}
