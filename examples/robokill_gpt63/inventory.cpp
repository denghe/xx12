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
    {"RIOT SHIELD","itemshield",1,4,15,100}, {"SHIELD CHARGER","itemrecharge",0,5,30,60},
    {"CASH SENSOR","itemmoregold",3,4,20,50}, {"REVENGE DETONATOR","itemrevenge",2,15,100,4},
    {"RARE WEAPON SENSOR","itemmagicfind",4,4,10,200}, {"EMERGENCY REPAIR","itemmedkit",0,20,300,2}
};
std::string ItemName(Item const& item) {
    if (!item.Gun()) return upgrades[item.id-16].name;
    constexpr const char* tiers[]{"LIGHT","MEDIUM","HEAVY"};
    return std::format("{} {}",tiers[(item.id-1)%3],names[item.Family()]);
}
std::string ItemFlavor(Item const& item) {
    if (!item.Gun()) return std::format("{} +{}",upgrades[item.id-16].name,item.attribute);
    std::string text;
    if (item.mods&Item::Pierce) text+="PIERCING, ";
    if (item.mods&Item::Knockback) text+="KNOCKBACK, ";
    if (item.mods&Item::Freeze) text+="FREEZE, ";
    if (item.rapid) text+=std::format("RAPID FIRE +{}%, ",item.rapid);
    if (item.boost) text+=std::format("SPEED +{}%, ",item.boost);
    if (!text.empty()) text.resize(text.size()-2);
    return text.empty()?"NO SPECIAL ABILITIES.":text;
}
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
    assets.shieldEmpty=LoadFrame("shield_empty.png");
    assets.xpEmpty=LoadFrame("xp_empty.png");
    assets.hudCash=LoadFrame("hud_cash.png");
    assets.hudLevel=LoadFrame("hud_xp_lev.png");
    assets.healthBacking=LoadFrame("health_backing.png");
    assets.healthOverlay=LoadFrame("health_overlay.png");
    assets.shieldLow=LoadFrame("shield_low.png");
    assets.statsPanel=LoadFrame("character_stats.png");
    assets.itemDescription=LoadFrame("item_descript.png");
    assets.itemDescriptionSmall=LoadFrame("item_description_small.png");
    assets.inventoryTitle=LoadFrame("inventory_text.png");
    assets.itemSale=LoadFrame("item_sale.png");
    assets.invSlot=LoadFrame("weaponslot.png");
    assets.menuTemplate=LoadFrame("menu_button.png");
    assets.menuTemplateOver=LoadFrame("menu_button_over.png");
    assets.invButtonGlow=LoadFrame("button_inv_glow.png");
    assets.mapButtonGlow=LoadFrame("button_map_glow.png");
    for (int i=0;i<4;++i) assets.mapConn[i]=LoadFrame(std::format("map_con_{}.png",i+1));
    assets.mapYouAreHere=LoadFrame("youarehere.png");
    for (int i=0;i<9;++i) {
        assets.droidFrames[i]=LoadFrame(std::format("droid{:03}.png",i+1));
        assets.alienFrames[i]=LoadFrame(std::format("alien{:03}.png",i+1));
    }
    constexpr const char* types[]{"blaster","shotgun","grenade","lazer","pulsegun"};
    for (int f=0;f<5;++f) {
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
    LayoutSlots(false);
}

void Game::LayoutSlots(bool shop) {
    constexpr XY mounts[]{{96,40},{152,40},{27,129},{223,129},{27,200},{69,200},{181,200},{223,200}};
    XY weapons = shop ? shopWeaponsTopLeft : invWeaponsTopLeft;
    XY bag = shop ? shopBagTopLeft : invBagTopLeft;
    for (int i=0;i<bagStart;++i) slotPos[i]={mounts[i].x+weapons.x,mounts[i].y+weapons.y};
    for (int i=0;i<28;++i) {
        slotPos[bagStart+i]={bag.x+20.f+i%7*invCellStep,bag.y+20.f+i/7*invCellStep};
        slotPos[stockStart+i]={shopStockTopLeft.x+20.f+i%7*invCellStep,shopStockTopLeft.y+20.f+i/7*invCellStep};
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
    uiTicks=0;
    uiSpeech.clear();
    LayoutSlots(true);
    // Shop._open: randomSpeak.sound = Sounds.alienTalk; speak(0).
    PlayShopVoice(0);
}

void Game::MoveItem(int from,int to) {
    if (from<0 || to<0 || from==to || !gear[from].id) return;
    bool buy=from>=stockStart, sell=to>=stockStart;
    if ((buy || sell) && (screen!=RoboScreen::Shop || buy==sell)) return;
    auto& item=gear[from];
    auto& target=gear[to];
    auto fail=[&](std::string message) {
        notice=message;
        SetHudSpeech(notice);
    };
    auto fits=[&](int slot,Item const& it) {
        if (slot>=bagStart || !it.id) return true;
        if ((slot<4)!=it.Gun()) { fail(slot<4?"WEAPONS ONLY":"UPGRADES ONLY"); return false; }
        if (it.Required()>level) {
            fail(std::format("REQUIRES LEVEL {}",it.Required()));
            // Inventory.doNoEquip -> speak(3) (only the shop has a voice for it).
            if (screen==RoboScreen::Shop) PlayShopVoice(3);
            return false;
        }
        return true;
    };
    if (buy && target.id) { fail("CHOOSE AN EMPTY SLOT"); return; }
    if (!fits(to,item) || (!sell && !fits(from,target))) return;
    int price=item.Value()*(buy?7:1);
    if (buy && credits<price) { fail("INSUFFICIENT CASH"); PlayShopVoice(3); return; }
    if (sell) {
        credits+=price;
        auto name=ItemName(item);
        item={};
        notice=std::format("SOLD   +${}",price);
        SetHudSpeech(std::format("YOU SOLD A {} FOR ${}.",name,price));
        PlayShopVoice(2);
    } else {
        if (buy) credits-=price;
        auto name=ItemName(item);
        std::swap(item,target);
        notice=buy?std::format("PURCHASED   -${}",price):"";
        if (buy) {
            SetHudSpeech(std::format("YOU BOUGHT A {} FOR ${}.",name,price));
            PlayShopVoice(1);
        } else uiSpeech.clear();
    }
    // InventorySlot.doSwap plays the target slot placeSound: equipment slots use
    // invPlace, bag / shop slots (createSlots default) use invPickup.
    if (!sell) PlaySfx(to<bagStart ? sndInvPlace : sndInvPickup);
    SaveGame();
}

void Game::QuickEquip(int family) {
    for (int i=1;i<stockStart;++i) {
        auto& item=gear[i];
        if (item.Gun() && item.Family()==family && item.Required()<=level) { MoveItem(i,0); return; }
    }
}

void Game::UpdateInventory(bool click) {
    bool shop=screen==RoboScreen::Shop;
    bool closeKey=keyboard[GLFW_KEY_ESCAPE].Once() ||
        (!shop && (keyboard[GLFW_KEY_I].Once() || keyboard[GLFW_KEY_Q].Once()));
    if (closeKey || (click && HitButton(hudOkCenter,hudButtonSize))) {
        CloseInventoryScreen();
        return;
    }
    cursor=WorldToStage(mousePos);
    hoverSlot=-1;
    int limit=shop?slotCount:stockStart;
    for (int i=0;i<limit;++i)
        if (HitButton(slotPos[i],{41,41})) { hoverSlot=i; break; }
    if (click) {
        notice.clear();
        if (hoverSlot>=0 && gear[hoverSlot].id) {
            dragSlot=hoverSlot;
            // InventorySlot.startDrag: Sounds.invPickup.play()
            PlaySfx(sndInvPickup);
        }
    }
    if (!mousePrev && dragSlot>=0) {
        MoveItem(dragSlot,hoverSlot);
        dragSlot=-1;
    }
}

void Game::RefreshInventory() {
    // Inventory / Shop paint directly from HUD assets in DrawInventory.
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
            // Shotgun pellets follow Shotgun.as: fixed -9/-3/+3/+9 degree lanes plus 1 degree jitter.
            float offsetDeg;
            if (f==1) offsetDeg=(pellet-1.5f)*6.f+(float(Roll(0,1000))/1000.f-.5f)*2.f;
            else {
                float spread=f==2 || f==3?0.f:1.f;
                offsetDeg=spread*Roll(-1000,1000)/1000.f;
            }
            float angle=playerRotation-pi*.5f+offsetDeg*pi/180.f;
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
        // PlayerBase.doShoot: one fire clip per weapon family.
        RoboSound* fire[]{&sndShoot,&sndShotgunShoot,&sndGrenadeShoot,&sndLaserShoot,&sndPulseShoot};
        if (f>=0 && f<5) PlaySfx(*fire[f]);
    }
}

void Game::HitPlayer(float damage, XY origin) {
    playerFlash=6;
    float angle=std::atan2(origin.y-player.y,origin.x-player.x);
    if (std::abs(std::remainder(angle-playerRotation+pi*.5f,pi*2))<pi*.25f)
        damage*=std::max(0.f,1-Bonus(16)*.01f);
    float before=shield;
    shield-=damage*(episode==8?.9f:episode==9?.8f:1.f)/Capacity();
    // PlayerBase.handleHit: low / critical shield warnings, throttled to one per second.
    if (gameTicks-shieldsLastWarnTick>1000) {
        if (shield<.2f && before>.2f) { shieldsLastWarnTick=gameTicks; PlaySfx(sndShieldsCritical); }
        else if (shield<.5f && before>.5f) { shieldsLastWarnTick=gameTicks; PlaySfx(sndShieldsLow); }
    }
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
    return true;
}

void Game::DropLoot(XY pos,int rank,bool crate) {
    // FloorProp.hasBeenHit: 10% roll, once per level (hasHadTrap), canCreateTrap(),
    // only when the player is more than 120px away and no RespawnPoint is nearby.
    if (crate && Roll(1,10)==1 && !hasHadTrap && CanCreateTrap()) {
        auto& room=*FindRoom(roomX,roomY);
        if (!std::ranges::any_of(room.objects,[](auto& o){return o.type==28;})) {
            if (std::hypot(player.x-pos.x,player.y-pos.y)>120) {
                traps.push_back(pos);
                AddPickupText("TRAP!",{255,72,62,255},{pos.x-5,pos.y-32});
                hasHadTrap=true;
                enraged=true;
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
    bool tutorial=false;
    if (dropCount<7) {
        if (++dropCount<7) return;
        item={1};
        tutorial=true;
    } else if (rank==2) {
        item=GenerateItem(false);
    } else if (roll(std::min(.1f,.2f*(1-shield)))) item={-1};
    else if (roll(.2f)) item={0,Roll(20+10*episode,60+40*episode)};
    else if (rank>0 && roll(.05f)) item=GenerateItem(false);
    else if (rank>0 && roll(.05f)) item=GenerateItem(false,false,true);
    else return;
    // PickupBase.maybeCreatePickup + GameLevel.pickupValid: only one weapon pickup
    // and one item pickup may be generated per level.
    if (item.id>0) {
        if (item.Gun()?hadWeaponPickup:hadItemPickup) return;
        if (!roomLoot.emplace(roomX,roomY,item.Gun()?0:1).second) return;
        if (item.Gun()) hadWeaponPickup=true;
        else hadItemPickup=true;
        // A weapon found inside a crate shows the gold "HIDDEN ITEM!" PickupText.
        if (crate && item.Gun()) AddPickupText("HIDDEN ITEM!",{255,207,55,255},{pos.x-5,pos.y-32});
    }
    Drop drop{roomX,roomY,FreePosition(pos,14),item};
    drop.tutorial=tutorial;
    drops.push_back(drop);
}

bool Game::CollectLoot() {
    return std::erase_if(drops,[&](auto& drop){
        if (drop.x!=roomX || drop.y!=roomY || std::hypot(player.x-drop.pos.x,player.y-drop.pos.y)>=30) return false;
        auto& it=drop.item;
        if (it.id>0) {
            if (!AddToBag(it)) return false;
            // PickupWeapon / PickupItem collect sounds.
            PlaySfx(it.Gun()?sndPickupWeapon:sndPickupItem);
            // PickupWeapon.pickup: the first tutorial weapon (created with pickMeUp)
            // opens the Inventory screen automatically; normal pickups do not.
            if (drop.tutorial) pendingTutorialInventory=true;
            return true;
        }
        if (!it.id) {
            credits+=it.attribute*(100+Bonus(18))/100;
            PlaySfx(sndPickup); // CashBase
        } else {
            shield=std::min(1.f,shield+.05f);
            PlaySfx(sndShieldPickup); // ShieldPickup
        }
        return true;
    })!=0;
}
