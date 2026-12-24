#include "game.h"

namespace {
constexpr float deg=3.14159265f/180;
using State=RoboEnemy::State;
}

void Game::SetToughness(RoboEnemy& e,int difficulty) {
    // Base and additional hit points after the AS constructor chain.
    struct Stats { int base, extra, xp; };
    Stats stats{};
    switch (e.originalType) {
    case 0:  stats={30,160,40}; break;     // Hulk
    case 1:  stats={20,160,1}; break;      // Charge
    case 2:  stats={25,140,50}; break;     // Spawn
    case 4:  stats={5,40,10}; break;       // Grunt
    case 11: stats={20,40,40}; break;      // Turret
    case 12: stats={10,80,40}; break;      // Spider
    case 13: stats={5,20,5}; break;        // Swarm
    case 14: stats={20,40,60}; break;      // Hover
    case 15: stats={50,40,60}; break;      // SpiderGunner
    case 24: stats={100,40,0}; break;      // ComsTower
    case 25: stats={150,560,200}; break;   // GunFighter
    case 26: stats={200,400,100}; break;   // BigTurret
    case 27: stats={25,120,40}; break;     // ShootingGrunt
    case 29: stats={40,320,120}; break;    // BigFlyBot
    case 30: stats={40,360,100}; break;    // SpiderSpit
    case 32: stats={200,800,200}; break;   // Walker
    case 33: stats={100,400,100}; break;   // MineLayer
    case 34: stats={300,672,200}; break;   // Sleeper
    case 35: stats={25,100,20}; break;     // HoverSwarm
    case 36: stats={50,400,100}; break;    // Inertia
    case 37: stats={250,1400,50}; break;   // HoverSpawn
    case 38: stats={750,6000,400}; break;  // Beserker
    }
    constexpr double levelMult[]{1.28,4.7,3.98,6.15,5.02,6.05,10.39,7.42,5.69,9.09};
    constexpr int toughnessMult[]{1,4,10};
    e.toughness=difficulty;
    e.hp=e.maxHp=float(stats.base+stats.extra*difficulty);
    e.xpReward=int(stats.xp*levelMult[episode]*toughnessMult[std::clamp(difficulty,0,2)]*1.2);
}

void Game::ApplyDifficulty() {
    // MainScene.doEnemyDifficulty. A limited tier-2 group first upgrades everyone to tier 1.
    struct Group { int type, tier, limit=0; };
    static const std::vector<Group> groups[]{
        {},
        { {4,1,1},{13,1,4} },
        { {4,1,4},{12,1,1},{13,1},{2,1,1} },
        { {4,2,1},{2,1,4},{11,2,1},{0,2,1},{12,1},{13,2,1} },
        { {4,2,4},{2,1},{12,1},{11,2,2},{13,2,4},{0,1,4},{14,1,2},{15,1,2} },
        { {4,2},{2,1},{12,2,1},{11,1,4},{13,2},{0,1},{14,1,4},{15,1,4},{25,1,1},{26,1,1},{27,1,4} },
        { {4,2},{2,2,1},{12,2,2},{11,1},{13,2},{0,2},{14,2,1},{15,1},{25,1},{26,1},{27,1},{29,1,1},{30,1,1} },
        { {4,2},{2,2,4},{12,2,4},{11,2,1},{13,2},{0,2,1},{14,2,2},{15,2,2},{25,1},{26,1},{27,2,4},
          {29,1,4},{30,1,4},{32,1,1},{33,1,2},{35,1,4} },
        { {4,2},{2,2},{12,2},{11,2,4},{13,2},{0,2,4},{14,2,4},{15,2,4},{25,2,1},{26,2,1},{27,2},
          {29,1},{30,1},{32,1},{33,1},{34,1,2},{35,1},{36,1,2} },
        { {4,2},{2,2},{12,2},{11,2},{13,2},{0,2},{14,2},{15,2},{25,2},{26,2},{27,2},
          {29,2,1},{30,2,1},{32,2,1},{33,2,1},{34,1},{35,2,4},{36,1},{37,1} }
    };
    for (auto [type,tier,limit] : groups[episode]) {
        std::vector<RoboEnemy*> group;
        for (auto& e : enemies) if (e.originalType==type) group.push_back(&e);
        if (limit) std::shuffle(group.begin(),group.end(),rng);
        for (int i=0;i<int(group.size());++i)
            SetToughness(*group[i],limit && i>=limit ? tier-1 : tier);
    }
}

void Game::Shoot(RoboEnemy& e,float angle,float side,float forward,float speed,bool missile,bool rear) {
    int t=e.originalType;
    XY p=t==32 ? e.mounts[rear] : e.pos;
    XY origin{p.x+std::cos(angle)*forward-std::sin(angle)*side,
              p.y+std::sin(angle)*forward+std::cos(angle)*side};
    float mult=(t==25 || t==26 || t==38) ? 4.f : (t==34 || (t==32 && !rear)) ? 2.5f : 1.f;
    int toughness=missile || t==30 ? 0 : e.toughness;
    if (missile) mult*=t==12 ? 4 : 2;
    if (t==32) speed*=1.4f;
    if (missile) speed=t==12?.5f:Roll(90,110)/100.f;
    float spread=t==12 ? 0 : missile ? 10.f : 7.5f;
    float a=angle+spread*deg*Roll(-1000,1000)/1000;
    RoboBullet b{origin,{std::cos(a)*350*speed,std::sin(a)*350*speed},
                 float(int(mult*(8+6*toughness))),3.5f,true};
    b.source=t;
    b.missile=missile;
    b.angle=a+90*deg;
    if (t==33) {
        b.origin=origin;
        b.target=player;
        float dist=std::hypot(player.x-origin.x,player.y-origin.y);
        b.beamDuration=std::clamp(int(dist/20),10,30)*12/10;
        b.angle=std::atan2(player.y-origin.y,player.x-origin.x)-90*deg;
    }
    bullets.push_back(b);
    e.attackPulse=.14f;
    if (t==30) effects.push_back({RoboEffect::Kind::Acid,origin,.14f,.14f,25.f,{255,220,156,250},b.angle});
    else {
        char const* flash=t==26?"ShootBig":(t==33 || t==15)?"LaserShoot":"Shoot";
        EmitParticles(flash,origin,e.angle,int(RoboFxLayer::Floor));
    }
    auto& clip=missile ? assets.rocketSound : assets.attackSounds[t] ? assets.attackSounds[t] : assets.enemyShoot;
    if (clip && !headless) PlayAudio(clip,.15f);
}

// Called exactly once per 10 ms GameSceneStack tick, independently of rendering.
void Game::Attack(RoboEnemy& e,float angle,float dist) {
    int t=e.originalType;
    int phase=++e.phase;
    float delta=std::remainder(angle-e.heading,360*deg);
    float turn=(t==26?.5f:t==12?4.f:2.f)*deg;
    e.heading+=std::clamp(delta,-turn,turn);
    float error=std::abs(std::remainder(angle-e.heading,360*deg))/deg;
    auto alternate=[&](float side) { return (e.burstCount++%2 ? side : -side); };
    switch (t) {
    case 11: case 26: case 32:
        if (error>=2) break;
        for (int i=0;i<(t==32?2:1);++i) {
            int cycle=(phase+(i?e.rearOffset:e.offset))%200;
            if (cycle<(t==32?80:140) || cycle%(t==26?10:20)) continue;
            float side=t==26?8.f:t==32 && !i?9.f:4.f;
            int& barrel=i?e.created:e.burstCount;
            Shoot(e,angle,barrel++%2?side:-side,t==26?24.f:12.f,t==26?1.5f:1.f,false,i!=0);
        }
        break;
    case 0:
        if (!e.cycle) {
            if (--e.delay<0) { e.cycle=1; e.delay=Roll(80,129); }
        } else {
            ++e.cycle;
            if (e.cycle>=80 && e.cycle%10==1 && error<=30) Shoot(e,angle,alternate(12),8);
            if (e.cycle==140) e.cycle=0;
        }
        break;
    case 14: case 15: case 29:
        if (--e.delay<0) {
            e.delay=Roll(400,699);
            e.cycle=1;
            e.missiles=t==29 && Roll(0,1);
        }
        if (e.cycle && ++e.cycle>200) e.cycle=0;
        if (e.cycle>50 && e.cycle<150 && !(e.ticks%(e.missiles?30:10)) && error<=30)
            Shoot(e,angle,alternate(t==14?5.f:10.f),t==14?0.f:t==15?10.f:e.missiles?-5.f:13.f,1,e.missiles);
        break;
    case 25: case 34:
        if (t==34 && ++e.cycle<200) break;
        if (error<1 && phase%300>(t==34?240:200) && phase%10==0)
            Shoot(e,angle,alternate(10),10,2);
        break;
    case 1: case 38:
        if (e.cycle) {
            if (++e.cycle>e.period) e.cycle=0;
            e.phase=200;
        } else {
            if (--e.delay<0) {
                e.cycle=1;
                e.delay=Roll(150,249);
                int guards=int(std::ranges::count(enemies,1,&RoboEnemy::originalType));
                e.period=Roll(50,199)+50*(guards-1);
            }
            if (t==38 && phase%300>200 && error<=30) {
                if (dist>300 && phase%20==0) Shoot(e,angle,10,20,1,true);
                if (dist<=300 && phase%10==0) Shoot(e,angle,10,10,2);
            }
        }
        e.state=e.cycle?State::Idle:State::Chase;
        break;
    case 27:
        if (dist<250 && (e.ticks+e.offset)%100==60 && error<=30) Shoot(e,angle);
        break;
    case 33:
        e.cycle=std::min(e.period,e.cycle+1);
        if (!e.direct) { e.cycle=e.period; break; }
        if (dist>220) e.cycle=e.period;
        if (e.cycle<e.period-20 || dist<=200) {
            e.cycle-=2;
            if (e.cycle<=110 && e.cycle%20==10)
                Shoot(e,angle,e.cycle%40==10?12.f:-12.f,12);
            if (e.cycle<0) e.cycle=e.period;
        }
        break;
    case 12:
        e.cycle=std::min(50,e.cycle+1);
        if (!e.created && dist<(200<<e.toughness) && error<1) {
            e.cycle-=e.toughness==0?2:e.toughness==1?5:10;
            if (e.cycle<0) { Shoot(e,angle,0,0,1,true); ++e.created; }
        }
        break;
    case 30:
        if (e.created<16 && enemies.size()<16 && e.ticks-e.delay>50 && Roll(1,200)==1) {
            ++e.created;
            e.delay=e.ticks;
            if (error<=30) Shoot(e,angle);
        }
        break;
    }
}


// Fixed phases make the assertions independent of the random room population.
int Game::VerifyCombat(std::ostream& report) {
    int failures=0;
    auto expect=[&](bool ok,int type,const char* what) {
        if (!ok) { ++failures; report<<"type="<<type<<" "<<what<<"\n"; }
    };
    player={400,300};
    enemies.clear();
    auto run=[&](int type,int end,int distance,std::vector<int> expected,int damage,float speed,
                 int cycle=0,int tier=0,bool missiles=false) {
        bullets.clear();
        RoboEnemy e;
        e.originalType=type;
        e.pos={250,300};
        e.delay=500;
        e.cycle=cycle;
        e.period=220;
        e.missiles=missiles;
        e.toughness=tier;
        e.rearOffset=10;
        std::vector<int> fired;
        for (e.ticks=1;e.ticks<=end;++e.ticks) {
            auto before=bullets.size();
            Attack(e,0,float(distance));
            if (before==bullets.size()) continue;
            fired.push_back(e.ticks);
            auto& b=bullets.back();
            expect(b.damage==damage,type,"damage");
            if (speed>0) expect(std::abs(std::hypot(b.velocity.x,b.velocity.y)-speed)<.01f,type,"velocity");
            if (type==33) expect(b.beamDuration==12,type,"laser lifetime");
        }
        expect(fired==expected && fired.size()==bullets.size(),type,"fire ticks");
    };
    run(11,200,150,{140,160,180},8,350);
    run(26,200,150,{140,150,160,170,180,190},56,525,0,1);
    run(0,150,150,{80,90,100,110,120,130},8,350,1);
    run(25,300,150,{210,220,230,240,250,260,270,280,290},32,700);
    run(34,300,150,{250,260,270,280,290},35,700,0,1);
    run(38,300,350,{220,240,260,280},64,0);
    run(38,300,150,{210,220,230,240,250,260,270,280,290},32,700);
    run(27,200,249,{60,160},20,350,0,2);
    run(27,200,250,{},0,0);
    for (int t : {14,15,29}) run(t,200,150,{50,60,70,80,90,100,110,120,130,140},8,350,1);
    run(29,200,150,{60,90,120},16,0,1,1,true);
    run(33,120,150,{10,30,50,70,90,110},8,0,120);
    run(12,200,150,{50},32,175,50);
    run(36,500,150,{},0,0);
    for (auto [type,tier,hp] : std::initializer_list<std::tuple<int,int,int>>{
        {24,0,100},{26,2,1000},{29,1,360},{32,1,1000},{33,1,500},{34,1,972},{38,0,750}}) {
        RoboEnemy e;
        e.originalType=type;
        SetToughness(e,tier);
        expect(e.hp==hp,type,"health");
    }
    RoboEnemy walker;
    walker.originalType=32;
    walker.rearOffset=10;
    for (int i=0;i<100;++i) Attack(walker,0,100);
    expect(bullets.size()==4 && bullets[0].damage==8 && bullets[1].damage==20 &&
           bullets[2].damage==8 && bullets[3].damage==20 &&
           std::abs(std::hypot(bullets[0].velocity.x,bullets[0].velocity.y)-490)<.01f,32,"dual turrets");
    ResetGame();
    episode=0;
    HitPlayer(8,{0,0});
    expect(std::abs(shield-.92f)<1e-5f,11,"level 1 shields");
    episode=9;
    level=11;
    shield=1;
    HitPlayer(35,{0,0});
    expect(std::abs(shield-.86f)<1e-5f,34,"episode shield scaling");
    episode=0;
    level=1;
    aim={700,300};
    playerRotation=90*deg;
    UpdateMounts();
    gear[2]={4}; gear[3]={7};
    std::array<int,5> counts{};
    for (gameTicks=1;gameTicks<=300;++gameTicks) {
        bullets.clear();
        FirePlayer();
        for (auto& b : bullets) ++counts[b.weaponIndex];
    }
    expect(counts==std::array<int,5>{30,24,5,0,0},-1,"four mounts");
    gear={};
    gear[0]={12}; gear[1]={15};
    int lasers=0,pulses=0;
    for (gameTicks=1;gameTicks<=80;++gameTicks) {
        bullets.clear();
        FirePlayer();
        for (auto& b : bullets) {
            if (b.beamDuration && b.damage==55) ++lasers;
            if (b.weaponIndex==4 && b.damage==20) ++pulses;
        }
    }
    expect(lasers==1 && pulses==4,-1,"laser and pulse rates");
    for (int id=1;id<=21;++id)
        expect(assets.icons[id].tex && (id>15 || (assets.guns[id].tex && assets.projectiles[id].tex)),id,"item artwork");
    ResetGame();
    return failures;
}
