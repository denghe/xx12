#include "game.h"
#include <bit>

namespace {
struct GunSpec { int level, damage, interval; };
constexpr GunSpec guns[]{
    {}, {1,1,20},{3,2,17},{8,3,14}, {2,2,50},{6,3,60},{12,5,70},
    {5,10,60},{10,20,70},{15,30,80}, {16,35,80},{21,45,80},{26,55,80},
    {20,10,20},{25,15,20},{30,20,20}
};
constexpr const char* names[]{"BLASTER","SHOTGUN","GRENADE","LASER","PULSE GUN"};
struct Upgrade { const char* name; const char* image; int episode, low, high, cost; };
constexpr Upgrade upgrades[]{
    {"FRONT SHIELD %","itemshield",1,4,15,100}, {"RECHARGE","itemrecharge",0,5,30,60},
    {"EXTRA CASH %","itemmoregold",3,4,20,50}, {"REVENGE","itemrevenge",2,15,100,4},
    {"MAGIC FIND %","itemmagicfind",4,4,10,200}, {"EMERGENCY REPAIR","itemmedkit",0,20,300,2}
};
constexpr xx::RGBA8 gold{255,205,70,255}, white{213,235,255,255};
constexpr float pi=3.14159265f;
}

int Item::Required() const { return Gun()?guns[id].level:1; }
int Item::Interval() const { return guns[id].interval*(100-rapid)/100; }
int Item::Value() const {
    if (!id) return 0;
    if (!Gun()) return attribute*upgrades[id-16].cost;
    int value=Required()*(100+50*std::popcount(unsigned(mods)));
    constexpr int pulse[]{125,140,160};
    return Family()==4?value*pulse[id-13]/100:value;
}

std::string Item::Description() const {
    if (!Gun()) return std::format("{}   +{}",upgrades[id-16].name,attribute);
    constexpr const char* tiers[]{"LIGHT","MEDIUM","HEAVY"};
    auto text=std::format("{} {}    LV {}\nDAMAGE {}{}    INTERVAL {} MS",
        tiers[(id-1)%3],names[Family()],Required(),guns[id].damage,Family()==1?" X 4":"",Interval()*10);
    if (mods&Pierce) text+="\nPIERCING";
    if (rapid) text+=std::format("\nFIRE RATE +{}%",rapid);
    if (mods&Knockback) text+="\nKNOCKBACK";
    if (mods&Freeze) text+="\nFREEZE";
    if (boost) text+=std::format("\nSPEED +{}%",boost);
    return text;
}

void Game::LoadInventoryAssets() {
    assets.cashDrop=LoadFrame("cash_M.png");
    assets.cashSmall=LoadFrame("cash_S.png");
    assets.cashHeavy=LoadFrame("cash_H.png");
    assets.shieldDrop=LoadFrame("shieldpickup_01.png");
    assets.chassis=LoadFrame("weapon_slot.png");
    assets.shop=LoadFrame("shop_icon.png");
    assets.chest=LoadFrame("treasure.png");
    assets.shuttle=LoadFrame("shuttle.png");
    assets.complete=LoadFrame("mission_complete.png");
    assets.winSound=LoadSound("missionComplete_missionComplete_embed.opus");
    assets.pickupSound=LoadSound("invPickup_invPickup_embed.opus");
    assets.placeSound=LoadSound("invPlace_invPlace_embed.opus");
    constexpr const char* types[]{"blaster","shotgun","grenade","lazer","pulsegun"};
    constexpr const char* sounds[]{"shoot","shotgunShoot","grenadeShoot","laserShoot","pulseShoot"};
    for (int f=0;f<5;++f) {
        assets.fireSounds[f]=LoadSound(std::format("{0}_{0}_embed.opus",sounds[f]));
        for (int j=0;j<3;++j) {
            int id=1+3*f+j;
            assets.icons[id]=LoadFrame(std::format("{}{}.png",types[f],j==0?"":j==1?"_2":"_3"));
            assets.guns[id]=LoadFrame(std::format("{}_{}.png",types[f],"smh"[j]));
            auto shot=f==2?std::format("{}grenadeshot001.png","smh"[j]):
                f==3?std::string(j==2?"laser_h.png":"laser_m.png"):
                std::format("{}bullet_{}.png",f==4?"pulse":types[f],"SMH"[j]);
            assets.projectiles[id]=LoadFrame(shot);
        }
    }
    for (int i=0;i<6;++i) assets.icons[16+i]=LoadFrame(std::format("{}.png",upgrades[i].image));
    constexpr XY mounts[]{{96,40},{152,40},{27,129},{223,129},{27,200},{69,200},{181,200},{223,200}};
    for (int i=0;i<bagStart;++i) slotPos[i]={mounts[i].x+97,mounts[i].y+323};
    for (int i=0;i<28;++i) {
        slotPos[bagStart+i]={442.f+i%7*48,120.f+i/7*48};
        slotPos[stockStart+i]={78.f+i%7*48,120.f+i/7*48};
    }
}

Item Game::GenerateItem(bool shop,bool rare,bool upgrade) {
    if (upgrade || (shop && Roll(1,100)>60)) {
        for (;;) {
            int index=Roll(0,5);
            auto& u=upgrades[index];
            if (episode<u.episode) continue;
            float progress=float(episode-u.episode)/(9-u.episode);
            int high=int(u.low*1.2f+(u.high-u.low*1.2f)*progress);
            int value=Roll(u.low,high);
            if (shop && value*5/u.high<high*5/u.high-1) continue;
            return {16+index,value};
        }
    }
    int rareFamily=rare?Roll(3,5):0;
    int maximum=level+(level>9?3:level>6?2:level>4?1:0);
    for (int attempt=0;attempt<1000;++attempt) {
        Item item{rare?rareFamily*3:Roll(1,15)};
        int family=item.Family();
        if (family!=2 && family!=3 && Roll(1,10)==1) item.mods|=Item::Pierce;
        if (Roll(1,10)==1) { item.mods|=Item::Rapid; item.rapid=Roll(10,20); }
        if (family!=2 && Roll(1,10)==1) item.mods|=Item::Knockback;
        if (family!=2 && Roll(1,10)==1) item.mods|=Item::Freeze;
        if (family!=3 && Roll(1,10)==1) { item.mods|=Item::Speed; item.boost=Roll(20,75); }
        int count=std::popcount(unsigned(item.mods));
        if (rare) {
            if (count>=2) return item;
            continue;
        }
        if (episode<2 && count>episode) continue;
        int rank=item.Required()-1+count;
        if (shop ? rank<=maximum && (rank>=level-6 || family==4) :
                   rank<=level-1-(level>4) && (family!=4 || Roll(1,5)==1)) return item;
    }
    return Item{1};
}

int Game::Bonus(int id) const {
    int total=0;
    for (int i=4;i<bagStart;++i) if (gear[i].id==id) total+=gear[i].attribute;
    return total;
}

void Game::OpenShop() {
    if (stockTicks<=0) {
        for (int i=stockStart;i<slotCount;++i) gear[i]=i<stockStart+21?GenerateItem(true):Item{};
        stockTicks=6000;
        SaveGame();
    }
    shopReady=false;
    screen=RoboScreen::Shop;
    dragSlot=hoverSlot=-1;
    notice.clear();
}

void Game::MoveItem(int from,int to) {
    if (from<0 || to<0 || from==to || !gear[from].id) return;
    bool buy=from>=stockStart, sell=to>=stockStart;
    if ((buy || sell) && (screen!=RoboScreen::Shop || buy==sell)) return;
    auto& item=gear[from];
    auto& target=gear[to];
    auto fits=[&](int slot,Item const& it) {
        if (slot>=bagStart || !it.id) return true;
        if ((slot<4)!=it.Gun()) { notice=slot<4?"WEAPONS ONLY":"UPGRADES ONLY"; return false; }
        if (it.Required()>level) { notice=std::format("REQUIRES LEVEL {}",it.Required()); return false; }
        return true;
    };
    if (buy && target.id) { notice="CHOOSE AN EMPTY SLOT"; return; }
    if (!fits(to,item) || (!sell && !fits(from,target))) return;
    int price=item.Value()*(buy?7:1);
    if (buy && credits<price) { notice="INSUFFICIENT CASH"; return; }
    if (sell) {
        credits+=price;
        item={};
        notice=std::format("SOLD   +${}",price);
    } else {
        if (buy) credits-=price;
        std::swap(item,target);
        notice=buy?std::format("PURCHASED   -${}",price):"";
    }
    if (assets.placeSound && !headless) PlayAudio(assets.placeSound,.25f);
    SaveGame();
}

void Game::QuickEquip(int family) {
    for (int i=1;i<stockStart;++i) {
        auto& item=gear[i];
        if (item.Gun() && item.Family()==family && item.Required()<=level) { MoveItem(i,0); return; }
    }
}

void Game::UpdateInventory(bool click) {
    if (keyboard[GLFW_KEY_ESCAPE].Once() || keyboard[GLFW_KEY_I].Once() ||
        (click && HitButton({691,520},{132,38}))) {
        dragSlot=hoverSlot=-1;
        if (std::none_of(gear.begin(),gear.begin()+4,[](auto& it){return it.Gun();})) {
            if (credits<500 && std::none_of(gear.begin()+bagStart,gear.begin()+stockStart,[](auto& it){return it.Gun();})) {
                credits=0;
                gear[0]=gear[1]=Item{1};
                notice="BACKUP WEAPONS GRANTED";
                SaveGame();
            } else notice="NO WEAPON EQUIPPED";
            noticeTicks=200;
        }
        screen=RoboScreen::Game;
        return;
    }
    cursor=WorldToStage(mousePos);
    hoverSlot=-1;
    for (int i=0;i<(screen==RoboScreen::Shop?slotCount:stockStart);++i)
        if (HitButton(slotPos[i],{41,41})) { hoverSlot=i; break; }
    if (click) {
        notice.clear();
        if (hoverSlot>=0 && gear[hoverSlot].id) {
            dragSlot=hoverSlot;
            if (assets.pickupSound && !headless) PlayAudio(assets.pickupSound,.25f);
        }
    }
    if (!mousePrev && dragSlot>=0) {
        MoveItem(dragSlot,hoverSlot);
        dragSlot=-1;
    }
}

void Game::RefreshInventory() {
    bool shop=screen==RoboScreen::Shop;
    DrawText(labels[8],std::format("{}      LV {:02}      ${}",shop?"SHOP":"INVENTORY",level,credits),
             {400,43},20,gold,{.5f,.5f});
    DrawText(labels[9],shop?"FOR SALE":"LOADOUT",{222,82},13,white,{.5f,.5f});
    DrawText(labels[12],"BACKPACK",{586,82},13,white,{.5f,.5f});
    DrawText(labels[15],"CLOSE   /   I",{691,520},13,gold,{.5f,.5f});
    int slot=dragSlot>=0?dragSlot:hoverSlot;
    std::string detail="HOVER TO INSPECT\nDRAG TO MOVE OR EQUIP";
    if (slot>=0 && gear[slot].id) {
        auto& item=gear[slot];
        detail=item.Description()+std::format("\n{}   ${}",slot>=stockStart?"BUY":shop?"SELL":"VALUE",
                                             item.Value()*(slot>=stockStart?7:1));
    }
    DrawText(labels[7],detail,{430,328},13,white,{0,0});
    DrawText(labels[6],saveError?"SAVE FAILED":notice,{430,480},13,gold);
    if (!shop) DrawText(labels[11],"DRAG GUNS TO THE FOUR MOUNTS\nAND UPGRADES TO THE LOWER ROW.\n\nALL MOUNTED GUNS FIRE TOGETHER.\n\nVISIT A SHOP TILE TO TRADE.",{222,192},13,white,{.5f,.5f});
    else DrawText(labels[11],"DRAG STOCK TO AN EMPTY SLOT TO BUY    /    DRAG YOUR GEAR TO THE SHOP TO SELL",{400,576},11,white,{.5f,.5f});
}

void Game::DrawInventory() {
    bool shop=screen==RoboScreen::Shop;
    DrawRectStage({400,300},{772,594},{4,15,34,251},9,2,{62,135,188,255});
    DrawFrameStage(assets.chassis,{97,323},{0,0});
    DrawRectStage({586,425},{354,239},{9,34,54,255},5,1,{46,109,149,255});
    DrawRectStage({691,520},{132,38},{16,54,79,255},4,1,gold);
    for (int i=0;i<(shop?slotCount:stockStart);++i) {
        auto& it=gear[i];
        DrawRectStage(slotPos[i],{41,41},{5,18,32,229},3,1,
            i==hoverSlot?gold:it.mods?xx::RGBA8{133,239,153,255}:xx::RGBA8{68,130,170,255});
        if (it.id && i!=dragSlot) DrawFrameStage(assets.icons[it.id],slotPos[i]);
    }
    for (int label : {6,7,8,9,11,12,15}) labels[label].DrawCached();
    if (dragSlot>=0) DrawFrameStage(assets.icons[gear[dragSlot].id],cursor);
}


void Game::UpdateMounts() {
    constexpr float side[]{6,-6,16,-16}, back[]{14,14,16,16};
    // This is PlayerBase.tformed(offsetsX, offsetsY).  The muzzle is the
    // transformed offset and the weapon bitmap extends back toward the body.
    float c=std::cos(bodyRotation), s=std::sin(bodyRotation);
    for (int i=0;i<4;++i) {
        muzzle[i]={player.x+c*side[i]-s*back[i],player.y+s*side[i]+c*back[i]};
        gunPositions[i]={muzzle[i].x+s*recoil[i]*.5f,muzzle[i].y-c*recoil[i]*.5f};
    }
}

void Game::FirePlayer() {
    // PlayerBase.handleFiring() returns immediately while beforeTeleporting().
    if (teleportDelta < 0) return;
    if (std::hypot(aim.x-player.x,aim.y-player.y)<32) return;
    constexpr int offsets[]{0,50,25,75};
    constexpr float side[]{6.f,-6.f,16.f,-16.f}, back[]{14.f,14.f,16.f,16.f};
    int mounted=0;
    float power=(1+.05f*(level-1))/(1+.15f*episode);
    power=std::max(1.01f,power*(episode==8?1.1f:episode==9?1.25f:1.f));
    for (int i=0;i<4;++i) {
        auto& gun=gear[i];
        if (!gun.Gun() || (gameTicks+offsets[mounted++])%gun.Interval()) continue;
        int f=gun.Family();
        recoil[i]=8;
        int shotCount=++weaponShotCount[i];
        float c=std::cos(bodyRotation), s=std::sin(bodyRotation);
        if (detailHigh && (f!=0 || shotCount%4==0)) {
            XY local{side[i],back[i]-20.f};
            XY casingPos{player.x+c*local.x-s*local.y,player.y+s*local.x+c*local.y};
            auto casings=EmitParticles("BulletCasing",casingPos,bodyRotation+pi,int(RoboFxLayer::Player));
            float vx=(side[i]>=0.f?1.f:-1.f)*4.f*(.8f+float(Roll(0,1000))/1000.f*.2f);
            float vy=(float(Roll(0,1000))/1000.f-.5f)*.5f;
            XY velocity{c*vx-s*vy,s*vx+c*vy};
            for (int idx : casings) if (idx<int(particles.size())) particles[idx].vel={velocity.x*.5f,velocity.y*.5f};
        }
        char const* flash=f==3?"LaserShoot":f==4?"PulseShoot":"Shoot";
        EmitParticles(flash,muzzle[i],bodyRotation+pi,int(RoboFxLayer::Floor));
        float damage=float(int(guns[gun.id].damage*power));
        for (int pellet=0;pellet<(f==1?4:1);++pellet) {
            float spread=f==1?9.f:f==2 || f==3?0.f:1.f;
            float angle=playerRotation-pi*.5f+spread*Roll(-1000,1000)*pi/180000;
            float speed=float(f==2?500:f==1?Roll(600,800):Roll(700,800))*(1+gun.boost*.01f);
            RoboBullet b{muzzle[i],{std::cos(angle)*speed,std::sin(angle)*speed},damage,f==1?.81f:2.f};
            b.angle=angle+pi*.5f;
            b.weaponIndex=f;
            b.item=gun.id;
            b.mods=gun.mods;
            b.explosive=f==2;
            b.splashRadius=82;
            b.piercing=gun.mods&Item::Pierce;
            if (f==3) {
                b.origin=b.pos;
                b.target={aim.x+b.pos.x-player.x,aim.y+b.pos.y-player.y};
                b.beamDuration=std::clamp(int(std::hypot(aim.x-player.x,aim.y-player.y)/20),10,30)*12/10;
            }
            bullets.push_back(b);
        }
        if (assets.fireSounds[f] && !headless) PlayAudio(assets.fireSounds[f],.25f);
    }
}

void Game::HitPlayer(float damage, XY origin) {
    playerFlash=6;
    float angle=std::atan2(origin.y-player.y,origin.x-player.x);
    if (std::abs(std::remainder(angle-playerRotation+pi*.5f,pi*2))<pi*.25f)
        damage*=std::max(0.f,1-Bonus(16)*.01f);
    shield-=damage*(episode==8?.9f:episode==9?.8f:1.f)/Capacity();
}

bool Game::AddToBag(Item item) {
    auto last=gear.begin()+stockStart;
    auto slot=std::find_if(gear.begin()+bagStart,last,[](auto& it){return !it.id;});
    if (slot==last) {
        notice="BACKPACK FULL";
        noticeTicks=150;
        return false;
    }
    *slot=item;
    notice=item.Description();
    if (auto end=notice.find('\n');end!=std::string::npos) notice.resize(end);
    noticeTicks=150;
    if (assets.placeSound && !headless) PlayAudio(assets.placeSound,.25f);
    return true;
}

void Game::DropLoot(XY pos,int rank,bool crate) {
    if (crate && !roomLoot.contains({roomX,roomY,2}) && Roll(1,10)==1) {
        auto& room=*FindRoom(roomX,roomY);
        if (!std::ranges::any_of(room.objects,[](auto& o){return o.type==28;})) {
            if (std::hypot(player.x-pos.x,player.y-pos.y)>120) {
                traps.push_back(pos);
                roomLoot.emplace(roomX,roomY,2);
            }
            return;
        }
    }
    if (!crate && IsSolidAt(pos,1)) return;
    for (auto& p : pickups) if (std::hypot(pos.x-p.pos.x,pos.y-p.pos.y)<80) return;
    for (auto& d : drops) if (d.x==roomX && d.y==roomY && std::hypot(pos.x-d.pos.x,pos.y-d.pos.y)<80) return;
    int stacks=0;
    for (int i=4;i<bagStart;++i) stacks+=gear[i].id==20;
    float chance=1+Bonus(20)*.01f*(1.1f-.1f*stacks);
    if (crate) chance*=.5f;
    auto roll=[&](float probability){ return Roll(1,10000)<=probability*chance*10000; };
    Item item;
    if (dropCount<7) {
        if (++dropCount<7) return;
        item={1};
    } else if (rank==2) {
        item=GenerateItem(false);
    } else if (roll(std::min(.1f,.2f*(1-shield)))) item={-1};
    else if (roll(.2f)) item={0,Roll(20+10*episode,60+40*episode)};
    else if (rank>0 && roll(.05f)) item=GenerateItem(false);
    else if (rank>0 && roll(.05f)) item=GenerateItem(false,false,true);
    else return;
    if (item.id>0 && !roomLoot.emplace(roomX,roomY,item.Gun()?0:1).second) return;
    drops.push_back({roomX,roomY,FreePosition(pos,14),item});
}

bool Game::CollectLoot() {
    return std::erase_if(drops,[&](auto& drop){
        if (drop.x!=roomX || drop.y!=roomY || std::hypot(player.x-drop.pos.x,player.y-drop.pos.y)>=30) return false;
        auto& it=drop.item;
        if (it.id>0) return AddToBag(it);
        if (!it.id) credits+=it.attribute*(100+Bonus(18))/100;
        else shield=std::min(1.f,shield+.05f);
        return true;
    })!=0;
}
