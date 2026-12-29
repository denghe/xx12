#include "game.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr xx::RGBA8 kCyan{0,253,253,255};
constexpr xx::RGBA8 kOrange{255,165,0,255};
constexpr xx::RGBA8 kHudGold{255,207,55,255};
constexpr xx::RGBA8 kShadow{0,0,0,255};
constexpr xx::RGBA8 kRed{255,64,64,255};
constexpr RoboLine kInventoryHelp{
    "CLICK THE INV BUTTON (BOTTOM RIGHT) OR\nPRESS THE 'I' KEY TO ACCESS YOUR INVENTORY.",
    "点击右下角的「背包」按钮，\n或按 I 键打开背包。"
};
constexpr RoboLine kMapHelp{
    "CLICK THE MAP BUTTON (BOTTOM RIGHT) OR PRESS\nTHE 'M' KEY TO ACCESS THE MAP DISPLAY.",
    "点击右下角的「地图」按钮，\n或按 M 键打开地图。"
};
constexpr RoboLine kShopHelp{
    "REMEMBER YOU CAN TELEPORT BACK TO THE SHOP\nFROM ANY ROOM BY CLICKING ON THE SHOP ICON\nON THE MAP DISPLAY.",
    "消灭当前房间的所有敌人后，\n点击地图上的商店图标即可传送回商店。"
};
constexpr RoboLine kInventoryTutorial{
    "CLICK AND DRAG A WEAPON OR UPGRADE TO THE APPROPRIATE\nSLOTS ON THE LEFT.\nSELL UNWANTED WEAPON AND UPGRADE ITEMS IN THE SHOP.",
    "将武器或模块拖到左侧对应的槽位即可装备。\n不需要的装备可以卖给商店。"
};
constexpr RoboLine kMapTutorial{
    "THE YELLOW PLAYER ICON IS YOUR CURRENT LOCATION. RED ROOMS WITH\nSTARS ARE MISSION OBJECTIVE ROOMS. CLICK ON ANY ROOM WITH A\nTELEPORT ICON OR THE SHOP ICON TO MOVE TO THAT ROOM.",
    "黄色图标代表你，红星代表任务目标。\n消灭当前房间的所有敌人后，\n点击传送点或商店图标即可传送。"
};
constexpr RoboLine kShopTutorial{
    "WELCOME TO MY SHOP PITIFUL HUMAN.\n       (DRAG AN ITEM TO YOUR INVENTORY TO BUY,\n       OR TO THE SHOP TO SELL.)",
    "欢迎光临，可怜的人类。\n把商品拖进背包就能买下，\n把装备拖到货架上就能卖掉。"
};
constexpr int kShopStockSlots=21;

// GameObjectFilterTextType: 5x speed added to the 1/3 text-speed factor (1.6667 chars/tick), 40 tick start delay.
int TypedChars(int ticks, size_t length) {
    if (ticks <= 40) return 0;
    int shown=int((ticks-40+2)/1.6667f);
    return std::clamp(shown, 0, int(length));
}

// GameObjects on a HUDDisplay slide in from y-700 over 15 ticks with sqrt easing.
float SlideOffset(int ticks) {
    float p=std::clamp(ticks/15.f,0.f,1.f);
    return -700.f*(1.f-std::sqrt(p));
}

void ChromeText(Game& g, std::string_view text, XY p, float size, xx::RGBA8 color, XY anchor={0.f,0.f}) {
    if (!g.assets.fontChrome || g.scale <= 0.f || text.empty()) return;
    g.hudLabel.SetEx(g.assets.fontChrome, text, g.StageToWorld(p), size*g.scale, color, anchor);
    g.hudLabel.DrawCached();
}

void TitleText(Game& g, std::string_view text, XY p, float size, xx::RGBA8 color, XY anchor, float shadow=1.4f) {
    if (!g.assets.fontTitle || g.scale <= 0.f) return;
    g.hudShadow.SetEx(g.assets.fontTitle, text, g.StageToWorld({p.x+shadow,p.y+shadow}), size*g.scale, kShadow, anchor);
    g.hudShadow.DrawCached();
    g.hudLabel.SetEx(g.assets.fontTitle, text, g.StageToWorld(p), size*g.scale, color, anchor);
    g.hudLabel.DrawCached();
}

// HUDDisplay shopkeeper panel: shop_character.png with a talking droid/alien portrait and typewriter text.
// centerY is the panel centre (83 for Map/Inventory/Shop); portraitY is the Robot centre.
void DrawShopkeeper(Game& g, bool alien, std::string_view speech, float centerY, float portraitY) {
    if (g.assets.commWindow.tex) g.DrawFrameStage(g.assets.commWindow,{400.f,centerY},{.5f,.5f});
    int shown=TypedChars(g.uiTicks, speech.size());
    bool typing=shown<int(speech.size());
    auto& frames=alien?g.assets.alienFrames:g.assets.droidFrames;
    int frame=typing?(g.uiTicks/5)%int(frames.size()):0;
    auto& portrait=frames[frame];
    if (portrait.tex) g.DrawFrameStage(portrait,{156.f,portraitY},{.5f,.5f});
    if (shown>0 && g.assets.fontChrome) {
        auto text=TypedPrefix(speech,shown);
        // Measured against the original: left edge x=251, first glyph row y=44 for centerY=83.
        float y=centerY-42.f;
        g.hudShadow.SetEx(g.assets.fontChrome,text,g.StageToWorld({252.1f,y+1.1f}),18.f*g.scale,kShadow,{0,0},22.5f*g.scale);
        g.hudShadow.DrawCached();
        g.hudLabel.SetEx(g.assets.fontChrome,text,g.StageToWorld({251.f,y}),18.f*g.scale,kCyan,{0,0},22.5f*g.scale);
        g.hudLabel.DrawCached();
    }
}

// ok.png SimpleButton: upState/overState are unscaled and centred at the measured (400.5, 568.5).
void DrawOkAt(Game& g, XY center, float offsetY=0.f) {
    XY c{center.x, center.y+offsetY};
    bool over=g.HitButton(center, Game::hudButtonSize);
    bool down=over && g.mouse[GLFW_MOUSE_BUTTON_LEFT];
    float s=down?.90f:1.f;
    if (over && g.assets.okButton.tex) {
        auto previous=g.blend;
        g.BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
        g.DrawFrameStage(g.assets.okButton,c,{.5f,.5f},{s, s},{90,90,90,255});
        g.BlendFunc(previous);
    }
    if (g.assets.okButton.tex) g.DrawFrameStage(g.assets.okButton,c,{.5f,.5f},{s,s});
    if (g.assets.fontChrome) {
        float size=(g.chinese?22.f:26.f)*g.scale;
        float y=g.chinese?c.y:c.y+2.2f;
        g.hudShadow.SetEx(g.assets.fontChrome,Tr("OK", "确定"),g.StageToWorld({c.x+3.f+1.2f,y+1.2f}),size,kShadow,{.5f,.5f});
        g.hudShadow.DrawCached();
        g.hudLabel.SetEx(g.assets.fontChrome,Tr("OK", "确定"),g.StageToWorld({c.x+3.f,y}),size,kCyan,{.5f,.5f});
        g.hudLabel.DrawCached();
    }
}

struct GridText { float left, top, colW, rowH; };
// DynamicTextArea.fillWithText: rowTop = topPad + textHeight/2 + (contentHeight-textHeight)/rows*row,
// column left = leftPad + contentWidth/cols*col.  SFChrome 16px text uses a 30px line box in the original.
GridText MakeGrid(float panelLeft, float panelTop, int w, int h, int cols, int rows,
                  float padLeft=24.f, float padTop=8.f, float padRight=24.f, float padBottom=0.f) {
    float contentW=w-padLeft-padRight, contentH=h-padTop-padBottom;
    constexpr float textHeight=30.f;
    return {panelLeft+padLeft, panelTop+padTop+textHeight*.5f, contentW/cols, (contentH-textHeight)/rows};
}

void GridRow(Game& g, GridText const& gl, int row, int col, std::string_view text, xx::RGBA8 color=kCyan, float size=16.f) {
    if (text.empty()) return;
    ChromeText(g,text,{gl.left+gl.colW*col,gl.top+gl.rowH*row},size,color);
}

void DrawStatsText(Game& g, float dy) {
    auto gl=MakeGrid(Game::invStatsTopLeft.x,Game::invStatsTopLeft.y-2.f+dy,253,152,2,6,24,8,24,-2.f);
    GridRow(g,gl,0,0,Tr("NAME:", "名字"));
    GridRow(g,gl,0,1,g.ProfileLabel(g.saveSlot,g.saveName));
    GridRow(g,gl,2,0,Tr("EXP LEVEL:", "等级"));
    GridRow(g,gl,2,1,std::format("{}",g.level));
    GridRow(g,gl,3,0,Tr("MAX SHIELDS:", "护盾上限"));
    GridRow(g,gl,3,1,std::format("{:.0f}",g.Capacity()));
    GridRow(g,gl,4,0,Tr("DAMAGE:", "伤害倍率"));
    float damage=1.f+.05f*(g.level-1);
    std::string damageText=std::format("{:.2f}",std::floor(damage*100.f)/100.f);
    if (damageText.size()>3 && damageText.ends_with("00")) damageText.resize(damageText.size()-2);
    else if (damageText.ends_with('0')) damageText.pop_back();
    GridRow(g,gl,4,1,damageText+"x");
    GridRow(g,gl,5,0,Tr("TOTAL KILLS:", "累计击杀"));
    GridRow(g,gl,5,1,std::format("{}",g.totalKills));
}

void DrawItemInfo(Game& g, bool shop, float dy) {
    int idx=g.dragSlot>=0?g.dragSlot:g.hoverSlot;
    if (idx<0 || !g.gear[idx].id) return;
    auto& it=g.gear[idx];
    float left=shop?Game::shopDescriptTopLeft.x:Game::invDescriptTopLeft.x;
    float top=(shop?Game::shopDescriptTopLeft.y:Game::invDescriptTopLeft.y)+dy;
    int w=shop?253:294, h=shop?152:197;
    // Inventory.getDescriptionContainer: fillWithText(descriptionContainer, 2, 7, 16, 24, 8, 24, small?4:0)
    auto gl=MakeGrid(left,top,w,h,2,7,24,8,24,shop?4.f:0.f);
    bool gun=it.Gun();
    bool locked=it.Required()>g.level;
    struct UpgradeInfo { RoboLine line1, line2, units; };
    static constexpr UpgradeInfo upgrades[]{
        {{"EXTRA PROTECTION FOR THE FRONT","减少机甲正面受到的伤害。"},{"OF YOUR ROBOT ONLY.",""},{"EXTRA SHIELD: ","正面减伤"}},
        {{"BOOSTS YOUR SHIELDS AFTER YOU CLEAR","消灭房间内的所有敌人后，"},{"EACH ROOM. REUSABLE.","自动恢复一定量的护盾。"},{"BOOST:","恢复量"}},
        {{"INCREASES THE SIZE OF ENEMY CASH","增加敌人掉落的现金。"},{"DROPS.",""},{"EXTRA CASH: ","现金加成"}},
        {{"DETONATES IF YOUR HEALTH IS LOW,","护盾低于 10% 时引爆，"},{"DESTROYING NEARBY ENEMIES.","对附近敌人造成伤害。"},{"DAMAGE:","爆炸伤害"}},
        {{"INCREASES YOUR CHANCE OF FINDING","提高找到稀有武器的概率。"},{"RARE WEAPONS.",""},{"BONUS: ","概率加成"}},
        {{"GIVES A BOOST WHEN YOUR SHIELDS","护盾低于 25% 时自动"},{"ARE LOW. ONE USE ONLY.","恢复护盾，仅可使用一次。"},{"SHIELD BOOST:","恢复量"}}
    };
    bool buy=shop && idx>=Game::stockStart;
    int value=it.Value()*(buy?7:1);
    if (gun) {
        static constexpr int gunDamage[]={0,1,2,3,2,3,5,10,20,30,35,45,55,10,15,20};
        static constexpr int gunInterval[]={0,20,17,14,50,60,70,60,70,80,80,80,80,20,20,20};
        // WeaponBase.getText: WEAPON, properties line1, properties line2, DAMAGE, RATE OF FIRE, VALUE, REQUIRED LEVEL
        GridRow(g,gl,0,0,Tr("WEAPON:", "武器"),kOrange); GridRow(g,gl,0,1,it.Name(),kOrange);
        std::string flavor, bonuses;
        auto add=[&](std::string& line, std::string_view part) {
            if (!line.empty()) line+=Tr(", ", "  ");
            line+=part;
        };
        if (it.mods&Item::Pierce) add(flavor,Tr("PIERCING","穿透"));
        if (it.mods&Item::Knockback) add(flavor,Tr("KNOCKBACK","击退"));
        if (it.mods&Item::Freeze) add(flavor,Tr("FREEZE","冰冻"));
        auto& row=(g.chinese && !flavor.empty())?bonuses:flavor;
        if (it.rapid) add(row,TrFmt("RAPID FIRE +{}%","射击间隔 -{}%",it.rapid));
        if (it.boost) add(row,TrFmt("SPEED +{}%","弹速 +{}%",it.boost));
        if (flavor.empty()) flavor=Tr("NO SPECIAL ABILITIES.","无特殊效果");
        GridRow(g,gl,1,0,flavor,kOrange);
        GridRow(g,gl,2,0,bonuses,kOrange);
        GridRow(g,gl,3,0,Tr("DAMAGE:", "伤害"));
        GridRow(g,gl,3,1,std::format("{}{}",gunDamage[it.id],g.chinese && it.Family()==1?" × 4":""));
        GridRow(g,gl,4,0,Tr("RATE OF FIRE:", "射速"));
        int interval=std::max(1,it.Interval()>0?it.Interval():gunInterval[it.id]);
        std::string rofText=std::format("{:.2f}",std::floor(100.f/interval*100.f)/100.f);
        while (rofText.find('.')!=std::string::npos && rofText.back()=='0') rofText.pop_back();
        if (rofText.ends_with('.')) rofText.pop_back();
        GridRow(g,gl,4,1,rofText+Tr(" PER SECOND", " 发/秒"));
        GridRow(g,gl,5,0,Tr("VALUE:", buy?"买入价":"卖出价"),kOrange);
        GridRow(g,gl,5,1,std::format("${}",value),kOrange);
        if (!shop) {
            GridRow(g,gl,6,0,Tr("REQUIRED LEVEL", "所需等级"),locked?kRed:kCyan);
            GridRow(g,gl,6,1,std::format("{}",it.Required()),locked?kRed:kCyan);
        }
    } else {
        auto& u=upgrades[std::clamp(it.id-16,0,5)];
        GridRow(g,gl,0,0,Tr("ITEM:", "模块"),kOrange); GridRow(g,gl,0,1,it.Name(),kOrange);
        GridRow(g,gl,2,0,u.line1.Get());
        GridRow(g,gl,3,0,u.line2.Get());
        // The charger restores shield points, unlike the percentage-based sensors.
        bool percent=it.id!=19 && it.id!=21 && (!g.chinese || it.id!=17);
        std::string attrText=std::format("{}{}",it.attribute,percent?"%":"");
        GridRow(g,gl,5,0,Tr("VALUE:", buy?"买入价":"卖出价"),kOrange);
        GridRow(g,gl,5,1,std::format("${}",value),kOrange);
        GridRow(g,gl,6,0,u.units.Get());
        GridRow(g,gl,6,1,attrText);
    }
}

void DrawInventoryScreen(Game& g, float dy) {
    bool shop=g.screen==RoboScreen::Shop;
    if (g.assets.inventory.tex) g.DrawFrameStage(g.assets.inventory,{Game::invPanelCenter.x,Game::invPanelCenter.y+dy},{.5f,.5f});
    XY stats=shop?Game::shopDescriptTopLeft:Game::invStatsTopLeft;
    XY weapons=shop?Game::shopWeaponsTopLeft:Game::invWeaponsTopLeft;
    if (!shop) {
        if (g.assets.statsPanel.tex)
            g.DrawFrameStage(g.assets.statsPanel,{stats.x+126.5f,stats.y+dy+76.f},{.5f,.5f});
        DrawStatsText(g,dy);
        XY d=Game::invDescriptTopLeft;
        if (g.assets.itemDescription.tex)
            g.DrawFrameStage(g.assets.itemDescription,{d.x+147.f,d.y+dy+98.5f},{.5f,.5f});
        XY t=Game::invTitleTopLeft;
        if (g.assets.inventoryTitle.tex)
            g.DrawFrameStage(g.assets.inventoryTitle,{t.x+145.5f,t.y+dy+5.f},{.5f,.5f});
    } else {
        if (g.assets.itemDescriptionSmall.tex)
            g.DrawFrameStage(g.assets.itemDescriptionSmall,{stats.x+126.5f,stats.y+dy+76.f},{.5f,.5f});
        XY s=Game::shopSaleTopLeft;
        if (g.assets.itemSale.tex)
            g.DrawFrameStage(g.assets.itemSale,{s.x+145.5f,s.y+dy+5.f},{.5f,.5f});
        XY t=Game::shopTitleTopLeft;
        if (g.assets.inventoryTitle.tex)
            g.DrawFrameStage(g.assets.inventoryTitle,{t.x+145.5f,t.y+dy+5.f},{.5f,.5f});
    }
    if (g.assets.chassis.tex) g.DrawFrameStage(g.assets.chassis,{weapons.x+125.5f,weapons.y+dy+114.5f},{.5f,.5f});
    DrawItemInfo(g,shop,dy);
    int limit=shop?Game::slotCount:Game::stockStart;
    for (int i=0;i<limit;++i) {
        XY c=g.slotPos[i];
        if (g.assets.invSlot.tex) g.DrawFrameStage(g.assets.invSlot,{c.x-20.f,c.y-20.f+dy},{0,0});
    }
    for (int i=0;i<limit;++i) {
        XY c=g.slotPos[i];
        auto& it=g.gear[i];
        if (it.id && i!=g.dragSlot && it.id<int(g.assets.icons.size()) && g.assets.icons[it.id].tex)
            g.DrawFrameStage(g.assets.icons[it.id],{c.x,c.y+dy},{.5f,.5f});
    }
    if (g.dragSlot>=0 && g.gear[g.dragSlot].id && g.gear[g.dragSlot].id<int(g.assets.icons.size()))
        g.DrawFrameStage(g.assets.icons[g.gear[g.dragSlot].id],g.cursor,{.5f,.5f});
}

bool MapCanTeleport(Game const& g) {
    if (!g.roomCleared || g.mapTeleportCell>=0) return false;
    for (auto& p : g.pickups)
        if (p.kind==RoboPickup::Kind::Key) return false;
    return true;
}

void DrawMapGrid(Game& g, float dy) {
    if (g.assets.inventory.tex) g.DrawFrameStage(g.assets.inventory,{Game::invPanelCenter.x,Game::invPanelCenter.y+dy},{.5f,.5f});
    auto has=[&](int x,int y){ return g.FindRoom(x,y)!=nullptr; };
    auto vis=[&](int x,int y){ return g.visited.contains({x,y}); };
    // Tiles first: rooms are painted at cell (x*39, y*29) on the map bitmap.
    for (auto& cell : g.mapCells) {
        auto& bg=cell.visited?g.assets.mapRoom:g.assets.mapHidden;
        if (bg.tex) g.DrawFrameStage(bg,{cell.leftTop.x,cell.leftTop.y+dy},{0,0});
    }
    // Connectors: only when either side is explored; the active row/column uses the bright variant.
    for (auto& cell : g.mapCells) {
        if (has(cell.x,cell.y-1) && (vis(cell.x,cell.y-1)||vis(cell.x,cell.y))) {
            bool active=cell.x==g.roomX && (cell.y==g.roomY || cell.y-1==g.roomY);
            auto& f=g.assets.mapConn[active?2:0];
            if (f.tex) g.DrawFrameStage(f,{cell.leftTop.x+17.f,cell.leftTop.y+dy-3.f},{0,0});
        }
        if (has(cell.x-1,cell.y) && (vis(cell.x-1,cell.y)||vis(cell.x,cell.y))) {
            bool active=cell.y==g.roomY && (cell.x==g.roomX || cell.x-1==g.roomX);
            auto& f=g.assets.mapConn[active?3:1];
            if (f.tex) g.DrawFrameStage(f,{cell.leftTop.x-3.f,cell.leftTop.y+dy+12.f},{0,0});
        }
    }
    // Objective markers (map_uncomplete for Finish/PartialFinish, map_complete afterwards).
    for (auto& cell : g.mapCells) {
        if (cell.goal && g.assets.mapGoal.tex) g.DrawFrameStage(g.assets.mapGoal,{cell.leftTop.x,cell.leftTop.y+dy},{0,0});
        if (cell.complete && g.assets.mapComplete.tex) g.DrawFrameStage(g.assets.mapComplete,{cell.leftTop.x,cell.leftTop.y+dy},{0,0});
    }
    // SpawnPoints teleport buttons: the Start room uses map_teleporter_base (full cell),
    // every other cleared room uses the centred 23x23 map_teleporter icon.
    bool active=MapCanTeleport(g);
    for (auto& cell : g.mapCells) {
        if (!cell.portal) continue;
        bool start=cell.shopPortal;
        if (start) {
            if (g.assets.mapShop.tex)
                g.DrawFrameStage(g.assets.mapShop,{cell.leftTop.x,cell.leftTop.y+dy},{0,0},{1,1},
                    {255,255,255,active?uint8_t(255):uint8_t(128)});
        } else if (g.assets.mapPortal.tex) {
            XY p{cell.leftTop.x+8.f,cell.leftTop.y+dy+2.f};
            bool over=active && g.HitButton(cell.pos,{36,28});
            if (over) {
                auto previous=g.blend;
                g.BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
                g.DrawFrameStage(g.assets.mapPortal,p,{0,0},{1,1},{96,96,96,255});
                g.BlendFunc(previous);
            }
            g.DrawFrameStage(g.assets.mapPortal,p,{0,0},{1,1},
                {255,255,255,active?uint8_t(255):uint8_t(128)});
        }
    }
}

void DrawMapTokens(Game& g, float dy) {
    Game::MapCell const* here=nullptr;
    Game::MapCell const* dest=nullptr;
    for (auto& cell : g.mapCells) {
        if (cell.here) here=&cell;
        if (int(&cell-g.mapCells.data())==g.mapTeleportCell) dest=&cell;
    }
    if (!here) return;
    XY token{here->pos.x,here->pos.y-1.f+dy};
    if (dest && g.mapTeleportCell>=0) {
        float t=std::clamp(g.mapTeleportProgress/60.f,0.f,1.f);
        token.x=here->pos.x+(dest->pos.x-here->pos.x)*t;
        token.y=here->pos.y-1.f+dy+(dest->pos.y-here->pos.y)*t;
    }
    if (g.assets.mapHere.tex) g.DrawFrameStage(g.assets.mapHere,token,{.5f,.5f});
    if (g.assets.mapYouAreHere.tex) g.DrawFrameStage(g.assets.mapYouAreHere,{token.x+18.5f,token.y-13.5f},{0.f,1.f});
}

void DrawPauseScreen(Game& g, float dy) {
    TitleText(g,Tr("GAME PAUSED", "游戏暂停"),{402.f,240.f+dy},40.f,kOrange,{.5f,.5f});
    auto button=[&](std::string_view label, XY center, XY textPos) {
        XY c{center.x,center.y+dy};
        bool over=g.HitButton(center,Game::pauseButtonSize);
        auto& frame=over?g.assets.menuTemplateOver:g.assets.menuTemplate;
        if (frame.tex) g.DrawFrameStage(frame,c,{.5f,.5f},{.95f,.95f});
        TitleText(g,label,{textPos.x,textPos.y+dy},g.chinese?22.f:26.f,kOrange,{0.f,.5f});
    };
    button(Tr("MAIN MENU", "保存退出"),Game::pauseQuitCenter,{341.f,Game::pauseQuitCenter.y-1.f});
    button(Tr("CONTINUE", "继续游戏"),Game::pauseContinueCenter,{341.f,Game::pauseContinueCenter.y-1.f});
}

void DrawHelpScreen(Game& g, float dy) {
    DrawShopkeeper(g,false,g.uiSpeech,246.f+dy,246.f-1.f+dy);
    DrawOkAt(g,Game::helpOkCenter,dy);
}

void DrawHudBackdropScreen(Game& g, float dy) {
    int ticks=g.screen==RoboScreen::LevelUp?g.levelUpTicks:g.uiTicks;
    float alpha=std::clamp(ticks/15.f,0.f,1.f)*.4f;
    g.DrawRectStage({400.f,300.f},{800.f,600.f},{0,0,0,uint8_t(std::lround(alpha*255.f))});
    (void)dy;
}
} // namespace

void Game::SetHudSpeech(std::string text) {
    uiSpeech=std::move(text);
    uiTicks=0;
}

// PlayerBase.updateEnemyHealthBar: the health bar only appears while the mouse hovers an
// enemy inside its collision radius, on TextLayer just above the HUD bars.
void Game::DrawEnemyHealthBar() {
    if (screen!=RoboScreen::Game) return;
    RoboEnemy* best=nullptr;
    float bestDist=1e9f;
    for (auto& e : enemies) {
        float d=std::hypot(cursor.x-e.pos.x,cursor.y-e.pos.y);
        if (d<e.radius && d<bestDist) { bestDist=d; best=&e; }
    }
    if (!best || !best->maxHp) return;
    float size=0.f;
    int type=std::clamp(best->originalType,0,int(assets.bodies.size())-1);
    if (!assets.bodies[type].empty()) {
        XY s=assets.bodies[type][0].Size();
        size=std::max(s.x,s.y)*best->spriteScale;
    }
    float cy=best->pos.y-size*.5f;
    if (assets.healthBacking.tex) DrawFrameStage(assets.healthBacking,{best->pos.x,cy},{.5f,.5f});
    float f=std::clamp(best->hp/best->maxHp,0.f,1.f);
    if (assets.healthOverlay.tex && f>0.001f) {
        float fullW=float(assets.healthOverlay.uvRect.w);
        xx::Frame cropped=assets.healthOverlay;
        int w=std::max(1,int(std::lround(fullW*f)));
        cropped.uvRect.w=uint16_t(w);
        // Anchor the cropped bar on the same left edge as the full 32px bitmap.
        DrawFrameStage(cropped,{best->pos.x-fullW*.5f+w*.5f,cy},{.5f,.5f});
    }
}

void Game::EnterHudScreen(RoboScreen target) {
    if (screen==target) return;
    if (target==RoboScreen::Inventory && CollectLoot()) SaveGame();
    if (target==RoboScreen::Inventory) pendingTutorialInventory=false;
    if (target==RoboScreen::Map) LayoutMap();
    if (target==RoboScreen::Inventory || target==RoboScreen::Shop) LayoutSlots(target==RoboScreen::Shop);
    if (target==RoboScreen::Inventory) {
        // Inventory._open: Robot audio is enabled only on the very first inventory open
        // (inventoryOpenedCount <= 1); it loops textPrint at 20% channel volume while typing.
        ++inventoryOpenedCount;
        StopVoice(inventoryTextVoice, "textPrintRobot");
        if (inventoryOpenedCount<=1) {
            inventoryTextVoice = PlaySfx(sndTextPrintLoop);
            inventoryTextTicks = 0;
        }
    }
    screen=target;
    uiTicks=0;
    uiSpeech.clear();
    dragSlot=hoverSlot=-1;
    notice.clear();
}

void Game::CloseInventoryScreen() {
    dragSlot=hoverSlot=-1;
    StopVoice(inventoryTextVoice, "textPrintRobot");
    if (std::none_of(gear.begin(),gear.begin()+4,[](auto& it){return it.Gun();})) {
        if (credits<500 && std::none_of(gear.begin()+bagStart,gear.begin()+stockStart,[](auto& it){return it.Gun();})) {
            credits=0;
            gear[0]=gear[1]=Item{1};
            notice=Tr("BACKUP WEAPONS GRANTED", "已配发备用武器");
            SaveGame();
        } else notice=Tr("NO WEAPON EQUIPPED", "尚未装备武器");
        noticeTicks=200;
    }
    uiSpeech.clear();
    dragSlot=hoverSlot=-1;
    screen=RoboScreen::Game;
}

void Game::TriggerHelp() {
    if (!started || campaignTest || verifyRooms || autoplayCheat || headless) return;
    ++roomsExplored;
    bool hasGuns=false;
    for (int i=0;i<stockStart;++i) if (gear[i].Gun()) { hasGuns=true; break; }
    if (!inventoryHelp && roomsExplored>10 && hasGuns) {
        inventoryHelp=true;
        SetHudSpeech(std::string(kInventoryHelp.Get()));
        screen=RoboScreen::GameHelp;
    } else if (!mapHelp && roomsExplored>5) {
        mapHelp=true;
        SetHudSpeech(std::string(kMapHelp.Get()));
        screen=RoboScreen::GameHelp;
    } else if (!shopHelp && credits>500) {
        shopHelp=true;
        SetHudSpeech(std::string(kShopHelp.Get()));
        screen=RoboScreen::GameHelp;
    }
}

void Game::DrawHudBackdrop() {
    if (screen!=RoboScreen::Map && screen!=RoboScreen::Inventory && screen!=RoboScreen::Shop &&
        screen!=RoboScreen::Paused && screen!=RoboScreen::GameHelp && screen!=RoboScreen::LevelUp) return;
    DrawHudBackdropScreen(*this,0.f);
}

void Game::DrawHudBars() {
    // PlayerBase constructor: ShieldBar(94,0), XPBar(561,0), hud_cash(0,0), hud_xp_lev(800,0 anchor 1,0).
    // BarBase.setFull crops the "full" bitmap from the left instead of scaling it.
    auto bar=[&](xx::Frame& empty, xx::Frame& full, XY topLeft, float fraction) {
        if (empty.tex) DrawFrameStage(empty,topLeft,{0.f,0.f});
        float f=std::clamp(fraction,0.f,1.f);
        if (full.tex && f>0.001f) {
            xx::Frame cropped=full;
            cropped.uvRect.w=uint16_t(std::lround(full.uvRect.w*f));
            if (cropped.uvRect.w>0) DrawFrameStage(cropped,topLeft,{0.f,0.f});
        }
    };
    bar(assets.shieldEmpty,assets.shield,{94.f,0.f},shield);
    bar(assets.xpEmpty,assets.xp,{561.f,0.f},experience/float(std::max(1,XPForLevel())));
    if (assets.hudCash.tex) DrawFrameStage(assets.hudCash,{0.f,0.f},{0.f,0.f});
    if (assets.hudLevel.tex) DrawFrameStage(assets.hudLevel,{800.f,0.f},{1.f,0.f});
    // cashText / levelText: Pixelation-34 size 7 gold (0xFFCF37) at stage (39,2) and (785,2).
    // Flash's TextField adds a 2px left inset and centers the 10px text box on basey; the
    // 28px BMFont has a 1px glyph inset and a 5px top bearing at size 7.  Placing the layout
    // origin at (40.75, 0.75) therefore puts the visible 5px glyphs at x=41, y=2..6, exactly
    // matching the CASH:$ artwork and the original SWF's vertical alignment.  No drop shadow.
    if (auto font = assets.fontPixelation ? assets.fontPixelation : assets.fontChrome) {
        hudLabel.SetEx(font,std::format("{}",credits),StageToWorld({40.75f,0.75f}),7.f*scale,kHudGold,{0.f,0.f});
        hudLabel.DrawCached();
        auto levelString=std::format("{:02}",level);
        hudLabel.SetEx(font,levelString,StageToWorld({786.75f,0.75f}),7.f*scale,kHudGold,{0.f,0.f});
        hudLabel.DrawCached();
    }
    // PlayerBase.hudKeys: IconCollection(key_1_embed, "TextLayer", 800-4, 20, 5, 8, rightAlign).
    if (assets.keyIcon.tex && keys>0) {
        float w=float(assets.keyIcon.uvRect.w), gap=2.f;
        int shown=std::min(5,keys);
        float total=shown*w+(shown-1)*gap;
        float firstX=796.f-total+w*.5f;
        for (int i=0;i<shown;++i)
            DrawFrameStage(assets.keyIcon,{firstX+i*(w+gap),20.f},{.5f,.5f});
        if (keys>5 && assets.fontChrome) {
            hudLabel.SetEx(assets.fontChrome,std::format("x {}",keys),StageToWorld({firstX-w*.5f,20.f}),10.f*scale,kCyan,{0.f,.5f});
            hudLabel.DrawCached();
        }
    }
}

void Game::DrawHudButtons() {
    // MainScene._update: the INV button pulses while the inventory hint is unread,
    // otherwise MAP pulses while the map hint is unread.  MENU never glows.
    bool invGlow=false, mapGlow=false;
    if (gameTicks%100>50) {
        if (!inventoryHelp) invGlow=true;
        else if (!mapHelp) mapGlow=true;
    }
    if (mapGlow && assets.mapButtonGlow.tex)
        DrawFrameStage(assets.mapButtonGlow,{665.f-3.f,589.f-3.f},{0,0});
    if (invGlow && assets.invButtonGlow.tex)
        DrawFrameStage(assets.invButtonGlow,{711.f-3.f,589.f-3.f},{0,0});
    DrawFrameStage(assets.mapButton,{665.f,589.f},{0,0});
    DrawFrameStage(assets.invButton,{711.f,589.f},{0,0});
    DrawFrameStage(assets.menuButton,{757.f,589.f},{0,0});
}

void Game::DrawHudScreen() {
    float dy=SlideOffset(uiTicks);
    switch (screen) {
    case RoboScreen::Inventory:
        DrawInventoryScreen(*this,dy);
        DrawShopkeeper(*this,false,uiSpeech.empty()?kInventoryTutorial.Get():uiSpeech,83.f+dy,80.5f+dy);
        DrawOkAt(*this,hudOkCenter,dy);
        break;
    case RoboScreen::Shop:
        DrawInventoryScreen(*this,dy);
        DrawShopkeeper(*this,true,uiSpeech.empty()?kShopTutorial.Get():uiSpeech,83.f+dy,80.5f+dy);
        DrawOkAt(*this,hudOkCenter,dy);
        break;
    case RoboScreen::Map:
        DrawMapGrid(*this,dy);
        DrawShopkeeper(*this,false,uiSpeech.empty()?kMapTutorial.Get():uiSpeech,83.f+dy,80.5f+dy);
        DrawOkAt(*this,hudOkCenter,dy);
        DrawMapTokens(*this,dy);
        break;
    case RoboScreen::Paused:
        DrawPauseScreen(*this,dy);
        break;
    case RoboScreen::GameHelp:
        DrawHelpScreen(*this,dy);
        break;
    default:
        break;
    }
}