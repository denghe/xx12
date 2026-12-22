#include "xx_gamebase.h"
#include "scene.h"
#include "controls.h"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace smc;
void check(bool ok, char const* name) {
    if (!ok) throw std::runtime_error(name);
}

void checkControls(Game g) {
    Controls controls;
    Controls::Keyboard keys{};
    xx::JoyState pad;
    auto& b = pad.btns;
    auto read = [&](bool focused=true) { return controls.read(g.screen,keys,false,&pad,focused); };
    auto step = [&] { g.tick(read()); };
    check(read()==Input{} && controls.gamepad,"show gamepad hints on connect");
    b[GLFW_GAMEPAD_BUTTON_B].Press();
    step();
    check(!g.quit,"B on title");
    pad.ClearValues();
    b[GLFW_GAMEPAD_BUTTON_A].Press();
    for (int i=0;i<4;++i) step();
    check(g.screen==Screen::Select && !g.selection.chosen(),"held A should only confirm once");
    pad.ClearValues();
    b[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT].Press();
    for (int i=0;i<5;++i) step();
    check(g.hero==Link,"D-pad selection");
    pad.ClearValues();
    b[GLFW_GAMEPAD_BUTTON_A].Press();
    step();
    pad.ClearValues();
    for (int i=0;i<105;++i) step();
    check(g.screen==Screen::Ready,"A confirms character");
    b[GLFW_GAMEPAD_BUTTON_START].Press();
    step();
    pad.ClearValues();
    step();
    check(g.screen==Screen::Playing && g.player.grounded,"Start skips ready");
    pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = -.2f;
    check(read()==Input{},"ignore stick drift");
    pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = .7f;
    pad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = -.7f;
    b[GLFW_GAMEPAD_BUTTON_Y].Press();
    step();
    check(g.shots.size()==1 && g.shots.front().kind==Weapon::Boomerang &&
          g.shots.front().vx>0 && g.shots.front().vy<0,"aim skill diagonally with left stick");
    pad.ClearValues();
    for (int i=0;i<16;++i) step();
    b[GLFW_GAMEPAD_BUTTON_X].Press();
    b[GLFW_GAMEPAD_BUTTON_A].Press();
    step();
    check(!g.player.grounded && g.player.attack && !g.player.throwing,"simultaneous A jump and X attack");
    pad.ClearValues();
    b[GLFW_GAMEPAD_BUTTON_START].Press();
    step();
    step();
    check(g.screen==Screen::Paused,"held Start pauses once");
    pad.ClearValues();
    b[GLFW_GAMEPAD_BUTTON_BACK].Press();
    step();
    step();
    check(g.mute,"Back toggles sound once");
    pad.ClearValues();
    b[GLFW_GAMEPAD_BUTTON_A].Press();
    g.tick(read(false));
    step();
    check(g.screen==Screen::Paused,"ignore background button through focus change");
    pad.ClearValues();
    step();
    b[GLFW_GAMEPAD_BUTTON_A].Press();
    step();
    check(g.screen==Screen::Playing,"A resumes after release");
    pad.ClearValues();
    keys[GLFW_KEY_SPACE].Press();
    check(read().jump && !controls.gamepad,"switch to keyboard hints");
    b[GLFW_GAMEPAD_BUTTON_DPAD_LEFT].Press();
    check(read()==Input{.left=true,.jump=true} && controls.gamepad,"mix keyboard and gamepad");
    check(controls.read(g.screen,keys,false,nullptr,true)==Input{.jump=true} && !controls.gamepad,
          "disconnect releases directions and restores keyboard hints");
}

int main(int argc,char** argv) try {
    Game g;
    Scene scene;
    std::ifstream levels(SMC_ASSETS "levels.txt"), frames(SMC_ASSETS "frames.txt");
    g.read(levels);
    checkControls(g);
    scene.read(frames);
    auto capture = [&](char const* name) {
        scene.compose(g);
        if (argc<2) return;
        std::ofstream out(std::string(argv[1])+"/"+name+".txt");
        for (auto& s : scene.drawList)
            out<<s.u<<' '<<s.v<<' '<<s.w<<' '<<s.h<<' '<<s.x<<' '<<s.y<<' '<<s.sx<<' '<<s.sy<<' '<<s.rgb<<' '<<int(s.alpha)<<'\n';
    };
    auto has = [&](char const* clip, int index, int x, int y, bool left=false) {
        auto f = scene.clips.at(clip).at(index);
        for (auto& s : scene.drawList)
            if (s.u==f.u && s.v==f.v && s.w==f.w && s.h==f.h && s.sx==(left ? -1 : 1) &&
                s.x==x+(left ? -f.x : f.x) && s.y==y+f.y) return true;
        return false;
    };
    check(g.screen == Screen::Title && g.areas.size() == 61, "initial state");
    check(width==854 && height==480 && std::abs(float(width)/height-16.f/9)<.002f,"widescreen geometry");
    capture("logo");
    for (int i=0;i<1200;++i) { g.tick({}); scene.compose(g); }
    capture("title");
    g.tick({.enter=true});
    check(g.screen == Screen::Select, "title to select");
    g.tick({});
    capture("select");
    check(has("Font",int('W'),287+width-512,32) && has("Lives",0,width-512,0),"wide select HUD");
    g.tick({.enter=true});
    for (int i=0;i<102;++i) { g.tick({}); scene.compose(g); }
    check(g.screen == Screen::Ready, "select to ready");
    g.tick({});
    capture("ready");
    g.tick({.enter=true});
    g.tick({});
    check(g.screen==Screen::Playing && g.player.grounded,"start");
    check(g.room.stage == 0 && g.room.id == 'a' && g.player.x > 0, "first room");
    capture("start");
    check(std::ranges::any_of(scene.drawList,[](Sprite const& s) {
        return s.sx==float(width) && s.sy==float(height);
    }),"wide sky box");
    check(std::ranges::any_of(scene.drawList,[](Sprite const& s) {
        return s.x>=512 && s.x<width && s.y>=384;
    }),"tiles rendered beyond original 4:3 edge");
    check(has("Font",int('T'),400+width-512,32) && has("Font",int('W'),287+width-512,32),"wide play HUD");
    auto startX = g.player.x;
    for (int i=0;i<20;++i) g.tick({.right=true});
    check(g.player.x > startX, "walk right");
    g.tick({});
    auto startY = g.player.y;
    g.tick({.jump=true});
    check(!g.player.grounded && g.player.y < startY, "jump");
    for (int i=0;i<40;++i) g.tick({.right=true});
    capture("run");
    // Exercise real selection transitions at all power levels, including
    // the 25 ms Bill timer and Simon's candle/heart sequence.
    constexpr int selected[] = {102,102,117,120,102,120};
    constexpr int ready[] = {120,108,132,120,120,150};
    for (int power=0;power<3;++power) for (Hero h : {Mario,Link,Bill,Simon,Mega,Samus}) {
        g.stage = 0;
        g.hero = h;
        g.player = {};
        g.player.power = power;
        g.powers.fill(power);
        g.previous = {};
        g.page(Screen::Select);
        g.tick({});
        scene.compose(g);
        if (h==Mario) check(has("Triangle",0,64+(width-512)/2,power ? 117 : 149),"cursor registration");
        g.tick({.enter=true});
        for (int n=0;n<selected[h];++n) {
            check(g.screen==Screen::Select && g.selection.chosen(),"selection ended early");
            scene.compose(g);
            if (h==Mario && n==20) check(g.selection.marioY<85,"selection jump apex");
            if (h==Bill) check(has("SelBill",24+n*2/3%2,197+(width-512)/2,298),"electrocution timing");
            if (h==Mega && n==24) check(g.selection.megaY==238,"teleport motion");
            if (!power && n==(h==Simon ? 29 : 18)) capture(("choice"+std::to_string(h)).c_str());
            g.tick({});
        }
        if (h==Simon) check(g.selection.simonX==288 && g.selection.candle==-1,"heart not collected");
        check(g.screen==Screen::Ready,"selection duration");
        for (int n=0;n<ready[h];++n) {
            check(g.screen==Screen::Ready,"portrait ended early");
            scene.compose(g);
            g.tick({});
        }
        check(g.screen==Screen::Playing,"portrait duration");
        g.actors.clear();
        g.tick({});
        check(g.player.grounded && g.player.y==416,"feet registration");
        auto& p = g.player;
        for (int dir : {-1,1}) for (int action=0;action<12;++action) {
            p = {};
            p.x = 224; p.y = 320; p.power = power; p.face = dir;
            p.grounded = action<4 || action==10;
            p.vx = action==0 ? 0.f : float(dir)*2;
            p.crouch = action==2 || action==10;
            p.aiming = action==3 || action==6;
            p.movingAim = action==3;
            p.flipping = h==Samus && action==7;
            p.jumped = action==4;
            p.climbing = action==8;
            p.downStab = action==9;
            p.throwing = action>=10;
            for (int n=0;n<36;++n) {
                p.attack = (action==1 || action==2 || action==5 || action>=10) && n<21;
                p.attackAge = n;
                p.animate(h);
                scene.compose(g);
                if (h==Bill && action==3 && n==0)
                    check(has("BillTorso",2,224,282,dir<0),"Bill diagonal aim before shooting");
                if (h==Mega && action==0 && n==0)
                    check(has("MegaManHead",power==0 ? 0 : power==1 ? 8 : 13,224+dir,298,dir<0),"Mega head pivot");
                if (h==Samus && action==7) check(has("Samus",35*power+23+n/2%4,224,320,dir<0),"flip frames");
            }
        }
        p = {}; p.power = power; p.grounded = true; p.x = 224; p.y = 416;
        g.shots.clear();
        g.previous = {};
        g.tick({.attack=true});
        if (h==Bill) {
            for (int i=0;i<8;++i) {
                scene.compose(g);
                check(has("BillTorso",0,int(p.x-g.camera),378+(i<4 || (power==1 && i==7) ? 2 : 0)),
                      "Bill shot recoil timing");
                g.tick({.attack=true});
            }
            check(g.shots.size()==(power==2 ? 5 : power ? 2 : 1),"Bill trigger mode");
        }
        if (h==Link && power==2) {
            check(g.shots.empty(),"sword fired during windup");
            for (int i=0;i<9;++i) g.tick({});
            check(g.shots.size()==1 && g.shots[0].y==403,"sword phase and offset");
        }
        if (h==Mega) check(g.shots.size()==1 && g.shots[0].y==389,"plasma offset");
        if (h==Simon) {
            for (int i=0;i<24;++i) g.tick({});
            g.tick({.special=true});
            for (int i=0;i<13;++i) g.tick({});
            check(g.shots.empty(),"early axe");
            g.tick({});
            check(g.shots.size()==1 && g.shots[0].kind==Weapon::WhipAxe,"axe release");
        }
        g.tick({.pause=true});
        int stamp = g.ticks;
        for (int i=0;i<45;++i) g.tick({});
        check(g.screen==Screen::Paused && stamp==g.ticks,"paused clock");
        g.tick({.pause=true});
        if (power) {
            g.damage();
            check(!p.power && p.transform==-60,"damage state");
            for (int i=0;i<60;++i) { scene.compose(g); g.tick({}); }
            check(!p.transform && p.immune==150,"damage recovery");
        }
        g.loseLife();
        for (int i=0;i<360 && g.screen==Screen::Dead;++i) {
            scene.compose(g);
            if (!power && i==30) capture(("death"+std::to_string(h)).c_str());
            g.tick({});
        }
        check(g.screen==Screen::Select,"death did not finish");
        g.lives = 3;
    }
    g.hero = Mario;
    g.player = {};
    g.start();
    g.page(Screen::Playing);
    g.actors.clear();
    g.tick({});
    g.spawn(Kind::Mushroom,g.player.x,g.player.y);
    g.tick({});
    check(g.player.transform==60,"growth trigger");
    for (int i=0;i<60;++i) {
        scene.compose(g);
        check(has("Mario",100+std::min(12,i/3),int(g.player.x),416),"growth frame");
        g.tick({});
    }
    check(g.player.power==1 && !g.player.transform,"growth end");
    for (Hero hero : {Mario,Link,Bill,Simon,Mega,Samus}) for (int power=0;power<3;++power) {
        g.hero = hero;
        g.player = {};
        g.player.power = power;
        g.start();
        g.page(Screen::Playing);
        g.actors.clear();
        g.previous = {};
        g.player.x = 208;
        *g.at(6,9) = {Block::Brick,"brickBrownDay","coinBrown"};
        g.tick({});
        int coins = g.coins;
        for (int f=0;f<60;++f) {
            g.tick({.jump=true});
            auto& p = g.player;
            check(!p.crouch,"ceiling forced crouch");
            if (hero==Bill && !p.grounded) {
                scene.compose(g);
                constexpr int jumps[] = {4,19,29};
                check(has("Bill",jumps[power]+f*2/9%4,int(p.x-g.camera),int(p.y+.5f)),"flip under brick");
            }
            if (hero==Simon && g.coins!=coins && !p.grounded)
                check(p.y>=380,"Simon falling through ceiling");
        }
        check(g.coins==(coins+1)%100 && g.player.grounded,"jump missed brick or landing");
    }
    // Cover every pole room, character and power. Go through the actual
    // trigger and catch any player layer, including Bill's and Mega Man's parts.
    int exits = 0;
    for (auto const& area : g.areas) {
        if (!std::ranges::any_of(area.cells,[](auto& c){ return c.art.starts_with("flagPoleTop"); })) continue;
        for (int power=0;power<3;++power) for (Hero hero : {Mario,Link,Bill,Simon,Mega,Samus}) {
            g.hero = hero;
            g.stage = area.stage;
            g.player.power = power;
            g.enterRoom(area.id);
            g.page(Screen::Playing);
            g.timer = 400*117;
            g.player.x = g.goal-18;
            g.player.y = power==0 ? 300.f : power==1 ? 90.f : 384.f;
            g.player.attack = 4;
            g.player.face = -1;
            g.player.star = 60;
            g.triggers({});
            check(g.onPole() && g.player.face==1 && !g.player.attack && !g.player.star,"pole trigger");
            check(g.player.x==g.goal-(hero==Simon ? 20 : hero==Samus ? 15 : 0),"pole pivot");
            auto time = g.timer;
            for (int i=0;i<66;++i) {
                check(g.onPole() && g.player.climbing,"early pole release");
                if (!g.stage) scene.compose(g);
                g.tick({});
            }
            check(!g.onPole() && g.flagY==344,"flag did not reach stop");
            if (!g.stage && hero==Mario) {
                scene.compose(g);
                constexpr int start[] = {28,58,95};
                check(has("Mario",start[power],int(g.player.x-g.camera),int(g.player.y+.5f),true),"reversed Mario hold");
            }
            for (int i=0;i<18;++i) {
                check(g.player.climbing==(hero==Mario) && !g.player.vx,"flag delay");
                g.tick({});
            }
            check(!g.player.climbing && g.player.vx>0,"flag release");
            float right = hero==Mario && !power ? 13.f : 13.5f;
            while (g.screen==Screen::Clear && g.frame<300 && !g.playerHidden) {
                check(g.player.x+right<g.exitX-16 && g.timer==time,"missed level exit or early countdown");
                g.tick({});
            }
            check(g.playerHidden && g.player.x+right>=g.exitX-16 && g.player.x<g.exitX &&
                  g.player.y==g.exitY && !g.player.vx && !g.player.vy,"LevelExit contact");
            scene.compose(g);
            check(scene.heroBegin==scene.heroEnd && scene.heroBegin>0,"hidden player still rendered");
            auto entryX = g.player.x;
            while (g.screen==Screen::Clear && g.frame<800) {
                check(g.playerHidden && g.player.x==entryX,"player reappeared after entry");
                g.tick({});
            }
            check(g.screen==Screen::Select && g.stage==area.stage+1 && !g.midway,"exit to next stage");
            ++exits;
        }
    }
    check(exits==24*18,"missing flag rooms");
    // Independent of the atlas-based reference, check the projector footprint.
    for (int n : {1,16,26}) {
        auto const& slide = scene.clips.at("Bill").at(n);
        check(slide.w==34 && slide.h==79 && slide.x==-17 && slide.y==-79,"Bill slide raster");
    }
    g.stage = 0;
    g.hero = Samus;
    g.player = {};
    g.start();
    g.page(Screen::Playing);
    g.player.x = 520;
    g.tick({.right=true});
    check(g.player.vx==2.5f && g.camera>0 && g.camera==g.player.x-width*.5f,"Samus cap or camera");
    g.hero = Mario;
    g.player = {};
    g.enterRoom('b');
    g.page(Screen::Playing);
    float narrow = (g.room.columns*32.f-width)*.5f;
    check(g.room.columns==16 && g.camera==narrow,"narrow room centred");
    g.player.x = 2;
    g.player.y = 416;
    g.player.grounded = true;
    g.updatePlayer({});
    check(g.camera==narrow && g.player.x>=13.f,"narrow room keeps room fixed and player inside");
    for (int digit : {0,1,3,6,7}) {
        g.stage = 0;
        g.player = {};
        g.start();
        g.page(Screen::Playing);
        g.player.x = g.goal-18;
        g.player.y = 300;
        g.timer = (300+digit)*117;
        int start = g.score;
        g.triggers({});
        int fireworks = digit==7 ? 0 : digit;
        for (int i=0; i<800 && g.screen==Screen::Clear; ++i) {
            g.tick({});
            if (g.castleTicks) scene.compose(g);
        }
        check(g.screen==Screen::Select && !g.timer && g.fireworks==fireworks &&
              g.score-start==400+(300+digit)*50+fireworks*500,"flag, time or firework score");
    }
    g.hero = Mario;
    g.stage = 0;
    g.player = {};
    g.start();
    g.page(Screen::Playing);
    g.player.x = 224;
    g.player.y = 200;
    check(scene.clips.at("Platform")[1].w==32 && scene.clips.at("Platform")[9].w==32,"platform second tile");
    for (int i=0;i<8;++i) {
        auto offset = barOffset(0,1,i);
        check(offset.x==0 && offset.y==-16*i,"fire bar pivot");
    }
    // Mirroring follows Enemy.updateStats. Verify both atlas placement and
    // signed scale, including the crouch/diagonal nested clips.
    g.actors.clear();
    g.shots.clear();
    auto& turtle = g.spawn(Kind::Koopa,280,416);
    scene.compose(g);
    check(has("Koopa",2,280,416,true),"left Koopa");
    turtle.vx = 1;
    scene.compose(g);
    check(has("Koopa",2,280,416,false),"right Koopa");
    turtle.kind = Kind::Shell;
    turtle.age = 228;
    turtle.vx = 0;
    scene.compose(g);
    check(has("Koopa",5,280,416),"shell feet");
    g.actors.clear();
    auto& squid = g.spawn(Kind::Squid,360,360);
    g.player.y = 200;
    for (int i=0;i<12;++i) g.updateActors({});
    check(squid.active && squid.vx<0 && squid.vy<0,"Bloopa chase");
    g.actors.clear();
    auto& wing = g.spawn(Kind::Wing,340,230,1);
    for (int i=0;i<64;++i) g.updateActors({});
    check(std::abs(wing.y-315)<.01f,"Koopa vertical wave");
    g.actors.clear();
    g.hero = Bill;
    g.player = {};
    g.player.x = 224;
    g.player.y = 416;
    g.player.power = 2;
    g.player.grounded = true;
    g.previous = {};
    g.fire({.attack=true});
    check(g.shots.size()==5 && g.shots[0].x==259 && g.shots[0].y==371 &&
          g.shots[4].x==247 && g.shots[4].vy==2,"Bill spread");
    g.shots.clear();
    g.hero = Samus;
    g.player.cooldown = 0;
    g.fire({.up=true,.attack=true});
    check(g.shots[0].x==228 && g.shots[0].y==344,"Samus beam origin");
    g.updateShots();
    g.updateShots();
    check(std::abs(g.shots[0].x-(228+30*std::sin(25.f/60)))<.001f,"wave beam position");
    g.shots.clear();
    for (int charge : {47,48,86,87}) {
        g.hero = Mega;
        g.player.cooldown = 0;
        g.player.charge = charge;
        g.fire({});
        if (charge<48) check(g.shots.empty(),"premature charge");
        else {
            check(g.shots.size()==1 && g.shots[0].chargeLevel==(charge>=87 ? 2 : 1),"Mega charge thresholds");
            for (int i=0;i<8;++i) { scene.compose(g); g.updateShots(); }
        }
        g.shots.clear();
    }
    g.player = {};
    g.rng.seed(1);
    int samples = 0;
    int platforms = 0, shifted = 0;
    for (auto const& area : g.areas) {
        g.stage = area.stage;
        g.enterRoom(area.id);
        g.page(Screen::Playing);
        for (auto& c : g.room.cells) if (c.shift && c.art.starts_with("sceneryTxt_")) ++shifted;
        for (auto& m : g.room.markers) if (m.name.starts_with("platform")) {
            bool matched = false;
            for (auto& a : g.actors) if (a.kind==Kind::Platform && a.x==m.x() && a.y==m.y()-32) matched = true;
            check(matched,"platform registration");
            ++platforms;
        }
        for (int col=0;col<area.columns;col+=8) {
            g.camera = float(col*32);
            g.player.x = g.camera+160;
            g.player.y = 160;
            g.player.immune = 150;
            scene.compose(g);
            for (int n=0;n<180;++n) {
                g.updateShots();
                g.updateActors({});
                if (n%6==0) {
                    scene.compose(g);
                    ++samples;
                }
            }
        }
    }
    check(shifted==7 && platforms>0,"map modifiers");
    g.stage = 0;
    g.hero = Mario;
    g.player = {};
    g.enterRoom('b');
    g.page(Screen::Playing);
    capture("narrow");
    g.stage = 1;
    g.player = {};
    g.enterRoom('a');
    g.page(Screen::Playing);
    capture("intro");
    std::cout<<"OK: 18 hero/power combinations, "<<exits<<" flag exits, "<<platforms<<" platforms, "<<shifted<<" warp labels, "<<g.areas.size()<<" rooms, "<<samples<<" animation samples\n";
} catch (std::exception const& e) { std::cerr<<e.what()<<'\n'; return 1; }

