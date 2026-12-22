
#include "scene.h"
#include "swf_geometry.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace smc {
using std::string;
constexpr unsigned sky = 0x5c94fc, gold = 0xfcbc3c, peach = 0xfcbcb0;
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
        if (label != "-") labels[clip][label] = index;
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
    text(s,width/2-int(s.size()*8*scale),y,color,scale);
}
// Text positions are the DefineEditText placements. replaceTextField
// subtracts one from y. The font baseline is 18 px (ascent 23040 at 16 pt)
// and the first ink row is -13. Net vertical offset from the SWF origin is 4.
void Scene::hud(Game const& g) {
    bool selecting = g.screen == Screen::Select;
    bool black = g.screen == Screen::Ready || g.screen == Screen::Over || g.screen == Screen::Ending;
    int coin = black ? 39 : selecting ? 0 : g.water() ? 13 : g.room.music=="dungeon" ? 26 :
               g.room.music=="underGround" ? 39 : 0;
    // Keep the score block at the left edge and anchor world/time to the right.
    constexpr int wide = width-512;
    text(names[g.hero],47,32);
    text(number(g.score,6),47,48);
    pic("HudCoin",coin+(black ? 0 : (selecting ? g.frame : g.ticks)/6%12),184,56);
    pic("HudTimes",0,0,0);
    text(number(g.coins,2),208,48);
    text("WORLD",287+wide,32);
    text(level(g.stage),303+wide,48);
    if (selecting) {
        pic("Lives",0,float(wide),0);
        text(number(g.lives,2),433+wide,48);
    } else {
        text("TIME",400+wide,32);
        if (!black && g.room.music!="intro") text(number((g.timer+116)/117,3),416+wide,48);
    }
}

// Stage symbols 330/201/238/605/142/503 have different timelines from
// their playable counterparts, including different power-state boundaries.
void Scene::stageHero(Hero hero, int power, float x, float y, bool left, int walk, int wind,
                      Selection const* choice, int elapsed, float ox) {
    constexpr char const* clipsByHero[] = {"SelMario","SelLink","SelBill","SelSimon","SelMega","SelSamus"};
    constexpr int length[] = {3,2,6,4,4,3};
    string name = clipsByHero[hero];
    auto const& frames = labels.at(name);
    auto suffix = "_"+std::to_string(hero==Mega && power==1 ? 1 : power+1);
    auto pose = [&](string const& action) { return frames.at(action+suffix); };
    int n = pose("stand");
    int first = pose(hero==Bill || hero==Mega || hero==Samus ? "walk-1" : "walkStart");
    if (!choice) {
        if (walk >= 0) n = first+walk%length[hero];
    } else {
        auto& s = *choice;
        switch (hero) {
        case Mario:
            if (s.marioVy || s.marioY < 200) n = pose("jump");
            y = s.marioY;
            break;
        case Link: n = pose("raiseArms"); break;
        case Bill: n = frames.at("electrocuteStart") + elapsed*2/3%2; break;
        case Simon:
            x = s.simonX+ox;
            left = s.simonPhase == 0;
            if (s.candle >= 0) pic("Candle",s.candle,293+ox,s.candleY);
            if (s.simonPhase == 0 || s.simonPhase == 2) n = first+s.animTick%4;
            else if (s.simonPhase == 1 && s.animTick<3) n = pose("attackStart")+s.animTick;
            break;
        case Mega:
            y = s.megaY;
            n = std::min(pose("teleportStart")+s.animTick,pose("teleportEnd"));
            break;
        case Samus: n = pose("standFront"); break;
        }
    }
    pic(name,n,x,y,left);
    if (hero == Mega && !choice) {
        auto& offset = clips.at("SelMegaAnchor").at(n);
        pic("MegaManHead",power==2 ? 13 : power ? 8 : wind%2,x+(left ? -offset.x : offset.x),y+offset.y,left);
    }
}

void Scene::title(Game const& g, bool gamepad) {
    constexpr float centerX = width*.5f;
    box(0,0,width,height,sky);
    // Tile the original 512-wide title diorama to fill the widescreen sky.
    for (int x=0;x<width;x+=512) pic("Title",0,float(x),0);
    // TitleScreen: scale 7/s, hold 4500 ms, shrink, grow title, wait 700 ms.
    constexpr int scaleTicks = (60+6)/7, logoEnd = 2*scaleTicks+270;
    int t = g.frame;
    if (t < logoEnd) {
        float scale = std::min({1.f,(t+1)*7.f/60,(logoEnd-t)*7.f/60});
        put(clips.at("Logo")[0],centerX,204,false,0xffffff,scale);
        return;
    }
    t -= logoEnd;
    put(clips.at("TitlePanel")[0],centerX,160,false,0xffffff,std::min(1.f,(t+1)*7.f/60));
    t -= scaleTicks;
    if (t<0) return;
    constexpr int initialWidth[] = {24,30,46,32,42,44};
    int start = 42;
    // Spread the six original character stops across the wider stage.
    auto titleX = [](int x) {
        constexpr float first = 55, last = 459, margin = 56;
        return margin+(x-first)*(width-2*margin)/(last-first);
    };
    // Slightly faster than the 4:3 script's 100 px/s so all six entrances
    // still finish at the original 1200-tick mark on the wider stage.
    constexpr float walkSpeed = 137.f;
    for (Hero hero : {Mario,Mega,Link,Simon,Samus,Bill}) {
        if (t < start) break;
        auto stop = swf::title[hero];
        bool left = stop.left;
        float stopX = titleX(stop.x);
        float from = left ? width+initialWidth[hero]*.75f : -initialWidth[hero]*.75f;
        float distance = std::abs(stopX-from);
        int duration = int(distance*60/walkSpeed)+1;
        bool walking = t-start < duration;
        float x = walking ? from+(left ? -1 : 1)*(t-start)*walkSpeed/60 : stopX;
        stageHero(hero,hero==Bill || hero==Mega,x,float(stop.y),left,walking ? t/6-start/6 : -1,0);
        start += duration+42;
    }
    if (t/30%2==0) {
        for (int shadow : {1,0}) {
            unsigned color = shadow ? 0 : 0xffffff;
            center(gamepad ? "PRESS A OR START" : "PRESS ENTER OR CLICK",321+shadow,color);
            center("TO BEGIN",352+shadow,color);
        }
    }
    if (g.unlocked) {
        box(width/2-112,420,224,24,0);
        center("< WORLD "+level(g.stage)+" >",424);
    }
}

void Scene::select(Game const& g) {
    auto& s = g.selection;
    // The interleaved island/actor composition is kept at its original 512x480
    // geometry and centred inside the widescreen stage; clouds and HUD span the
    // full width.
    constexpr float panel = (width-512)*.5f;
    box(0,0,width,height,sky);
    for (int i=0;i<=3;++i) pic("Clouds",i%2,float(i*512-g.frame%1024),0);
    // Preserve depth order from DefineSprite 656, including foreground islands.
    auto draw = [&](Hero hero) {
        bool active = hero == g.hero;
        auto pos = swf::selection[hero];
        stageHero(hero,active ? g.player.power : g.powers[hero],float(pos.x)+panel,float(pos.y),pos.left,
            active ? g.frame/6-s.cursorTick/6 : -1,g.frame/6,
            active && s.chosen() ? &s : nullptr,g.frame-s.chosenTick,panel);
    };
    pic("Island",0,panel,0); draw(Mega);
    pic("Island",1,panel,0); draw(Link);
    pic("Island",2,panel,0); draw(Bill);
    pic("Island",3,panel,0); draw(Mario);
    pic("Island",4,panel,0); draw(Samus); draw(Simon);
    pic("Island",5,panel,0);
    constexpr int tx[] = {64,112,198,288,361,441}, ty[] = {149,360,214,90,312,159};
    if (!s.chosen()) pic("Triangle",0,float(tx[g.hero])+panel,float(ty[g.hero]-(g.hero==Mario && g.player.power ? 32 : 0)));
    hud(g);
    auto pos = swf::names[g.hero];
    auto name = g.hero==Bill ? "BILL R." : names[g.hero];
    text(name,int(pos.x+panel)+1,pos.y+5,0);
    text(name,int(pos.x+panel),pos.y+4);
}

void Scene::character(Hero hero, Player const& p, float x, float y, int t, bool dead, bool swim, bool onPole, bool black, bool pipe) {
    int power = p.power, age = p.motionAge;
    bool hit = p.transform<0;
    int elapsed = 60-std::abs(p.transform);
    // Character.powerUpEnd commits pState after the freeze. Only these
    // two upgrades request swapPsStart (ANIM_SLOW_TMR, 100 ms).
    bool upgrade = p.transform>0;
    bool swap = (hero==Mega && !p.previousPower) || (hero==Samus && p.previousPower==1);
    if (hit || upgrade) power = (hit || swap) && elapsed/6%2 ? p.power : p.previousPower;
    int slow = age/6, verySlow = age*10/69, moderate = age*2/9;
    bool left = p.face<0, jump = !p.grounded, run = p.vx!=0;
    int flash = 0;
    if (upgrade && !(hero==Mario && !p.previousPower)) flash = elapsed/2%4;
    else if (!dead && p.star) flash = (p.star>150 ? (720-p.star)/2 : 285+(150-p.star)/6)%4;
    unsigned tint = !upgrade && !p.star && p.charge>=33 && t%4<2 ? gold : 0xffffff;
    auto part = [&](string const& s,int frame,float px,float py) {
        pic(flash ? s+"Flash"+std::to_string(flash) : s,frame,px,py,left,tint);
    };
    auto draw = [&](string const& s,int frame) { part(s,frame,x,y); };
    switch (hero) {
    case Mario: {
        if (dead) { draw("Mario",27); break; }
        if (p.transform>0 && !p.previousPower) { draw("Mario",100+std::min(12,elapsed/3)); break; }
        if (hit) { draw("Mario",114+elapsed*2/9); break; }
        int base = power*31;
        int pose = jump ? (power==2 ? 12 : 6) : p.skid ? (power==2 ? 11 : 5) :
                   run ? 2+p.walkFrame : 1;
        if (swim && jump) {
            pose = (power==2 ? 13 : 7);
            if (p.paddle>0) pose += 2+(36-p.paddle)*2/9;
            else if (p.paddle<0) pose += 10+(45+p.paddle)*2/9;
            else pose += moderate%2;
        }
        if (power==2 && p.attack) pose = run && !jump ? 6+p.walkFrame : 10;
        if (power && p.crouch) pose = power==2 ? 35 : 29;
        constexpr int climbStart[] = {28,58,95};
        draw("Mario",p.climbing ? climbStart[power]+age/3%2 : base+pose);
        break;
    }
    case Link: {
        if (dead) {
            int n = t*2/9;
            if (n<40) draw("Link",n<9 ? 24+n%2 : n<13 ? 26 : n<29 ? 26+(n-13)%4 :
                           n<38 ? 30 : 31+n-38);
            break;
        }
        int base = power==0 ? 0 : power==1 ? 34 : 60;
        int pose = jump ? (power ? 17 : 16) : run ? 2+slow%2 : 1;
        if (p.attack) {
            int part = p.throwing ? std::min(2,p.attackAge/(jump ? 6 : 3)) :
                       p.attackAge<9 ? 0 : p.attackAge<11 ? 1 : 2;
            pose = (p.throwing ? 10 : 4)+part+(part==2 && jump ? 2 : 0);
        } else if (p.downStab || p.upStab) pose = (power ? 18 : 17)+(p.upStab ? 2 : 0)+(age>0);
        if (p.climbing) pose = (power ? 23 : 22)+slow%2;
        draw("Link",base+pose);
        break;
    }
    case Bill: {
        int base = power==0 ? 0 : power==1 ? 15 : 25;
        if (dead) draw("Bill",9+std::min(4,t*10/69));
        else if (onPole) draw("Bill",base+1);
        else if (p.crouch) part("Bill",base+8,x,y+(p.recoilTicks ? 2 : 0));
        else if (p.climbing) draw("Bill",base+2+slow%2);
        else if (jump && p.jumped) draw("Bill",base+4+moderate%4);
        else {
            int legs = jump ? 1 : run ? 2+verySlow%3 : 0;
            if (pipe) legs = 2+(t/4)%3;
            int torso = jump ? 4 : p.aiming ? (p.movingAim ? 2 : 1) : p.aimingDown && run ? 3 :
                        run && !p.attack ? 5+verySlow%6 : 0;
            part("BillLegs",6*power+legs,x,y-38);
            // BillLegs.checkFrame also lowers the torso on walk-2 between shots.
            int drop = p.recoilTicks ? p.recoilOffset : legs==3 ? 2 : 0;
            part("BillTorso",torso,x,y-38+drop);
        }
        break;
    }
    case Simon: {
        int base = power==0 ? 0 : power==1 ? 29 : 56;
        bool launch = p.jumped && !age && p.vy<0;
        int pose = jump ? (launch ? 17 : p.vy<0 ? 15 : 1) : p.crouch ? 17 : run ? 2+verySlow%4 : 1;
        if (p.attack) pose = (p.throwing ? 10 : 6)+(p.crouch ? 12 : 0)+std::min(2,p.attackAge*10/69);
        if (p.climbing) pose = onPole ? 25 : 13+slow%2;
        if (hit) pose = 16;
        draw("Simon",dead ? (!p.landedAt ? 16 : 26+(t-p.landedAt>=28)) : base+pose);
        break;
    }
    case Mega: {
        if (dead) {
            // MegaManParticle.separate sets each component independently.
            for (int ring=0;ring<2;++ring) {
                float d = 10+std::max(0,t-18)*(ring ? 275.f : 150.f)/60;
                for (int dx=-1;dx<=1;++dx) for (int dy=-1;dy<=1;++dy) {
                    if ((!dx && !dy) || (!ring && dx && dy)) continue;
                    auto count = drawList.size();
                    pic("MegaManParticle",t/2%4,x+dx*d,y-p.h*.5f+dy*d);
                    if (drawList.size()!=count) drawList.back().alpha = 153;
                }
            }
            if (t>=18) break;
        }
        int pose = jump ? (p.attack ? 15 : 14) : run ? (p.attack ? 8 : 4)+slow%4 : p.attack ? 2 : 3;
        if (p.crouch) pose = 18;
        if (p.climbing) pose = 16+slow%2;
        if (hit) pose = 12;
        int body = (power==2 ? 23 : 0)+pose;
        draw("MegaMan",body);
        auto& anchor = clips.at("MegaManAnchor").at(body);
        float hx = x+(left ? -anchor.x : anchor.x), hy = y+anchor.y;
        bool covered = pose==6 || pose==10, open = pose==14 || pose==15 || pose==18;
        if (pipe) {
            covered = ((t/4)%3)==2;
            open = !covered;
        }
        int wind = !power && !hit && !p.climbing && (run || jump || p.crouch) ? (slow+int(!p.grounded))%2 : 0;
        int head = power ? (power==2 ? 13 : 8)+(hit ? 2 : p.climbing ? 4 : covered ? 3 : int(open)) :
                   hit ? 4 : p.climbing ? 7 : (covered ? 5 : open ? 2 : 0)+wind;
        part("MegaManHead",head,hx,hy);
        if (!power && black) part("MegaManHairOutline",wind,hx+(left ? -1 : 1),hy-4);
        break;
    }
    case Samus: {
        if (dead) {
            // SamusGuts types 1..3 travel right, 4..6 travel left.
            constexpr float offset[] = {48,30,12}, speed[] = {200,200,100}, gravity[] = {500,350,150};
            if (t*150<=100*60) for (int i=0;i<6;++i) {
                int r = i%3;
                float dy = -offset[r]-speed[r]*t/60+gravity[r]*t*(t+1)/7200;
                pic("SamusGuts",i*4+t/2%4,x+(i<3 ? 1 : -1)*(10+150.f*t/60),y+dy);
            }
            break;
        }
        int pose = jump ? 19+(p.aiming ? 2 : 0)+bool(p.attack) :
                   run ? (p.aiming ? 12 : 3)+(p.attack ? 4 : 0)+age/3%3 :
                   (p.aiming ? 10 : 1)+bool(p.attack);
        if (p.flipping) pose = 23+age/2%4;
        if (p.crouch) pose = 30+age/2%4;
        if (p.climbing) pose = onPole ? 27 : 28+slow%2;
        draw("Samus",power*35+pose);
        break;
    }
    }
}

void Scene::actor(Actor const& a, Game const& g) {
    using enum Kind;
    float x = a.x-std::round(g.camera), y = a.y;
    if (x < -200 || x > width+200 || a.removed) return;
    int v = a.variant, step = a.age/6%2, spin = a.age/2%4;
    int flash = a.flash && !a.white ? (24-a.flash)/2%4 : 0;
    // Enemy.changeColor cycles every ANIM_FAST_TMR (33.33 ms), while
    // BillLegs/MegaManHead keep their own child timeline on the pipe.
    int childAge = a.age;
    bool fallen = a.kind==Fallen;
    auto draw = [&](string const& name, int n, bool flip=false) {
        auto clip = a.white ? name+"White" : flash ? name+"Hit"+std::to_string(flash) : name;
        if (!fallen) { pic(clip,n,x,y,flip); return; }
        auto const& f = clips.at(clip).at(n);
        if (y<=0 || y-f.h>=height || x+f.w<0 || x-f.w>width) return;
        drawList.push_back({f.u,f.v,f.w,f.h,int(std::round(x+(flip ? -f.x : f.x))),
                            int(std::round(y)),flip ? -1.f : 1.f,-1.f,0xffffff});
    };
    auto kind = fallen ? a.original : a.kind;
    if (fallen && (kind==Wing || kind==Koopa)) kind = Shell;
    switch (kind) {
    case Goomba: draw("Goomba",(flash ? 9 : v*3)+step); break;
    case Flat: draw("Goomba",std::min(2,v)*3+2); break;
    case Koopa: case Wing: draw("Koopa",(flash ? 19 : 6*v)+(a.kind==Wing ? 0 : 2)+step,a.vx<0); break;
    case Beetle: draw("Beetle",(flash ? 10 : 3*v)+step,a.vx<0); break;
    case Shell:
        if (v<3) {
            bool feet = !a.vx && a.age>=228 && (a.age-228)*10/69%2==0;
            draw("Koopa",(flash ? 19 : 6*v)+4+feet);
        } else draw("Beetle",3*(v-3)+2);
        break;
    case Plant: draw("Piranha",(flash ? 5 : 2*v)+step); break;
    case Squid: draw("Bloopa",(flash ? 3 : 0)+!a.active); break;
    case Fish: case FlyingFish: draw("Cheep",(flash ? 9 : 3*v)+step,a.vx<0); break;
    case Spiny: draw("Spiney",fallen ? 2 : (flash ? 5 : 0)+(a.active ? 2 : 0)+step,a.vx<0); break;
    case Cloud: draw("Lakitu",(flash ? 2 : 0)+(a.age%120>98)); break;
    case HammerBro: draw("HammerBro",(flash ? 9 : v*4)+step+(a.windup ? 2 : 0),a.x>g.player.x); break;
    case Bowser: draw("Bowser",fallen ? 5+g.stage/4 : (flash ? 14 : 0)+step+(a.windup ? 0 : 2),a.x>g.player.x); break;
    case Bullet: draw("BulletBill",v,a.vx<0); break;
    case Coin: draw("Coin",13*v+a.age/6%12); break;
    case ScorePop: {
        // ScorePop centres the TextField on the pickup.
        auto const& font = clips.at("ScoreFont");
        auto digits = std::to_string(a.variant);
        float left = x;
        for (char ch : digits) left -= font[ch-'0'].w*.5f;
        for (char ch : digits) {
            auto const& f = font[ch-'0'];
            put(f,left,y-7);
            left += f.w;
        }
        break;
    }
    case Points: draw("FlyingCoin",1+a.age/2%4); break;
    case Star: draw("Star",spin); break;
    case Life: case Mushroom: draw("Mushroom",a.kind==Life ? 1 : 0); break;
    case Flower: draw("FireFlower",spin); break;
    case Axe: draw("BowserAxe",a.age/6%12); break;
    case Bar:
        for (int j=0;j<int(a.radius);++j) {
            auto offset = barOffset(a.age,v,j);
            pic("BarFlame",a.age/6%4,x+offset.x,y+offset.y);
        }
        break;
    case LavaBall: draw("LavaFireBall",a.vy>0); break;
    case Platform: draw("Platform",v*8+int(a.radius/8)-1); break;
    case Fallen: break;
    case SwordShard: {
        auto const& f = clips.at("LinkSwordProjectileExplosion")[spin];
        drawList.push_back({f.u,f.v,f.w,f.h,int(std::round(x))+(a.vx<0 ? -f.x : f.x),
                           int(std::round(y))+(a.vy>0 ? -f.y : f.y),
                           a.vx<0 ? -1.f : 1.f,a.vy>0 ? -1.f : 1.f,0xffffff});
        break;
    }
    case Debris: draw("BrickPiece",v); break;
    }
}

void Scene::projectile(Shot const& s, Game const& g) {
    using enum Weapon;
    int spin = s.age/2%4;
    auto draw = [&](string const& name,int n) { pic(name,n,s.x-std::round(g.camera),s.y,s.vx<0); };
    switch (s.kind) {
    case Fire: draw("MarioFireBall",s.impact ? 5+(6-s.life)/3 : s.age/3%4); break;
    case Sword: draw("LinkSwordProjectile",spin); break;
    case Boomerang: draw("LinkBoomerang",(s.power==2 ? 4 : 0)+spin); break;
    case Bullet:
        put(clips.at("BillBullet")[s.impact ? 2 : s.power ? 1 : 0],
            s.x-std::round(g.camera),s.y,s.vx<0,0xffffff,s.scale());
        break;
    case WhipAxe: draw("SimonProjectile",s.age/6%4); break;
    case Plasma: {
        constexpr int first[] = {0,1,5,9,3,12}, count[] = {1,2,4,3,2,3};
        int type = (s.power==2 ? 3 : 0)+s.chargeLevel;
        draw("MegaManBullet",first[type]+s.age/2%count[type]);
        break;
    }
    case Beam: draw(s.vy<0 && !s.impact ? "BeamUp" : "SamusShot",2*s.power+s.impact); break;
    case Bomb:
        if (s.life>12 || !((12-s.life)/2%2))
            draw("SamusBomb",6*s.power+(s.life<=24 ? 2+std::min(2,(24-s.life)/6) : spin%2));
        break;
    case Hammer: draw("Hammer",(s.power ? 5 : 0)+s.age*2/9%4); break;
    case Flame: pic("BowserFireBall",spin%2,s.x-std::round(g.camera),s.y); break;
    }
}

void Scene::world(Game const& g) {
    auto const& a = g.room;
    box(0,0,width,height,a.sky=="skyBlue" ? sky : a.sky=="darkBlue" ? 0x2038ec : 0);
    auto cam = std::round(g.camera);
    Frame const* flag = nullptr;
    if (g.castleTicks && g.stage%4!=2)
        pic("CastleFlag",0,g.exitX-48-cam,g.exitY-160-std::min(25.6f,g.castleTicks*90.f/60));
    for (auto const& enemy : g.actors)
        if (enemy.kind == Kind::Plant || enemy.kind == Kind::Points || enemy.delay) actor(enemy,g);
    if (g.vineX) for (int i=0;i<g.vineBase;i+=32) pic("VineSegment",0,g.vineX-cam,float(i));
    auto drawPlayer = [&] {
        heroBegin = drawList.size();
        if (!g.playerHidden) {
            auto p = g.player;
            // The pipe state holds a standing cel on ascent and keeps walking
            // on horizontal entry, although both velocities are zero.
            if (g.pipe) {
                p.grounded = true;
                p.star = 0;
                if (g.pipe.phase==PipePhase::Right) p.vx = 50.f/60;
            }
            character(g.hero,p,p.x-cam,p.y,g.screen==Screen::Dead ? g.frame : g.ticks,
                      g.screen==Screen::Dead,g.water(),g.onPole(),a.sky=="black",bool(g.pipe));
            if (p.immune && (p.transform>=0 || g.hero==Mario))
                for (auto i=heroBegin;i<drawList.size();++i) drawList[i].alpha = 166;
        }
        heroEnd = drawList.size();
    };
    if (g.pipe) drawPlayer(); // Level.sortChildren: behindGround
    int firstCol = std::max(0,int(std::floor(cam/32.f)));
    int endCol = std::min(a.columns,int(std::ceil((cam+width)/32.f))+1);
    for (int row=0;row<15;++row) for (int col=firstCol;col<endCol;++col) {
        auto& c = a.cells[row*a.columns+col];
        float x = col*32.f-cam+(c.shift ? 16 : 0), y = row*32.f;
        if (c.bump) {
            int n = 19-c.bump;
            y += n*(-150.f/60)+(n*(n-1)/2)*1000.f/3600;
        }
        switch (c.type) {
        case Block::Empty: case Block::Hidden: break;
        case Block::Used: pic("ItemBlock",c.art.find("Blue")!=string::npos ? 42 : c.art.find("Gray")!=string::npos ? 43 : 39,x,y); break;
        case Block::Question: pic("ItemBlock",(c.art=="itemBlockBlue" ? 13 : c.art=="itemBlockGray" ? 26 : 0)+g.ticks/6%12,x,y); break;
        case Block::Spring: pic("Spring",(c.art=="springGray" ? 5 : 0)+(12-c.spring)/3%4,x+16,y+32); break;
        case Block::Bridge: pic("BowserBridge",0,x,y); break;
        case Block::Cannon: pic("Canon",0,x,y); break;
        default:
            if (c.art=="colorRed" || c.art=="colorLightBlue") box(int(x),int(y),32,32,c.art=="colorRed" ? 0xd82800 : 0x3cbcfc);
            else if (c.art.starts_with("sceneryTxt_")) text(c.art.substr(11),int(x)+7,int(y)+9-(c.shift ? 16 : 0));
            else if (c.art=="sceneryText_WelcomeToWarpZone") text("WELCOME TO WARP ZONE!",int(x)+7,int(y)+9);
            else if (c.art=="flagGreen" || c.art=="flagBlue") flag = &tiles.at(c.art);
            else put(tiles.at(c.art),x,y);
        }
    }
    // Level.updLevTiles places the flag above the pole scenery.
    if (flag) put(*flag,g.goal-cam,g.flagY);
    if (g.castleTicks && g.castleTicks<=g.fireworks*24) {
        constexpr Offset offsets[] = {{-1,-4},{-3,-1},{3,-3},{3,0},{0,-3},{-3,-1}};
        int age = g.castleTicks-1;
        auto [dx,dy] = offsets[age/24];
        int pose = age%24*10/69;
        if (pose<3) pic("Firework",pose,g.exitX-48-cam+dx*32+(g.stage%4==2 ? 32 : 0),g.exitY-192+dy*32);
    }
    for (auto const& enemy : g.actors)
        if (enemy.kind != Kind::Plant && enemy.kind != Kind::Points && !enemy.delay) actor(enemy,g);
    for (auto const& s : g.shots) projectile(s,g);
    if (!g.pipe) drawPlayer();
    if (g.flagScore) {
        // FlagPole.touchPlayer puts the text field at hRht. The baseline of
        // the embedded ScoreFont gives its first ink row at y+5.
        float left = g.goal-cam+6+2;
        float top = Game::flagTop+Game::flagBottom-g.flagY+5;
        for (char ch : std::to_string(g.flagScore)) {
            auto const& f = clips.at("ScoreFont")[ch-'0'];
            put(f,left,top);
            left += f.w;
        }
    }
    hud(g);
}

void Scene::compose(Game const& g, bool gamepad) {
    drawList.clear();
    int t = g.ticks;
    auto still = [](int power=0) { Player p; p.grounded = true; p.power = power; return p; };
    switch (g.screen) {
    case Screen::Title: title(g,gamepad); break;
    case Screen::Select: select(g); break;
    case Screen::Ready: {
        constexpr int panel = (width-512)/2;
        box(0,0,width,height,0);
        hud(g);
        constexpr int portrait[] = {0,6,3,15,9,12};
        pic("Portrait",portrait[g.hero]+g.player.power,209+panel,230);
        text("WORLD "+level(g.stage),175+panel,160);
        pic("Times",0,248+panel,233);
        text(number(g.lives,2),272+panel,224);
        break;
    }
    case Screen::Over: case Screen::Ending:
        box(0,0,width,height,0);
        hud(g);
        if (g.screen==Screen::Ending) {
            constexpr int panel = (width-512)/2;
            center("THANK YOU "+string(names[g.hero])+"!",148,gold);
            center("YOUR QUEST IS OVER.",184);
            character(g.hero,still(g.player.power),218+panel,308,t);
            put(tiles.at("sceneryPrincessTop"),270+panel,244);
            put(tiles.at("sceneryPrincessBot"),270+panel,276);
        } else center("GAME OVER",220);
        center(gamepad ? "PRESS A OR START" : "PRESS ENTER",364);
        break;
    default:
        world(g);
        if (g.screen==Screen::Paused) {
            int x = (width-360)/2;
            box(x,115,360,250,peach); box(x+4,119,352,242,0);
            center("PAUSE",144,gold);
            center("RESUME",196); center("CHANGE CHARACTER",232); center("TITLE SCREEN",268);
            pic("MushroomSelector",0,float(x+22),float(196+g.menu*36));
            center(string(gamepad ? "BACK" : "M")+"    SOUND "+(g.mute ? "OFF" : "ON"),322,gold);
        } else if (g.screen==Screen::Clear && g.bridgeDown && g.frame>40) {
            box((width-384)/2,138,384,64,0);
            center("THANK YOU "+string(names[g.hero])+"!",162,gold);
        } else if (g.screen==Screen::Dead && !g.timer) center("TIME UP",190);
    }
}
}


