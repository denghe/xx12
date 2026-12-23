#include "replay.h"
#include "levels.h"
#include "pads.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace tank;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

static void replay(char const* output) {
    Game g;
    std::ofstream log;
    if (output) { log.open(output); CHECK(log.is_open()); }
    for (int f=1; f<=replayTicks; ++f) {
        replayStep(g);
        auto& p = g.player[0];
        auto& e = g.enemies[0];
        auto& b = p.bullets[0];
        if (output) {
            log << f << ',' << int(g.scene) << ',' << g.pauseFrame << ',' << g.gameTime << ','
            << p.x() << ',' << p.y() << ',' << p.frame << ',' << (p.frame<3 ? 0 : (f-p.animationStart)%6+1)
            << ',' << e.y() << ',' << e.frame << ',' << b.enabled << ',' << b.y() << ',' << b.frame << ',' << p.score
            << ',' << e.x() << ',' << b.x() << ',' << g.appeared << ',' << g.overTimer << ',' << g.endTimer
            << ',' << p.life << ',' << p.power << ',' << p.shield << ',' << g.level << ',' << g.highScore << '|';
            for (size_t i=0; i<g.sounds.size(); ++i) log << (i ? "," : "") << soundNames[g.sounds[i]];
            log << '\n';
        }
        if (f==50) CHECK(g.scene == Scene::Menu && g.frame==1);
        if (f==82) CHECK(g.loadedAt==82 && p.y()==200);
        if (f==122) CHECK(g.scene==Scene::Play && g.gameTime==0);
        if (f==155) CHECK(p.y()==181 && b.y()==167 && e.y()==12.75f);
        if (f==170) CHECK(g.pauseFrame==3 && g.gameTime==42);
        if (f==229) CHECK(p.x()==72 && p.y()==176 && !b.enabled && g.gameTime==89);
        if (f==278) CHECK(g.baseLost && g.lossFrame==1);
        if (f==390) CHECK(g.scene==Scene::Instructions);
        if (f==391) CHECK(g.scene==Scene::Menu);
        if (f==482) CHECK(g.scene==Scene::Play && g.players==1 && g.player[1].enabled);
        if (f==539) CHECK(g.level==70 && g.appeared==10);
        if (f==970) CHECK(g.tally.winner==0 && p.score==24400);
        if (f==1361) CHECK(g.scene==Scene::Menu && g.highScore==24400);
        if (f==1515) CHECK(p.score==100 && !e.alive && e.frame==2 && p.kills[Standard]==1);
        if (f==1768) CHECK(g.enemies[1].bullets[0].alive);
    }
}

static void fixedUpdates() {
    for (int fps : {30,60,75,120,144,240,1000}) {
        Game g;
        g.loadLevel();
        g.enter(Scene::Play);
        for (auto& row : g.map) for (auto& cell : row) cell.type = Empty;
        auto& p = g.player[0];
        p.sy = 20;
        p.hit = p.bounds();
        Input input{};
        input.p[0].up = true;
        UpdateClock clock;
        int updates = 0;
        // Switch refresh rates at runtime, including frames with no update.
        for (int hz : {fps, 60, 240}) for (int f=0; f<hz; ++f) {
            int steps = clock.advance(1.0/hz);
            for (int i=0; i<steps; ++i) {
                input.p[0].fire = updates == 1;
                g.update120(input);
                ++updates;
                CHECK(p.y() == 160.f - updates*.25f);
                if (updates == 2) CHECK(p.bullets[0].alive && p.bullets[0].y()==160.5f);
                if (updates == 3) CHECK(p.bullets[0].y()==159.5f);
            }
        }
        CHECK(updates==360 && g.gameTime==90 && p.shield==310);
        CHECK(g.appeared==1 && g.tick==90);
        g.update120({});
        input.pause = true;
        g.update120(input);
        CHECK(g.pauseFrame && p.y()==70);
        for (int i=0;i<120;++i) g.update120(input);
        CHECK(g.gameTime==91 && p.y()==70);
    }
}

static void spawnWarning() {
    Game g;
    g.loadLevel();
    g.enter(Scene::Play);
    Input input{};
    // First timeline tick starts a 2 s warning instead of spawning immediately.
    g.update120(input);
    CHECK(g.gameTime==1 && g.appeared==0 && g.warnIndex==0 && g.warnTime==spawnWarnTicks && !g.enemies[0].enabled);
    for (int i=1; i<spawnWarnTicks*stepsPerFrame; ++i) g.update120(input);
    CHECK(g.gameTime==60 && g.appeared==0 && g.warnIndex==0 && g.warnTime==1 && !g.enemies[0].enabled);
    for (int i=0; i<stepsPerFrame; ++i) g.update120(input);
    CHECK(g.gameTime==61 && g.appeared==1 && g.warnIndex==-1 && g.enemies[0].enabled && g.enemies[0].sy==-1);
    // The next queued enemy warns again once the spawn delay has elapsed.
    g.spawnDelay = 0;
    for (int i=0; i<stepsPerFrame; ++i) g.update120(input);
    CHECK(g.gameTime==62 && g.warnIndex==1 && g.warnTime==spawnWarnTicks && g.appeared==1);
    // Pausing freezes the warning countdown.
    input.pause = true;
    g.update120(input);
    CHECK(g.pauseFrame && g.warnIndex==1 && g.warnTime==spawnWarnTicks);
    for (int i=0; i<stepsPerFrame*5; ++i) g.update120(input);
    CHECK(g.warnIndex==1 && g.warnTime==spawnWarnTicks);
}

static void campaign() {
    Game g;
    g.players = 2;
    for (int level=1; level<=70; ++level) {
        g.resetPlayers();
        g.level = level;
        g.loadLevel();
        for (int i=0; i<20; ++i) {
            if (level<=35) CHECK(g.enemies[i].kind == waves[level-1][i]-'1');
            CHECK(g.enemies[i].carrier == (level%5==0 || i==3 || i==10 || i==17));
        }
        for (int y=0; y<26; ++y) for (int x=0; x<26; ++x) {
            int expected = maps[(level-1)%35][26*y+x]-'0';
            if (y>=23 && x>=11 && x<=14) expected = Stone;
            if ((y>=24 && (x/2==4 || x/2==8)) || (y<2 && x%12<2)) expected = Empty;
            CHECK(g.tile(x,y)==expected && g.map[y][x].hp==2);
        }
        g.enter(Scene::Play);
        for (int i=0; i<900 && g.scene==Scene::Play; ++i) {
            Input input{};
            input.p[0].up = input.p[1].fire = input.p[0].fire = true;
            for (int j=0; j<stepsPerFrame; ++j) g.update120(input);
            CHECK(g.appeared<=20);
        }
    }
}

static void combat() {
    Game g;
    g.player[0].life = 3;
    g.loadLevel();
    auto& p = g.player[0];
    p.power = 1;
    p.sy = 8;
    p.hit = p.bounds();
    for (int x : {8,9}) g.map[8][x] = {Stone,2};
    CHECK(p.fire() && !p.fire());
    auto& shot = p.bullets[0];
    g.updateBullet(shot);
    CHECK(!shot.alive && shot.boom==10 && g.map[8][8].hp==1 && g.map[8][9].hp==1);
    for (int i=0;i<10;++i) g.showAll();
    CHECK(!shot.enabled);
    g.apply(p,Star); g.apply(p,Star);
    p.cooldown = 0;
    CHECK(p.power==3 && p.fire());
    g.map[8][8].type = Gold;
    g.updateBullet(shot);
    CHECK(g.tile(8,8)==Empty && g.tile(9,8)==Empty);
    Bullet incoming;
    incoming.owner = -1;
    g.hitTank(incoming,p); CHECK(p.power==2);
    g.hitTank(incoming,p); CHECK(p.power==0);
    g.hitTank(incoming,p); CHECK(!p.alive && p.life==2 && p.power==1);
    p.spawn(0);
    g.apply(p,Life); g.apply(p,Cap); g.apply(p,King); g.apply(p,Stop);
    CHECK(p.life==3 && p.shield==1400 && g.stopTime==1000 && g.tile(11,23)==Gold);
    g.kingTime=30; g.showAll(); CHECK(g.tile(11,23)==Stone);
    g.enemies[0].spawn(-1); g.enemies[1].spawn(-1,1);
    g.enemies[0].hit.y=1;
    g.apply(p,Tnt);
    CHECK(!g.enemies[0].alive && g.enemies[1].alive);
    incoming.enabled = incoming.alive = true;
    incoming.sx = 12; incoming.sy = 24; incoming.dir=Down; incoming.hit=incoming.bounds(4);
    g.updateBullet(incoming);
    CHECK(g.overTimer==1 && g.baseLost && g.tile(12,24)==Empty);
}

static void controls() {
    Game g;
    g.enter(Scene::Menu);
    CHECK(g.buttonAt(156,119)==Button::None);
    for (int i=0;i<9;++i) g.step({});
    CHECK(g.buttonAt(200,130)==Button::Single && g.buttonAt(200,170)==Button::Double);
    CHECK(g.buttonAt(200,210)==Button::Help && g.buttonAt(200,240)==Button::None);
    g.players=2;
    g.loadLevel();
    g.enter(Scene::Play);
    auto& p=g.player[0];
    auto& q=g.player[1];
    p.enabled=p.alive=false;
    p.life=0;
    Input input{};
    input.borrow=true;
    g.step(input);
    CHECK(!p.alive && p.life==1 && q.life==2);
    g.step({});
    CHECK(p.alive && p.y()==199.5f && p.shield==400);
    g.item.hit=p.hit;
    g.item.type=Star;
    g.item.time=50;
    input.store=true;
    g.step(input);
    CHECK(g.store[Star]==2 && p.score==500 && p.power==1 && !g.item.time);
    Bullet friendly;
    friendly.owner=1;
    g.hitTank(friendly,p);
    CHECK(p.stun==401 && p.life==1);
    auto& carrier=g.enemies[3];
    carrier.kind=Huge;
    carrier.spawn(-1,3);
    g.hitTank(friendly,carrier);
    CHECK(!carrier.carrier && carrier.hp==3 && g.item.time==2000);
    for (int i=0;i<3;++i) g.hitTank(friendly,carrier);
    CHECK(!carrier.alive && q.kills[Huge]==1 && q.score==400);
}

static void controllers() {
    struct Pad {
        int jid;
        bool btns[GLFW_GAMEPAD_BUTTON_LAST+1]{};
        float axes[GLFW_GAMEPAD_AXIS_LAST+1]{};
    };
    std::vector<Pad> joys{{3},{7}};
    Pads pads;
    Game g;
    Input input;
    g.enter(Scene::Menu);
    g.frame = 10;
    joys[1].btns[GLFW_GAMEPAD_BUTTON_DPAD_DOWN] = true;
    pads.read(joys,g,input);
    CHECK(pads.navigating && pads.selection == Button::Double);
    joys[1].btns[GLFW_GAMEPAD_BUTTON_A] = true;
    input.release = pads.read(joys,g,input);
    CHECK(input.release == Button::Double);
    g.step(input);
    CHECK(pads.read(joys,g,input) == Button::None);
    g.step({});
    CHECK(g.players==2 && g.scene==Scene::Start);
    g.enter(Scene::Play);
    joys[0].axes[GLFW_GAMEPAD_AXIS_LEFT_X] = -.9f;
    joys[0].axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = .6f;
    joys[0].btns[GLFW_GAMEPAD_BUTTON_LEFT_BUMPER] = true;
    input = {};
    pads.read(joys,g,input);
    CHECK(input.p[0].left && !input.p[0].down && !input.p[0].fire && input.p[0].store);
    CHECK(!input.p[1].left && input.p[1].down && input.p[1].fire && !input.p[1].store);
    joys.erase(joys.begin());
    input = {};
    input.p[0].up = true;
    pads.read(joys,g,input);
    CHECK(input.p[0].up && !input.p[0].fire && input.p[1].fire);
    joys.push_back({9});
    joys[1].axes[GLFW_GAMEPAD_AXIS_LEFT_X] = .2f;
    joys[1].btns[GLFW_GAMEPAD_BUTTON_START] = true;
    input = {};
    pads.read(joys,g,input);
    CHECK(pads.slots[0].id==9 && input.pause && !input.p[0].right && input.p[1].fire);
}

static void logoWaitsForInput() {
    Game g;
    g.waitForStart = true;
    for (int i=0; i<90; ++i) g.step({});
    CHECK(g.scene == Scene::Logo && g.frame == 90);
    Input input{};
    input.release = Button::Skip;
    g.step(input);
    CHECK(g.scene == Scene::Menu && g.frame == 1);
}

static void tally() {
    Game g;
    g.players=2;
    g.player[1].score=19500;
    g.player[1].kills[3]=1;
    g.level=70;
    g.enter(Scene::Count);
    for (int i=0;i<600 && g.scene==Scene::Count;++i) g.step({});
    CHECK(g.player[1].score==20500 && g.player[1].life==4 && g.level==71);
    g.step({}); CHECK(g.scene==Scene::End);
    for(int i=0;i<60;++i) g.step({});
    Input input{}; input.release=Button::Skip;
    g.step(input); g.step({}); g.step({});
    CHECK(g.scene==Scene::Over && g.highScore==20500);
}

int main(int argc, char** argv) {
    replay(argc>1 ? argv[1] : nullptr);
    fixedUpdates(); spawnWarning(); campaign(); combat(); controls(); logoWaitsForInput(); controllers(); tally();
    std::puts("OK: 120 Hz at variable FPS, 1800-tick replay, spawn warning, 70 stages, combat, pickups, tally and ending");
}
