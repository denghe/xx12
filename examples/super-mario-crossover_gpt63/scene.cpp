
#include "scene.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace smc {
using std::string;
constexpr unsigned sky = 0x5c94fc, gold = 0xfcbc3c, brown = 0xc84c0c, peach = 0xfcbcb0;
constexpr char const* names[] = {"MARIO","LINK","BILL","SIMON","MEGA MAN","SAMUS"};
static string number(int x,int count) {
    string s = std::to_string(x);
    if (int(s.size())<count) s.insert(0,count-s.size(),'0');
    return s;
}
static string level(int stage) { return std::to_string(stage/4+1)+"-"+std::to_string(stage%4+1); }

void Scene::read(std::istream& in) {
    string clip,label;
    int index;
    Frame f;
    while (in >> clip >> index >> label >> f.u >> f.v >> f.w >> f.h >> f.x >> f.y) {
        auto& v = clips[clip];
        if (int(v.size())<=index) v.resize(index+1);
        v[index] = f;
        if (clip=="Scenery" || clip=="Ground" || clip=="Brick") tiles[label] = f;
    }
    drawList.reserve(512);
}

// Clip in design coordinates, including reflected sprites and the scrolling background.
void Scene::put(Frame const& f, float x, float y, bool flip, unsigned color, float zoom) {
    int left = int(std::round(x+(flip ? -f.x-f.w : f.x)*zoom));
    int top = int(std::round(y+f.y*zoom));
    int l = std::max(0,int(-left/zoom)), r = std::max(0,f.w-int((width-left)/zoom));
    int t = std::max(0,int(-top/zoom)), b = std::max(0,f.h-int((height-top)/zoom));
    if (l+r>=f.w || t+b>=f.h) return;
    int pos = left+int((flip ? f.w-r : l)*zoom);
    drawList.push_back({f.u+(flip?r:l),f.v+t,f.w-l-r,f.h-t-b,pos,top+int(t*zoom),flip?-zoom:zoom,zoom,color});
}
void Scene::pic(string const& name, int frame, float x, float y, bool flip, unsigned color) {
    auto const& f = clips.at(name).at(frame);
    if (!f.w) throw std::runtime_error("Missing frame: "+name+" "+std::to_string(frame));
    put(f,x,y,flip,color);
}
void Scene::box(int x, int y, int w, int h, unsigned color) {
    auto& p = clips.at("Pixel")[0];
    drawList.push_back({p.u,p.v,1,1,x,y,float(w),float(h),color});
}
void Scene::text(string const& s, int x, int y, unsigned color, float scale) {
    auto const& font = clips.at("Font");
    for (char ch : s) {
        if (ch!=' ') put(font.at(ch),float(x),float(y),false,color,scale);
        x += int(16*scale);
    }
}
void Scene::center(string const& s, int y, unsigned color, float scale) {
    text(s,256-int(s.size()*8*scale),y,color,scale);
}
void Scene::hud(Game const& g) {
    text(names[g.hero],30,14);
    text(number(g.score,6),30,32);
    pic("Coin",g.ticks/6%12,187,50);
    text("X"+number(g.coins,2),201,32);
    text("WORLD",288,14);
    text(level(g.stage),304,32);
    text("TIME",416,14);
    if (g.screen==Screen::Playing || g.screen==Screen::Paused || g.screen==Screen::Clear || g.screen==Screen::Dead)
        text(number((g.timer+23)/24,3),432,32,g.timer<2400 ? gold : 0xffffff);
}

void Scene::character(Hero hero, Player const& p, float x, float y, int t, bool dead, bool swim) {
    if (!dead && p.immune && (p.immune/4)%2) return;
    int power = p.power, step = t/5;
    bool left = p.face<0, jump = !p.grounded, run = std::abs(p.vx)>.4f;
    unsigned tint = p.star && t%6<3 ? 0x80ffff : p.charge>=35 && t%4<2 ? gold : 0xffffff;
    auto draw = [&](string const& s,int frame) { pic(s,frame,x,y,left,tint); };
    switch (hero) {
    case Mario: {
        int base = power*31;
        int pose = jump ? (power==2 ? 12 : 6) : run ? 2+step%3 : 1;
        if (swim && jump) pose = (power==2 ? 15 : 9)+step%8;
        if (power==2 && p.attack) pose = 10;
        if (power && p.crouch) pose = power==2 ? 35 : 29;
        if (p.climbing) pose = (power==2 ? 33 : power ? 27 : 28)+step%2;
        draw("Mario",dead ? 27 : base+pose);
        break;
    }
    case Link: {
        int base = power==0 ? 0 : power==1 ? 34 : 60;
        int pose = jump ? (power ? 17 : 16) : run ? 2+step%2 : 1;
        if (p.attack) pose = (p.throwing ? 10 : 4)+(p.attack>6 ? 0 : p.attack>3 ? 1 : 2);
        if (p.downStab || p.upStab) pose = (power ? 18 : 17)+(p.upStab ? 2 : 0)+step%2;
        if (p.climbing) pose = (power ? 23 : 22)+step%2;
        draw("Link",dead ? 26+step%4 : base+pose);
        break;
    }
    case Bill: {
        int base = power==0 ? 0 : power==1 ? 15 : 25;
        if (dead) draw("Bill",13);
        else if (p.crouch) draw("Bill",base+8);
        else if (p.climbing) draw("Bill",base+2+step%2);
        else if (p.aiming || run && !jump) draw("BillRun",8*power+(p.aiming ? run ? 7 : 6 : step%6));
        else draw("Bill",base+(jump ? 4+step%4 : 0));
        break;
    }
    case Simon: {
        int base = power==0 ? 0 : power==1 ? 29 : 56;
        int pose = jump ? 15 : p.crouch ? 17 : run ? 2+step%4 : 1;
        if (p.attack) pose = (p.throwing ? 10 : 6)+(p.crouch ? 12 : 0)+(p.attack>14 ? 0 : p.attack>9 ? 1 : 2);
        if (p.climbing) pose = 13+step%2;
        draw("Simon",dead ? 26 : base+pose);
        break;
    }
    case Mega: {
        int pose = jump ? (p.attack ? 15 : 14) : run ? (p.attack ? 8 : 4)+step%4 : p.attack ? 2 : 3;
        if (p.crouch) pose = 18;
        if (p.climbing) pose = 16+step%2;
        draw(power==1 ? "Helmet" : "MegaMan",(power==2 ? 23 : 0)+(dead ? 12 : pose));
        break;
    }
    case Samus: {
        int pose = jump ? 19+(p.aiming ? 2 : 0)+bool(p.attack) :
                   run ? (p.aiming ? 12 : 3)+(p.attack ? 4 : 0)+step%3 :
                   (p.aiming ? 10 : 1)+bool(p.attack);
        if (p.crouch) pose = 30+step%4;
        if (p.climbing) pose = 28+step%2;
        draw("Samus",power*35+pose);
        break;
    }
    }
}

void Scene::actor(Actor const& a, Game const& g) {
    using enum Kind;
    float x = a.x-g.camera, y = a.y;
    if (x < -200 || x > 712 || a.removed) return;
    int v = a.variant, step = a.age/8%2, spin = a.age/4%4;
    auto draw = [&](string const& name, int n, bool flip=false) { pic(name,n,x,y,flip); };
    switch (a.kind) {
    case Goomba: draw("Goomba",v*3+step); break;
    case Flat: draw("Goomba",std::min(2,v)*3+2); break;
    case Koopa: case Wing: draw("Koopa",6*v+(a.kind==Wing ? 0 : 2)+step,a.vx>0); break;
    case Beetle: draw("Beetle",3*v+step,a.vx>0); break;
    case Shell: if (v<3) draw("Koopa",6*v+4); else draw("Beetle",3*(v-3)+2); break;
    case Plant: draw("Piranha",2*v+step); break;
    case Squid: draw("Bloopa",step); break;
    case Fish: case FlyingFish: draw("Cheep",(a.kind==Fish ? 0 : 3)+step,a.vx>0); break;
    case Spiny: draw("Spiney",2+step,a.vx>0); break;
    case Cloud: draw("Lakitu",a.age%120>98); break;
    case HammerBro: draw("HammerBro",v*4+step+(a.age%100<42 ? 2 : 0),a.x<g.player.x); break;
    case Bowser: draw("Bowser",step+(a.age%100<30 ? 2 : 0),a.x<g.player.x); break;
    case Bullet: draw("BulletBill",v,a.vx>0); break;
    case Coin: draw("Coin",13*v+a.age/5%12); break;
    case Points: draw("Coin",a.age%12); break;
    case Star: draw("Star",spin); break;
    case Life: case Mushroom: draw("Mushroom",a.kind==Life ? 1 : 0); break;
    case Flower: draw("FireFlower",spin); break;
    case Axe: draw("BowserAxe",a.age/4%12); break;
    case Bar:
        for (int j=0;j<int(a.radius);++j)
            pic("MarioFireBall",spin,x+std::sin(a.age*.036f)*j*16*v,y+std::cos(a.age*.036f)*j*16);
        break;
    case LavaBall: draw("LavaFireBall",step); break;
    case Platform:
        for (int i=8;i<a.radius*2;i+=16) pic("Platform",v ? 8 : 0,x-a.radius+i,y);
        break;
    case Spark: draw("MarioFireBall",5+a.age/5); break;
    case Debris: draw("BrickPiece",0); break;
    }
}

void Scene::projectile(Shot const& s, Game const& g) {
    using enum Weapon;
    int spin = s.age/3%4;
    auto draw = [&](string const& name,int n) { pic(name,n,s.x-g.camera,s.y,s.vx<0); };
    switch (s.kind) {
    case Fire: draw("MarioFireBall",spin); break;
    case Sword: draw("LinkSwordProjectile",spin); break;
    case Boomerang: draw("LinkBoomerang",spin); break;
    case Bullet: draw("BillBullet",g.player.power ? 1 : 0); break;
    case WhipAxe: draw("SimonProjectile",spin); break;
    case Plasma: draw("MegaManBullet",s.damage>2 ? 5+spin : 0); break;
    case Beam: draw("SamusShot",2*g.player.power); break;
    case Bomb: draw("SamusBomb",s.life<=6 ? 4 : spin%2); break;
    case Hammer: draw("Hammer",spin); break;
    case Flame: draw("BowserFireBall",spin%2); break;
    }
}

void Scene::world(Game const& g) {
    auto const& a = g.room;
    box(0,0,width,height,a.sky=="skyBlue" ? sky : a.sky=="darkBlue" ? 0x2038ec : 0);
    auto cam = std::round(g.camera);
    for (auto const& enemy : g.actors)
        if (enemy.kind == Kind::Plant || enemy.delay) actor(enemy,g);
    if (g.vineX) for (int i=0;i<g.vineBase;i+=32) pic("VineSegment",0,g.vineX-cam,float(i));
    for (int row=0;row<15;++row) for (int col=int(cam)/32;col<std::min(a.columns,int(cam)/32+17);++col) {
        auto& c = a.cells[row*a.columns+col];
        float x = col*32.f-cam, y = row*32.f-2*std::min(c.bump,10-c.bump);
        switch (c.type) {
        case Block::Empty: case Block::Hidden: break;
        case Block::Used: pic("ItemBlock",c.art.find("Blue")!=string::npos ? 42 : c.art.find("Gray")!=string::npos ? 43 : 39,x,y); break;
        case Block::Question: pic("ItemBlock",(c.art=="itemBlockBlue" ? 13 : c.art=="itemBlockGray" ? 26 : 0)+g.ticks/5%12,x,y); break;
        case Block::Spring: pic("Spring",c.art=="springGray" ? 5 : 0,x+16,y+32); break;
        case Block::Bridge: pic("BowserBridge",0,x,y); break;
        case Block::Cannon: pic("Canon",0,x,y); break;
        default:
            if (c.art=="colorRed" || c.art=="colorLightBlue") box(int(x),int(y),32,32,c.art=="colorRed" ? 0xd82800 : 0x3cb4fc);
            else if (c.art.starts_with("sceneryTxt_")) text(c.art.substr(11),int(x)+24,int(y));
            else if (c.art=="sceneryText_WelcomeToWarpZone") text("WELCOME TO WARP ZONE!",int(x),int(y));
            else {
                if (c.art=="flagGreen" || c.art=="flagBlue") {
                    x += 16;
                    y += 64 + (g.screen==Screen::Clear ? std::min(256,g.frame*4) : 0);
                }
                put(tiles.at(c.art),x,y);
            }
        }
    }
    for (auto const& enemy : g.actors)
        if (enemy.kind != Kind::Plant && !enemy.delay) actor(enemy,g);
    for (auto const& s : g.shots) projectile(s,g);
    auto const& p = g.player;
    character(g.hero,p,p.x-cam,p.y,g.ticks,g.screen==Screen::Dead,g.water());
    hud(g);
}

void Scene::compose(Game const& g) {
    drawList.clear();
    int t = g.ticks;
    auto still = [](int power=0) { Player p; p.grounded = true; p.power = power; return p; };
    switch (g.screen) {
    case Screen::Title:
        box(0,0,width,height,sky);
        pic("Title",0,0,0);
        box(83,62,348,265,0);
        box(81,60,346,263,peach);
        box(85,64,342,259,brown);
        pic("TitleBmp",0,96,74);
        for (int x : {89,415}) for (int y : {68,310}) {
            box(x+2,y+2,6,6,0); box(x,y,6,6,peach);
        }
        if (t%80<65) { pic("MushroomSelector",0,122,333); center("PRESS ENTER",334); }
        if (g.unlocked) center("< WORLD "+level(g.stage)+" >",446);
        else center("EXPLODING RABBIT",446);
        break;
    case Screen::Select: {
        box(0,0,width,height,sky);
        int scroll = t/3%1024;
        for (int i=0;i<=2;++i) pic("Clouds",i%2,float(i*512-scroll),0);
        for (int i=0;i<6;++i) pic("Island",i,0,0);
        constexpr int xs[] = {64,112,197,291,363,444}, ys[] = {200,410,298,167,378,240};
        for (int i=0;i<6;++i) {
            auto p = still(i==g.hero ? g.player.power : 0);
            if (i>=3) p.face = -1;
            if (i==g.hero) p.vx = 1;
            character(Hero(i),p,float(xs[i]),float(ys[i]),t);
        }
        int cx = xs[g.hero], cy = ys[g.hero]-(g.hero==Mario && !g.player.power || g.hero==Link ? 60 : 94);
        for (int i=0;i<8;++i) box(cx-16+2*i,cy+2*i+int(3*std::sin(t*.12)),32-4*i,2,0xffffff);
        box(0,0,width,60,0);
        center("SELECT YOUR CHARACTER",10);
        text("WORLD "+level(g.stage),16,36,gold);
        center(names[g.hero],36);
        pic("Mushroom",1,421,55); text("X"+number(g.lives,2),444,36);
        box(0,438,width,42,0);
        constexpr char const* tip[] = {"HOLD X TO RUN   Z TO JUMP","X SWORD   S BOOMERANG","AIM AND HOLD X TO FIRE",
                                      "Z DOUBLE JUMP   X WHIP   S AXE","HOLD X TO CHARGE   DOWN Z SLIDE","DOWN TO ROLL   X BEAM OR BOMB"};
        center(tip[g.hero],452,gold);
        break;
    }
    case Screen::Ready:
        box(0,0,width,height,0);
        hud(g);
        center("WORLD "+level(g.stage),162);
        character(g.hero,still(g.player.power),210,268,t);
        text("X "+number(g.lives,2),250,242);
        break;
    case Screen::Over: case Screen::Ending:
        box(0,0,width,height,0);
        hud(g);
        if (g.screen==Screen::Ending) {
            center("THANK YOU "+string(names[g.hero])+"!",148,gold);
            center("YOUR QUEST IS OVER.",184);
            character(g.hero,still(g.player.power),218,308,t);
            put(tiles.at("sceneryPrincessTop"),270,244);
            put(tiles.at("sceneryPrincessBot"),270,276);
        } else center("GAME OVER",220);
        center("PRESS ENTER",364);
        break;
    default:
        world(g);
        if (g.screen==Screen::Paused) {
            box(76,115,360,250,peach); box(80,119,352,242,0);
            center("PAUSE",144,gold);
            center("RESUME",196); center("CHANGE CHARACTER",232); center("TITLE SCREEN",268);
            pic("MushroomSelector",0,98,float(196+g.menu*36));
            center(g.mute ? "M    SOUND OFF" : "M    SOUND ON",322,gold);
        } else if (g.screen==Screen::Clear && g.frame>40) {
            box(64,138,384,64,0);
            center(g.bridgeDown ? "THANK YOU "+string(names[g.hero])+"!" : "COURSE CLEAR",162,gold);
        } else if (g.screen==Screen::Dead && !g.timer) center("TIME UP",190);
    }
}
}


