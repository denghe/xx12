#include "game.h"

namespace {
constexpr float pi=3.14159265359f, degree=pi/180;
float Turn(float current,float target,float rate) {
    float delta=std::remainder(target-current,2*pi);
    return std::remainder(current+std::clamp(delta,-rate*degree,rate*degree),2*pi);
}
int Cell(XY p) { return int((p.y-14)/52)*15+int((p.x-10)/52); }
XY Center(int id) { return {36.f+52*(id%15),40.f+52*(id/15)}; }
}

// PlayerBase._update: input controls leg orientation even while sliding against a wall.
void Game::UpdatePlayerMotion(XY move) {
    // PlayerBase._update zeroes the movement keys while beforeTeleporting().
    if (teleportDelta < 0) move = {};
    float length=std::hypot(move.x,move.y);
    if (length>0) {
        move.x/=length;
        move.y/=length;
        legTarget=std::atan2(move.y,move.x)-pi*.5f;
        stride=(stride+1)%60;
    }
    legRotation=Turn(legRotation,legTarget,2);
    playerVelocity.x=(playerVelocity.x+move.x*.2f)*.85f;
    playerVelocity.y=(playerVelocity.y+move.y*.2f)*.85f;
    MoveActor(player,{playerVelocity.x*2,playerVelocity.y*2},14,false,false);
    legPosition={player.x-(player.x-400)/80,player.y-(player.y-300)/60};
    // PlayerBase.handleFiring() returns before updating baseRotation while beforeTeleporting().
    if (teleportDelta >= 0) {
        playerRotation=std::atan2(aim.y-player.y,aim.x-player.x)+pi*.5f;
        // PlayerBase.baseRotation = atan2(mouse - player) - 90 degrees.
        // playerRotation is the firing vector in the C++ sprite convention, so the
        // exported ActionScript rotation is one half-turn behind it.
        bodyRotation=Turn(bodyRotation,playerRotation-pi,10);
    }
    if (playerFlash) --playerFlash;
    for (auto& n : recoil) if (n) --n;
}

// GameObjectBase.isPathOK tests the entire rectangle, not only its center ray.
bool Game::ClearRectangle(int from,int to,bool flying) const {
    if (to<0 || to>=165) return false;
    auto& cells=flying?flyable:walkable;
    for (int x=std::min(from%15,to%15);x<=std::max(from%15,to%15);++x)
        for (int y=std::min(from/15,to/15);y<=std::max(from/15,to/15);++y)
            if (15*y+x!=from && !cells[15*y+x]) return false;
    return true;
}

void Game::MoveEnemy(RoboEnemy& e,float angle,float distance) {
    if (!e.speed) return;
    int t=e.originalType, cell=Cell(e.pos);
    float speed=1, avoid=150, inertia=.9f;
    bool wander=false;
    switch (t) {
    case 0: wander=true; speed=e.cycle?0.f:1.f; break;
    case 1: speed=e.cycle?0.f:2.f; break;
    case 12:
        if (e.created) { wander=true; avoid=100; speed=e.runAway; e.runAway=std::max(1.5f,e.runAway-.001f); }
        else if (distance<(200<<e.toughness)) speed=0;
        break;
    case 13: wander=!enraged; avoid=200; speed=wander?1.f:1.5f; break;
    case 14: case 15: case 29: {
        wander=true;
        avoid=50;
        float ramp=std::clamp(std::abs(e.cycle-100)*.02f-1,0.f,1.f);
        speed=t==15?ramp:2*ramp+(e.cycle?.2f:0);
        if (t!=15) inertia=.95f;
        break;
    }
    case 25: wander=true; speed=2; avoid=0; break;
    case 27:
        if (distance<250) {
            int k=(e.ticks+e.offset)%100;
            speed=std::clamp(std::min((k-30)/25.f,(80-k)/15.f),0.f,1.f);
        }
        break;
    case 30: wander=e.created<16; speed=wander?1.f:2.f; break;
    case 32: wander=true; speed=.35f; break;
    case 33: speed=distance>200 || e.cycle>e.period-40?1.25f:0; break;
    case 34: {
        wander=true; avoid=0;
        auto awake=std::ranges::count_if(enemies,[](auto& other){
            return other.originalType==34 && other.state!=RoboEnemy::State::Idle;
        });
        speed=std::sqrt(float(awake))*std::clamp((e.cycle-100)/100.f,0.f,1.f);
        break;
    }
    case 35: speed=1.6f; inertia=.98f; break;
    case 36: speed=std::sqrt(e.ticks*.01f); inertia=.98f; break;
    case 38: speed=.5f; break;
    }
    if (e.blockedTicks>=20) {
        e.randomTicks=100;
        e.destination=-1;
        e.blockedTicks=0;
    }
    if (e.randomTicks>0) { --e.randomTicks; wander=true; avoid=0; }
    int next=-1;
    if (wander) {
        if (e.destination<0 || e.destination==cell || !ClearRectangle(cell,e.destination,e.flying)) {
            bool change=e.destination!=cell || (!e.wanderX && !e.wanderY);
            int axis=Roll(0,3);
            if (change || axis==0) e.wanderX=Roll(-3,3);
            if (change || axis==1) e.wanderY=Roll(-3,3);
            int x=cell%15+e.wanderX,y=cell/15+e.wanderY;
            e.destination=-1;
            if (x>=0 && x<15 && y>=0 && y<11 && ClearRectangle(cell,y*15+x,e.flying)) {
                auto p=Center(y*15+x);
                if (std::hypot(player.x-p.x,player.y-p.y)>=std::min(avoid,distance))
                    e.destination=y*15+x;
            }
        }
        next=e.destination;
        if (next<0) speed=0;
    } else if (distance>50 && !e.flying) {
        next=e.direct?routeOrigin:nextCell[cell];
        if (next<0) e.randomTicks=100;
    }
    if (next>=0) {
        if (next!=e.waypoint || std::hypot(e.pos.x-e.waypointPos.x,e.pos.y-e.waypointPos.y)<1) {
            e.waypoint=next;
            auto p=Center(next);
            int slack=std::max(0,22-int(e.radius));
            e.waypointPos={p.x+Roll(-slack,slack),p.y+Roll(-slack,slack)};
            if (IsSolidAt(e.waypointPos,e.radius,e.flying)) e.waypointPos=p;
        }
        angle=std::atan2(e.waypointPos.y-e.pos.y,e.waypointPos.x-e.pos.x);
    }
    if (t==36) angle=e.heading;
    float desired=angle+pi*.5f;
    float turn=t==13?5.f:t==12?4.f:2.f;
    if (speed>0) e.legAngle=Turn(e.legAngle,desired,turn);
    float error=std::abs(std::remainder(desired-e.legAngle,pi*2))/degree;
    if (t==13 || t==12) {
        if (speed>0) e.angle=e.legAngle;
        if (error>1) speed/=std::sqrt(error);
    }
    XY previous=e.pos;
    e.velocity.x=(e.velocity.x+std::cos(angle)*speed*(1-inertia))*inertia;
    e.velocity.y=(e.velocity.y+std::sin(angle)*speed*(1-inertia))*inertia;
    MoveActor(e.pos,e.velocity,e.radius,e.flying);
    float moved=std::hypot(e.pos.x-previous.x,e.pos.y-previous.y);
    e.blockedTicks=speed>.1f && moved<.02f?e.blockedTicks+1:0;
    if (moved>.01f) e.legPhase+=speed/(3*(error>4?std::sqrt(error):1.f));
    e.legPos={e.pos.x-(e.pos.x-400)/100,e.pos.y-(e.pos.y-300)/80};
    if (t==32) {
        XY d{16*std::sin(e.legAngle),-16*std::cos(e.legAngle)};
        e.mounts={XY{e.pos.x+d.x,e.pos.y+d.y},XY{e.pos.x-d.x,e.pos.y-d.y}};
        e.angle=e.legAngle;
    }
}

void Game::UpdateExperience() {
    if (levelPause>0) --levelPause;
    bool ticking=false;
    if (enemies.empty() && queuedXP>0 && !levelPause) {
        int step=std::min(queuedXP,XPForLevel()/400);
        queuedXP-=step;
        xp+=step;
        ticking=true;
    }
    // PlayerBase.updateExperience: experienceTick loops while XP drains from the queue.
    if (ticking) {
        int nowMs=int(time*1000.0);
        if (!expVoice || nowMs>=expVoiceUntilMs) {
            expVoice=PlaySfx(sndExperienceTick);
            expVoiceUntilMs=nowMs+220;
        }
    } else if (expVoice) {
        StopVoice(expVoice,"experienceTick");
    }
    experience=std::min(100.f,100.f*xp/XPForLevel());
}

void Game::CheckLevelUp() {
    if (xp+queuedXP<=XPForLevel()) return;
    ++level;
    xp=queuedXP=0;
    experience=0;
    levelPause=100;
    levelUpTicks=levelUpShieldCount=levelUpDamageCount=0;
    screen=RoboScreen::LevelUp;
    PlaySfx(sndLevelUp); // PlayerBase: Sounds.levelUp on level up
    SaveGame();
}

void Game::ConfirmLevelUp() {
    screen=completed?RoboScreen::Complete:RoboScreen::Game;
}
