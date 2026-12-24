// Storm the House 3 (stickmantd3.swf) -- C++23 rewrite for the xx12 engine.
// Layout, numbers, timelines and assets are extracted from the original SWF
// (see tools/export and tools/build_assets.py).
#pragma once

#include "xx_gamebase.h"
#include "xx_bmtext.h"
#include "data_assets.h"
#include "data_font.h"

#include <array>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace st {

using xx::BMText;
using xx::Frame;
using xx::GameBase;
using xx::RGBA8;
using xx::Shared;
using xx::Texture;
using xx::XY;

struct Tex {
    Shared<Texture> t;
    int w{ 0 }, h{ 0 };
};

struct AnimAtlas {
    Shared<Texture> t;
    int w{ 0 }, h{ 0 }, cols{ 1 }, rows{ 1 }, count{ 1 };
    float ax{ 0.f }, ay{ 0.f }, downscale{ 1.f };
};

enum GunKey {
    GK_MAXAMMO = 0, GK_ACC, GK_RELOAD, GK_SHOTS, GK_DMG, GK_SPREAD, GK_WAIT, GK_RAD, GK_RELOADTO, GK_WAITNUM, GK_RELOADNUM
};

struct GunUp {
    const char* name{ "" };
    int key{ GK_MAXAMMO };
    float inc{ 0.f };
    float cost{ 0.f };
    float orig{ 0.f }, maxv{ 0.f };
};

struct GunDef {
    const char* name{ "" };
    const char* title{ "" };
    int cost{ 0 };
    float dmg{ 1.f }, maxAmmo{ 1.f }, acc{ 1.f }, reload{ 1.f };
    bool autoFire{ false }, bullets{ true };
    int fireRate{ 0 };
    float spread{ 0.f }, wait{ 0.f }, shots{ 1.f }, rad{ 30.f }, reloadTo{ 0.f };
    GunUp up[3];
    bool have{ false };
    float reloadProg{ 0.f };
    int waitNum{ 30 }, reloadNum{ 30 };
};

enum EnemyType { ET_SWORD = 0, ET_GUNNER, ET_JEEP, ET_TERM, ET_TANK, ET_TRUCK, ET_JET, ET_APACHE, ET_PLANE, ET_MECH, ET_COUNT };

struct EnemyTypeDef {
    const char* key;
    const char* label;
    int money;
    float health;
    float speedMin, speedMax;
    float hitx, hity;
    float texW, texH;
};
inline constexpr EnemyTypeDef kEnemyTypes[ET_COUNT] = {
    { "sword",  "Sword",   20,  2.f,   0.4f, 1.8f,  10.f, 18.f, 10.f, 4.f },
    { "gunner", "Gunner",  50,  4.f,   0.4f, 2.1f,  10.f, 18.f, 10.f, 4.f },
    { "jeep",   "Jeep",    100, 12.f,  1.0f, 6.6f,  30.f, 20.f, 10.f, 6.f },
    { "term",   "Term",    130, 55.f,  0.5f, 1.0f,  12.f, 24.f, 10.f, 8.f },
    { "tank",   "Tank",    180, 220.f, 0.5f, 2.0f,  50.f, 25.f, 20.f, 12.f },
    { "truck",  "Truck",   150, 6.f,   0.5f, 12.f,  75.f, 25.f, 30.f, 16.f },
    { "jet",    "Jet",     60,  10.f,  0.5f, 3.0f,  12.f, 20.f, 10.f, 6.f },
    { "apache", "Apache",  100, 30.f,  0.5f, 5.0f,  32.f, 20.f, 14.f, 9.f },
    { "plane",  "Plane",   0,   999.f, 1.f,  1.f,   30.f, 20.f, 10.f, 4.f },
    { "mech",   "Mech",    1000,400.f, 0.5f, 1.3f,  30.f, 65.f, 20.f, 18.f },
};

struct Enemy {
    int type{ ET_SWORD };
    int idx{ 0 };
    float x{ 0.f }, y{ 0.f }, tx{ 0.f }, wallbuff{ 0.f };
    float speed{ 1.f }, maxSpeed{ 1.f }, minSpeed{ 0.4f };
    float health{ 2.f };
    int action{ 0 };           // 0 walk, 1 attack, 2 fall, 3 fallback, 4 dead
    int clip{ 0 }, frame{ 0 }, tick{ 0 }; // animation clip (0 walk, 1 attack, 2 dead, 3 deadrun, 4 fall, 5 fallback, 6 teabag)
    bool animDone{ false };
    bool sat{ false }, onFire{ false }, badGuy{ false }, going{ false }, sounded{ false };
    float flameDmg{ 0.f };
    int fireTicks{ 0 };
    float hnum{ 0.f }, hspeed{ 0.f }, hamt{ 0.f }, anum{ 0.f }, amax{ 40.f };
    float yspeed{ 0.f }, xspeed{ 0.f }, rot{ 0.f };
    int dir{ 0 };              // jeep fisty dir
    int wait{ 0 }, fadenum{ 0 }, fadeWait{ 0 };
    float alpha{ 1.f };
    int alphaTicks{ 0 };
    float deathT{ 0.f };
    bool spawned{ false };
    bool remove{ false };
    int flameShotTicks{ 0 };
    int menuBand{ -1 };        // main-menu demo swords keep one of the 10 spawn lanes
};

struct Projectile {
    int kind{ 0 }; // 0 tower missile, 1 grenade, 2 jet missile, 3 apache missile, 4 mech missile, 5 plane bomb, 6 sat ring, 7 enemy laser/pew
    float x{ 0.f }, y{ 0.f }, tx{ 0.f }, ty{ 0.f };
    float speed{ 3.f }, angle{ 5.5f }, sinNum{ 0.f }, sinSpeed{ 0.05f }, sinMod{ 0.2f };
    float dmg{ 0.f }, rad{ 0.f };
    float rot{ 0.f };
    float life{ 0.f };
    int ticks{ 0 };
    float lastX{ 0.f }, lastY{ 0.f };
    int targetIdx{ -1 }, targetType{ -1 };
    bool dead{ false };
};

struct Effect {
    int kind{ 0 }; // 0 dust mist, 1 blood mist, 2 explosion2, 3 flame, 4 bullet hole, 5 missileboom, 6 floating text,
                   // 7 laserpew, 8 gore bit, 9 blood pool, 10 satring, 11 muzzle flash
    float x{ 0.f }, y{ 0.f };
    int frame{ 0 }, ticks{ 0 };
    float vx{ 0.f }, vy{ 0.f }, alpha{ 1.f };
    float param{ 0.f };
    int state{ 0 };
    // gore bits physics
    float rot{ 0.f }, rotSpeed{ 0.f }, grav{ 0.2f }, groundY{ 0.f };
    int bounces{ 0 }, texId{ 0 };
    bool fading{ false };
};

struct TowerSlot {
    int frame{ 0 };            // 0 blank, 1 missile, 2 fan, 3 tesla, 4 quake, 5 laser, 6 flamefag, 7 shield, 8 zombie
    int type{ 0 };             // same as frame for built tower
    float x{ 0.f }, y{ 0.f }, scale{ 0.8f };
    int spent{ 0 };
    int upCost[3]{ 0, 0, 0 };
    float v[4]{ 0, 0, 0, 0 };
    int timer{ 0 }, aux{ 0 }, num{ 0 }, firenum{ 0 }, tnum{ 0 }, fadenum{ 0 }, zapnum{ 0 }, startnum{ 0 };
    int index{ 0 };
    float pulse{ 0.f };
};

struct ShockRing { float x{ 0.f }, y{ 0.f }; int ticks{ 0 }; };

struct PauseOverlay { bool active{ false }; };
enum class Screen { Loading, Splash, Menu, Buy, Fade, Fight, Fisty, Graph };

struct Game final : GameBase {
    void Init() override;
    void GfxInit() override;
    void OnResize(bool force) override;
    void Update() override;
    void Draw() override;
    void Tick();

    // assets
    std::string root_;
    std::unordered_map<int, Tex> spritesTex_;
    std::map<std::pair<int, int>, Shared<Texture>> frameTex_;
    std::unordered_map<std::string, AnimAtlas> enemyAtlas_;
    std::unordered_map<long long, Shared<Texture>> loadedSpriteFrames_;
    Shared<Texture> menuTex_[7];
    Shared<Texture> loadTex_, load2Tex_;
    Shared<Texture> btnSmall_, btnGun_, infoPanel_;
    Shared<Texture> iconTex_[21];
    Shared<Texture> impactTex_[kImpactFontCount];
    Shared<Texture> arialBoldTex_[kArialBoldFontCount];
    std::unordered_map<std::string, Shared<xx::SoundSource>> sounds_;
    BMText text_;
    double masterVolume_{ 1.0 };

    // layout / input
    float uiScale_{ 1.f };
    float uiScaleX_{ 1.f }, uiScaleY_{ 1.f };
    XY uiOffset_{};
    XY mouse_{};
    bool mouseDown_{}, mousePressed_{}, mouseReleased_{};
    bool mousePressLatch_{}; // keeps a real click edge until the next 32Hz sim tick consumes it
    bool hoverOverride_{}; XY hoverPos_{};
    bool pressOverride_{};
    bool pendingClick_{};
    float holdAt_{ -1.f }; XY holdPos_{};
    bool prevKeys_[512]{};
    std::vector<int> keyPresses_;
    std::vector<char> textInput_;
    bool freshTyping_{ false };
    bool hiddenWindow_{ false };

    // dev / test
    float autoQuitSeconds_{};
    std::string shotPath_;
    float shotAt_{ 2.f };
    bool shotDone_{};
    float quitAt_{};
    bool autoPlay_{};
    bool nativeSize_{ false };
    bool forceMenu_{ false }, forceBuy_{ false }, forceFight_{ false };
    int devGameType_{ 0 }, devDay_{ 0 }, devCash_{ -1 }, devDiff_{ 0 };
    float devSunPos_{ -1.f };
    bool devAllGuns_{ false };
    int devGun_{ -1 };
    int devWinW_{ 0 }, devWinH_{ 0 };
    struct ScriptedClick { float t; XY p; bool done{}; };
    std::vector<ScriptedClick> clicks_;

    // tick loop
    double acc_{ 0.0 };
    int tickCount_{ 0 };
    float autosaveT_{ 0.f };

    // high-level state
    Screen screen_{ Screen::Loading };
    int loadingTicks_{ 0 };
    int splashTicks_{ 0 };        // frame-2 intro (1127 logo -> 1093 Kongregate ants -> 1094 house slide)
    int menuPage_{ 0 };           // 1..6 matches mainmenu frames; 0 means options page 1
    // main-menu live demo (SWF frame 3: _root.startguys() swords, ant sprite 1410, house muzzle flashes)
    std::vector<Enemy> menuSwords_;
    int menuGa_{ 0 };             // tick counter between support-gun shots (fires when > 50)
    int menuAntTicks_{ 0 };       // frames played by the mini ant sprite (stops on its last frame)
    int menuPrevPage_{ 1 };       // page seen on the previous tick, restarts the ant when page 1 is re-entered
    std::array<int, 3> houseFlashT_{ 0, 0, 0 }; // per-muzzle flash timer: 0 idle, 2..6 = visible frame (sprite 1222)
    int diff_{ 1 };               // 0 easy, 1 normal, 2 hard, 3 whygod
    std::string diffLabel_{ "normal" };
    float diffDmg_{ 1.5f }, diffMoney_{ 1.f };
    int fadeTicks_{ 70 };
    int fadeWait_{ 70 };
    int gameOverTicks_{ 0 };
    bool victory_{ false }, defeat_{ false }, gameFrozen_{ false };
    std::string victoryScore_;

    // pause
    bool paused_{ false };
    int pausedPrev_{};

    // flags / cheats / globals
    bool cheated_{}, godmode_{}, godammo_{}, godmoney_{}, godwall_{}, livingDaylights_{}, moonraker_{}, godfisty_{}, godoctopussy_{};
    bool octopussy_{};
    bool fxOn_{ true }, towerNoob_{ true }, gunNoob_{ true };
    bool sandboxing_{ false }, sandboxMoney_{ false }, sandboxGod_{ false }, sandboxer_{ false };
    bool startAt_{ false }, infiniteDay_{ false }, blitz_{ false };
    int blitzWait_{ 40 }, blitzType_{ ET_SWORD }, blitzCount_{ 0 };
    int startDay_{ 1 };
    int sandboxMoneyStart_{ 1000 }, sandboxWallLvl_{ 1 };
    int sbSword_{ 10 }, sbGunner_{ 4 }, sbJeep_{ 2 }, sbTerm_{ 1 }, sbJet_{ 1 }, sbApache_{ 1 }, sbTank_{ 1 }, sbMech_{ 1 };
    int sbBlitzType_{ 0 }, sbBlitzSpeed_{ 50 };
    int day_{ 2 }, money_{ 1400 }, earnedMoney_{ 0 }, totalMoney_{ 0 };
    float health_{ 100.f }, maxHealth_{ 100.f }, dmgtaken_{ 0.f };
    int wallLvl_{ 1 }, wallMax_{ 6 }, wallCost_{ 800 };
    float shieldMod_{ 1.f };
    int gameType_{ 1 };
    std::string gameTypeLabel_{ "campaign" };
    bool dayGo_{ false }, dead_{ false }, started_{ false };
    int pnum_{ 0 };
    float sunPos_{ 2.08f }, sunStart_{ 2.08f }, sunEnd_{ 4.205f }, sunSpeed_{ .00085f };
    int skyNum_{ 0 }, skyMax_{ 20 };
    bool shaking_{ false }; float shake_{ 0.f };
    float rootShakeX_{ 0.f }, rootShakeY_{ 0.f };
    int ztimer_{ 0 }, zseconds_{ 0 }, zminutes_{ 0 }, ztarget_{ 180 };

    // per-mode counters
    int swordNum_{ 10 }, gunnerNum_{ 0 }, jeepNum_{ 0 }, termNum_{ 0 }, tankNum_{ 0 }, truckNum_{ 0 };
    int jetNum_{ 0 }, apacheNum_{ 0 }, planeNum_{ 0 }, mechNum_{ 0 };
    int swordMax_{ 60 }, gunnerMax_{ 35 }, jeepMax_{ 6 }, termMax_{ 20 }, tankMax_{ 10 }, truckMax_{ 1 };
    int jetMax_{ 15 }, apacheMax_{ 8 }, planeMax_{ 1 }, mechMax_{ 20 };
    int truckFreq_{ 2000 };
    int spartanNum_{ 0 }, spartansKilled_{ 0 };
    int musicShots_{ 0 }, musicHits_{ 0 }, musicTimer_{ 0 };
    int lastManIdx_{-1};
    int pendingBadJeeps_{ 0 };

    // guns
    std::array<GunDef, 12> guns_;
    int gun1_{ 0 }, gun2_{ 12 }, gunOut_{ 1 }, curGun_{ 0 };
    float ammo_[2]{ 7.f, 0.f };
    bool reloading_{ false };
    float reloadProg_{ 0.f };
    int autonum_{ 0 };
    bool autofiring_{ false };
    int autoFireAcc_{ 0 }; // unused
    int miniNum_{ 0 };
    bool firedThisPress_{ false };
    float redicleSize_{ 0.f }, redicleTrot_{ 0.f };
    int shotsFired_{ 0 }, shotsHit_{ 0 };
    float gunmanDmgAmt_{ 0.f }, repairAmt_{ 0.f };

    // soldiers
    int gunmen_{ 0 }, repairmen_{ 0 };
    int gunmanCost_{ 200 }, gunmanCostInc_{ 50 }, repairmanCost_{ 500 }, repairmanCostInc_{ 300 };
    float gunmanFireNum_{ 0.f }, repairmanFireNum_{ 0.f }, gunmanInt_{ 140.f }, repairmanInt_{ 90.f };

    // towers and slots
    TowerSlot slots_[7];
    int twrSlots_{ 3 };
    int shieldAmtMax_{ 0 };
    float recoil_{ 0.f };

    // enemies / projectiles / effects
    std::vector<Enemy> enemies_;
    int enemyCount_[ET_COUNT]{};
    std::vector<Projectile> projectiles_;
    std::vector<Effect> effects_;
    std::vector<ShockRing> shockRings_;
    std::vector<XY> puffs_; // unused
    float laserBeamT_{ 0.f };
    float laserBeamX0_{}, laserBeamY0_{}, laserBeamX1_{}, laserBeamY1_{ };

    // statistics per day
    std::map<int, std::array<float, 4>> stats_; // earned, temp, damage, repairs
    int statPage_{ 0 };

    // overlays
    bool helpOpen_{ false };
    float helpT_{ 0.f };
    int helpPage_{ 0 };
    bool showAllWeapons_{ false };
    bool showBuyTowerTab_{ false };
    // buy screen interaction state
    bool buyTowerTab_{ false };
    int buySelGun_{ 0 };            // selected weapon/tower index (weapon 0..11, tower frame 1..7)
    bool buySelIsTower_{ false };
    int buySelSlot_{ -1 };
    int buyHoverUp_{ -1 };
    bool buyDragging_{ false };
    bool buyDragHasTower_{ false };
    int buyDragGun_{ 0 };
    float buyMouseX_{ 0.f }, buyMouseY_{ 0.f };
    float buyDragX_{ 0.f }, buyDragY_{ 0.f };
    int gunBuySelWeapon_{ 0 };
    int buyHoverSlot_{ -1 };
    int buyLastWeaponIdx_{ 0 };
    int buyLastSlot_{ -1 };
    int buyPanelTabAnim_{ 0 };
    float buyInfoFlash_{ 0.f };
    bool slotHelpPending_{ false };
    // per-cell hover/press spring state from the original DefineSprite_1734 clips
    float buyBtnScale_[12]{};
    float buyBtnVel_[12]{};
    bool buyBtnDown_[12]{};

    // save
    std::string savePath_{ "st_save.txt" };
    bool saveLoaded_{ false };

    // ---- helpers ----
    XY ToScreen(XY p) const { return { uiOffset_.x + p.x * uiScaleX_, uiOffset_.y + p.y * uiScaleY_ }; }
    XY ToLogic(XY p) const { return { (p.x - uiOffset_.x) / uiScaleX_, (p.y - uiOffset_.y) / uiScaleY_ }; }
    void DrawTex(Shared<Texture> const& t, XY topLeft, float alpha = 1.f, float scale = 1.f, RGBA8 color = { 255,255,255,255 });
    void DrawCentered(Shared<Texture> const& t, XY pos, float alpha = 1.f, float scale = 1.f, float rot = 0.f);
    void DrawSpriteFrame(int sid, int frame, XY pos, float alpha = 1.f, float scale = 1.f, float rot = 0.f, RGBA8 col = { 255,255,255,255 });
    void DrawSpriteFrameStretch(int sid, int frame, XY pos, float scx, float scy, float alpha = 1.f, float rot = 0.f, RGBA8 col = { 255,255,255,255 });
    void DrawEnemyFrame(Enemy const& e, XY pos, float alpha = 1.f, RGBA8 col = { 255,255,255,255 }, float flipX = 1.f);
    void DrawText(char const* s, XY pos, float size, RGBA8 color, XY anchor = { 0.5f, 0.5f }, bool bold = false);
    void DrawTextEx(char const* s, XY pos, float size, RGBA8 color, XY anchor, bool arialBold, float xscale = 1.f);
    // draw text scaled anisotropically so its ink bounding box exactly fills [left,left+w] x [top,top+h]
    void DrawTextBox(char const* s, float left, float top, float width, float height, RGBA8 color);
    void DrawPanel(float x, float y, float w, float h, RGBA8 fill, RGBA8 border = { 0,0,0,0 });
    Shared<Texture> LoadSpriteFile(int sid, int frame);
    // bounded ring cache for the frame-2 intro (sprite 1093 alone is 138 large 4x frames)
    struct SplashTexSlot { int sid{ -1 }, frame{ -1 }; Shared<Texture> tex; };
    SplashTexSlot splashCache_[6];
    int splashCacheNext_{ 0 };
    Shared<Texture> LoadSplashFrame(int sid, int frame);
    void DrawSplashFrame(int sid, int frame, XY pos, float alpha = 1.f, float scale = 1.f);
    void PlaySound(char const* name, float vol = 1.f);
    bool KeyPressed(int key) const;
    bool MouseIn(float x0, float y0, float x1, float y1) const;
    bool MouseInCircle(float cx, float cy, float r) const;

    // ---- game flow ----
    void LoadSave();
    void SaveGame();
    void ResetGuns(bool all = false);
    void StartNewCampaign();
    void StartMode(int gameType, bool fromBuy = false);
    void ApplyDifficulty(int d);
    void EnterMenu();
    void EnterSplash();
    void EnterBuy();
    void EnterFade();
    void EnterFight();
    void ReturnToMenu();
    void AfterDayWon();
    void DayOver();
    void YouWin();
    void YouDead();

    // ---- play ----
    void TickInputEdges();
    void HandleMenuClick();
    void HandleBuyClick();
    void HandleFightClick();
    void TickMenu();
    void MenuResetSword(Enemy& e, int band = -1);
    void TickMenuSword(Enemy& e);
    void TickMenuBattle();
    void TriggerHouseFlash();
    void AdvanceHouseFlashes();
    void TickSplash();
    void TickBuy();
    void TickFade();
    void TickFight();
    void TickFisty();
    void TickStats();
    void SetGuys();
    void SetGuysOverrideForMode();
    void MakeOctopussy();
    void FindShield();
    void GiveMoney(int amt);
    void GiveAmmo(float amt);
    void DmgHouse(float amt);
    void RepairHouse(float amt);
    void GunSwitch();
    void StartReload();
    void FireGun();
    void HitTest(float hx, float hy, bool flame = false);
    void EnemyHit(int type, int idx, float amt, bool allowScale = true);
    void EnemyBoomHit(int type, int idx, float amt, int srcType, float sx, float sy, float rad);
    void KillEnemy(Enemy& e, bool boom = false);
    void RespawnEnemy(Enemy& e);
    void SpawnEnemy(int type, bool reset = true);
    void ResetEnemy(Enemy& e);
    void MeleeSwing(Enemy& e);
    void SpawnProjectile(Projectile p);
    void FireTower(int slotIdx, int type);
    void UpdateTowers();
    void UpdateLasersAndMissiles();
    void UpdateProjectiles();
    void UpdateEffects();
    void TickEnemyAnim(Enemy& e);
    int EnemyCount(int type) const { return enemyCount_[type]; }
    Enemy* GetEnemy(int type, int idx);
    void RemoveAllEnemies();
    void NextCampaignDay();

    // ---- draw ----
    void DrawLoading();
    void DrawSplash();
    void DrawMenu();
    void DrawWorld(float sunX, float sunY, int groundFrame, int wallFrame, bool showHouse, float shakeX, float shakeY, int slotsToShow, bool showBars);
    void DrawBuy();
    void DrawFight();
    void DrawFisty();
    void DrawStats();
    void DrawEnemy(Enemy const& e);
    void DrawProjectiles();
    void DrawEffects();
    void DrawHud();
    void DrawBuyPanel();
    void DrawOverlay();
    void DrawBuyInfoBox();
    void DrawTowerSlot(int i);
    void DrawGraph();
};

} // namespace st
