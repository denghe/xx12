// Kingdom Rush 1.2.141 data-driven C++ port for the xx12 engine.
// Gameplay constants and level layouts in data_*.h are generated from the SWF.
#pragma once

#include "xx_gamebase.h"
#include "xx_bmtext.h"

#include "data_levels.h"
#include "data_stats.h"
#include "data_specials.h"
#include "data_sprites.h"
#include "data_font.h"
#include "data_clips.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace kr {

using xx::BMText;
using xx::Frame;
using xx::GameBase;
using xx::RGBA8;
using xx::Shared;
using xx::Texture;
using xx::XY;

struct Atlas {
    Shared<Texture> tex;
    int cellW{ 1 }, cellH{ 1 }, cols{ 1 }, rows{ 1 }, count{ 1 };
    float anchorY{ 1.f };
    float anchorX{ 0.5f };
};

struct PathCache {
    std::vector<XY> pts;
    std::vector<float> cum;
    float total{};
};

struct EnemyStat {
    char const* cls{};
    int health{}, armor{}, magicArmor{}, dodge{}, gold{}, cost{};
    int dmgMin{}, dmgMax{}, reload{};
    float speed{};
    float yAdjust{};
    bool flying{};
    int size{};
};

struct Enemy {
    EnemyStat st;
    std::string type;
    PathCache const* path{};
    float dist{};
    XY pos{};
    float hp{ 1.f };
    float maxHp{ 1.f };
    float animT{};
    float hitFlash{};
    float slowT{};
    float slowFactor{ 1.f };
    float poisonT{};
    float poisonDps{};
    float burnT{};
    float burnDps{};
    float rootT{};              // thorn roots: immobile while > 0
    float rootTickT{ 1.f };     // seconds until the next thorn damage tick
    int uid{};                  // stable id for tower special targets
    int teleN{};                // arcane teleport count (max teleportMaxTimes = 3)
    int fxFrames{};             // remaining ticks of the one-shot overlay (Tesla hit / holy strike)
    int fxKind{};               // 1 = effect_TeslaHit (19 / 14 ticks shown), 2 = effect_HolyStrike (11 ticks)
    int atkTimer{};
    bool dead{};
    bool escaped{};
    bool active{};              // node >= 10: can be targeted
    int animSeg_{ -1 };         // active timeline clip id (0 walk, 1 up, 2 down, 3 fight, 4 dead)
    int animTick_{ 0 };         // ticks on current segment at 30 Hz
    int frame_{ 0 };            // precomputed atlas frame index for DrawEnemy
    float scaleX_{ 1.f };       // precomputed scaleX (±1) for DrawEnemy
    int dirState_{ -1 };        // getFacing dir: 0 up, 1 left, 2 down, 3 right
    int deadTicks_{ 0 };        // ticks since death (corpse timer)
    bool showCorpse_{ false };
    struct Soldier* blocker{};
    float wobble{};
    float dirX{ 1.f }, dirY{ 0.f };
};

struct Soldier {
    XY pos{}, home{}, rally{};
    float hp{ 1.f }, maxHp{ 1.f };
    int armor{};
    int dmgMin{}, dmgMax{}, reload{ 30 }, atkTimer{};
    float respawnT{};
    float deadT{};
    bool dead{};
    Enemy* target{};
    int frame{};
    float animT{};
    int kind{};                 // 0 militia, 1 knight, 2 paladin, 3 barbarian, 4 reinforcement, 5 elemental, 6 hero
    float range{ 110.f };       // enemy acquisition radius (heroes use heroGeneral.range 130)
    float facing{ 1.f };
    bool removed{};
    float life{ -1.f };
    int spCd{};                 // barbarian throwing-axe cooldown (frames)
    int regen{};                // GameSettings soldiers.*.regen (hp per regenReload ticks)
    int regenReload{ 30 };
    int regenTick{};
    int respawnTicks{ 300 };    // respawn delay in ticks (kBarracks respawn / elemental 240)
    int lvlAnim{};              // hero level-up animation ticks left ("lvlUp" frames 30..55)
    int courageT{};             // DebuffSoldierCourage ticks remaining (6 s buff from Gerald's Courage)
    int courageArmorB{}, courageDmgB{};   // bonuses currently applied by the courage buff
    bool lowLogged{};           // trace bookkeeping: already logged hp <= 70%
};

struct Tower {
    int type{};                 // 0 archer, 1 mage, 2 engineer, 3 barracks
    int tier{ 1 };
    int spec{};                 // 0 none, 1|2 specialization branch
    XY pos{};
    XY rally{};
    int spot{ -1 };
    int spent{};
    float range{ 220.f };
    int dmgMin{ 1 }, dmgMax{ 2 }, reloadTicks{ 30 };
    int timer{};
    float angle{ -1.57f };
    float animT{};
    int frame{};
    std::vector<Shared<Soldier>> soldiers;
    int abilityTimer{};
    float flash{};
    int kills{};
    // specialization abilities (data_specials.h), indexed by menu slot 0..2
    int specLv_[3]{};           // purchased level (0 = not owned)
    int specCd_[3]{};           // cooldown counter in ticks
    int specAux_[3]{};          // per-skill state/timer
    int specUid_[3]{};          // sniper/teleport locked enemy uid
};

struct ShockRing {
    XY pos{};
    int level{};                // overcharge level -> damage 10*level..10+10*level
    int tick{};                 // 0..18, expands overchargeArea(260) at 15 px/tick
};

struct LightningArc {
    XY from{}, to{};
    float t{ 0.47f }, life{ 0.47f };   // RayTesla lasts 14 ticks (0.47 s)
};

struct Shot {
    XY pos{}, from{}, to{};
    Enemy* target{};
    float t{}, dur{ 1.f };
    int dmg{};
    int kind{};                 // 0 arrow, 1 magic, 2 bomb, 3 shrapnel bomb
    float area{};
    bool magic{};
    bool areaHalfArmor{};
    bool dead{};
    float srcX{}, srcY{};
    float poisonDps{}, poisonDur{};   // ranger poison carried by this arrow
    int dmgHi{};                      // shrapnel max damage (dmg = min damage)
    int tgtUid{};                     // homing missile / BombBox carrier target
};

struct Effect {
    XY pos{};
    float t{ 1.f }, life{ 1.f };
    int kind{};                 // 0 hit, 1 explosion, 2 coin, 3 text, 4 magic, 5 smoke
    float radius{ 20.f };
    RGBA8 color{ 255, 255, 255, 255 };
    std::string text;
};

struct Popup {
    XY pos{};
    float t{ 1.f };
    std::string text;
    RGBA8 color{ 255, 230, 120, 255 };
};

struct Spot {
    TowerSpotDef const* def{};
    Shared<Tower> tower;
};

struct SpawnRuntime {
    int indexCant{ 1 };
    int indexSwap{ 0 };
    int counter{ 0 };
    bool done{};
};

struct WaveRuntime {
    bool started{};
    int idx{};
    std::vector<SpawnRuntime> spawns;
    int nextWait{};
    size_t spawnIndex{};
};

enum class Phase { Playing, Victory, Defeat };

// GameSettings.powers.fireball.coolDown = 80 * framesRate, powers.farmers.coolDown = 10 * framesRate
inline constexpr float kFireballCooldown = 80.f;
inline constexpr float kReinforceCooldown = 10.f;

// §_-B5§ (base of PowerFireball/PowerReinforcement) button states; frame indices come from
// symbol 6926/6915 labels: 0 idle, 1 refresh, 18 over, 19 selected, 20 opening.
enum class PowerPhase { Locked, UnlockDelay, Opening, Refresh, Ready, Cooling };
struct PowerSlot {
    PowerPhase phase{ PowerPhase::Locked };
    int animTick{};
    bool rest17{};          // playhead stopped on frame 17 after refresh; rollOut resets to idle (0)
    float cd{};
    float cdMax{ 1.f };
};

struct Game final : GameBase {
    void Init() override;
    void GfxInit() override;
    void OnResize(bool force) override;
    void Update() override;
    void Draw() override;
    void DrawScene();

    // ---- assets ----
    std::unordered_map<std::string, Atlas> atlases_;
    Shared<Texture> terrain_[19];
    Shared<Texture> mapTex_;
    std::string root_;
    struct SoundBank {
        Shared<xx::SoundSource> arrow, arrowHit, bomb, explode, click, win, lose, coin;
        Shared<xx::SoundSource> dead[4];
        Shared<xx::SoundSource> battle1, battle2, menu;
        Shared<xx::SoundSource> notifOpen, notifClose, notifOver;
        Shared<xx::SoundSource> notifPopup, mouseOver;
    } snd_;

    // ---- layout ----
    float uiScale_{ 1.f };
    XY uiOffset_{};
    XY mouse_{};
    XY hoverPos_{};
    bool hoverOverride_{};
    bool pressOverride_{};
    bool mouseDown_{};
    bool mousePressed_{};
    bool escPrev_{};
    bool spacePrev_{};

    // ---- meta ----
    int screen_{ 0 };           // 0 world map, 1 level
    int menuLevel_{ 0 };
    int menuMode_{ 0 };
    int stars_[19][3]{};
    bool panelOpen_{ false };   // LevelSelect card for menuLevel_
    float panelT_{ 0.f };       // 0..1 slide-in, matches the SWF's 0.7 s tween
    float mapT_{ 0.f };         // world map fade-in timer (used for the sign bob)

    // ---- level runtime ----
    LevelDef const* level_{};
    ModeDef const* mode_{};
    int levelIndex_{};
    int modeIndex_{};
    int lives_{ 20 };
    int cash_{ 100 };
    int waveIndex_{ 0 };
    int waveCountdown_{};
    int spawnDelay_{};
    bool allWavesStarted_{};
    bool notifActive_{};
    bool powerSignActive_{};     // Level1.powerSign (SignNewPower 382) bubble above newly unlocked power
    int powerSignLeft_{ 113 };   // integer PNG top-left x (113 for reinforcement, 48 for fireball)
    bool notifBubble_{};           // SignNewNotification(378) passive bubble (closes on card click / level destroy)
    int notifStatus_{ 0 };         // NotificationSecondLevel: NORMAL=0, MOVING_UP=1, CLOSING=2
    int notifOpenTick_{ 0 };       // notificationBase "open" playhead (0..10 open, 11 = idle stop)
    int notifCloseTick_{ 0 };      // CLOSING counter (outTimer = 8, destroy on tick 9)
    bool notifHover_{};
    bool notifPress_{};
    float notifAcc_{};
    int tutPage_{ -1 };          // TutorialIntro(370) page: -1 = closed, 0..2 = pages
    int tutStatus_{ 0 };         // TutorialIntro: IN=0, ENABLED=1, OUT=2
    int tutFrame_{ 0 };          // playhead index in symbol 370
    int tutStopFrame_{ 12 };     // current play() target stop (12 enabled, 27 enabled2, 42 enabled3)
    int tutInCounter_{ 0 };      // inTimeCounter (inTime = 12)
    int tutOutTicks_{ 0 };       // OUT ticks before destroyThis (1 tick)
    int tutDimTicks_{ 0 };       // PauseLayer 20-frame tween counter
    bool tutDimOut_{ false };    // PauseLayer hide tween after destroy
    float tutDimAlpha_{ 0.f };   // PauseLayer alpha (target 0.25)
    float tutAcc_{ 0.f };        // 30 Hz playhead accumulator
    int tutHover_{ 0 };          // 0 none, 1 NEXT/GotIt, 2 SKIP
    bool tutPress_{ false };     // left button held over hovered tutorial button
    // Pause encyclopedia/unlock modal (Level.sendPauseNotification): pmType_ -1 none, 0 Goblin, 1 Reinf, 2 Fireball, 3 Tip
    int pmType_{ -1 };
    int pmStatus_{ 0 };          // IN=0, ENABLED=1, OUT=2
    int pmInTicks_{ 0 };
    int pmOutCounter_{ 0 };
    int pmBtnState_{ 0 };        // 0 idle, 1 over, 2 press
    float pmAcc_{ 0.f };
    int pmDimTicks_{ 0 };
    bool pmDimOut_{ false };
    float pmDimAlpha_{ 0.f };
    bool buildSignActive_{ false };      // Level1 §_-08§ SignBuildHere (389): created by TutorialIntro.destroyThis(), cleared on the first tower
    bool challengeShow_{ false };        // game.challengeShow: NotificationTipChallenges shown once per session
    bool waveNoteModalShown_[64]{};      // per-level: wave note modal already triggered
    bool firstWave_{};
    bool preBattle_{ true };
    Phase phase_{ Phase::Playing };
    float endTimer_{};
    int paused_{};

    std::vector<PathCache> paths_;      // per group, per variant
    std::vector<Spot> spots_;
    std::vector<Shared<Tower>> towers_;
    std::vector<Shared<Soldier>> soldiers_;
    Shared<Soldier> hero_;      // deployed hero (Gerald / heroGeneral), also lives in soldiers_
    bool heroSelected_{ false };   // waiting for a map click to place the hero's rally point
    int heroXp_{};              // hero experience (resets per level start)
    int heroLevel_{ 1 };
    // Gerald skills (SoldierHeroGerald): courage unlocks at level 2/5/8, block counter at level 4/7/10
    int heroCourageLevel_{};
    int heroBlockLevel_{};
    int heroCourageReload_{};   // ticks since last courage (ready at courageReloadTime 180)
    int heroCourageCharge_{};   // >0 while the 52-tick "courage" animation runs (doCourage at tick 17)
    int heroBlockCharge_{};     // >0 while the 24-tick "block" animation runs (counter hit at tick 5)
    int heroBlockDmg_{};        // dodgeDamage = the blocked hit's rolled damage
    std::vector<Shared<Enemy>> enemies_;
    std::vector<Shot> shots_;
    std::vector<Effect> effects_;
    std::vector<ShockRing> shockRings_;
    std::vector<LightningArc> arcs_;
    int nextEnemyUid_{ 1 };
    std::vector<Popup> popups_;
    std::vector<WaveRuntime> waves_;

    int selSpot_{ -1 };
    bool menuOpen_{};
    bool menuIsTower_{};
    int menuTab_{ 0 };
    float menuAnim_{};

    // powers
    float lightningCd_{};
    PowerSlot powers_[2]{};
    int pendingPower_{ -1 };

    float levelTime_{};
    float speedMul_{ 1.f };

    BMText text_;
    float acc_{};
    float autoQuitSeconds_{};
    std::string shotPath_;
    float shotAt_{ 2.f };
    bool shotDone_{};
    float quitAt_{};
    bool autoPlay_{};
    // scripted clicks for silent playtest regression: {time, x, y} in stage coords
    struct ScriptedClick { float t; XY p; bool done{}; };
    std::vector<ScriptedClick> clicks_;
    bool autoBuilt_{};
    bool autoBuild_{ true };
    int devCash_{};              // --cash N: dev-only starting cash override
    int devHeroLevel_{ 1 };      // --hero-level N: dev-only starting hero level (1..10)
    std::string tracePath_;      // --trace <file>: dev-only event log (appended)
    std::vector<std::pair<float, std::string>> burst_;   // --burst prefix,t0,t1,...: dev-only timed captures
    std::vector<bool> burstDone_;
    void TraceEvent(char const* fmt, ...);
    bool nativeSize_{ false };   // --native: 700x600 window for 1:1 captures against the SWF

    // ---- helpers ----
    XY ToScreen(XY p) const { return uiOffset_ + p * uiScale_; }
    XY ToLogic(XY p) const { return (p - uiOffset_) / uiScale_; }
    void DrawText(char const* s, XY pos, float size, RGBA8 color, XY anchor = { 0.5f, 0.5f });
    // Draws with a font baked from the SWF's own embedded font (exact glyphs, size, tracking).
    // pen is the layout-box top-left, exactly like Flash's dynamic text field origin.
    void DrawFontText(char const* s, XY pen, FontDef const& f, RGBA8 color, float tracking = 0.f);
    float TextW(char const* s, float size) const;
    void DrawSprite(Atlas const& a, int frame, XY pos, float scale, float rot = 0.f,
        float colorMult = 1.f, RGBA8 color = { 255, 255, 255, 255 });
    void DrawFrameSprite(Frame& f, XY pos, float scale, float rot, float colorMult, RGBA8 color);
    void DrawBar(XY center, XY size, float ratio, RGBA8 fg, RGBA8 bg);

    // ---- flow ----
    void StartLevel(int levelIndex, int modeIndex);
    void BuildLevelState();
    void ResetLevel();
    void BackToMenu();
    void Save();
    void Load();
    void Finish(Phase p);

    // ---- level ----
    void Tick();
    void UpdateWaves();
    void UpdateEnemies();
    void UpdateEnemyClip(Enemy& e);
    void UpdateTowers();
    void UpdateSoldiers();
    void UpdateShots();
    void UpdateEffects();
    void UpdatePowers();
    void UnlockPower(int idx);
    void UpdateTutorial(float delta);
    void DrawTutorial();
    void UpdateNotificationCard(float delta);
    void OpenPauseModal(int type);
    void ClosePauseModal();
    void UpdatePauseModal(float delta);
    void DrawPauseModal();
    void HandleLevelClick(XY p);
    void HandleMenuClick(XY p);

    void SpawnEnemy(char const* type, int group, int variant);
    void StartWave(size_t i);
    void DamageEnemy(Enemy& e, int dmg, bool magic, bool halfArmor = false);
    void DamageEnemyTrue(Enemy& e, float dmg);      // I_ARMOR: no dodge, no armor
    Enemy* EnemyByUid(int uid);
    void BuySpecial(Tower& t, int slot);
    void SpawnHero();
    void ChangeHeroRally(XY p);
    void HeroAddXp(int xp);
    void DesintegrateEnemy(Enemy& e);       // Arcane death ray: no gold, no corpse
    void PolymorphEnemy(Enemy& e, int lv);  // Sorcerer polymorph into EnemySheepGround/Flying
    void TeleportEnemy(Enemy& e, int nodes);
    void KillEnemy(Enemy& e, bool escaped);
    Enemy* FindTarget(Tower& t);
    Tower* TowerAt(XY p);
    int SpotAt(XY p);
    void BuildTower(int spot, int type);
    void UpgradeTower(Tower& t);
    void SellTower(Tower& t);
    void AddCash(int amount, XY at);
    void FireBall(XY p);
    void Reinforce(XY p);
    void Lightning(XY p);
    void DrawTower(Tower const& t);
    void DrawEnemy(Enemy const& e);
    void DrawSoldier(Soldier const& s);
    void DrawHud();
    void DrawHeroPortrait();
    void DrawBuildMenu();
    void DrawPowers();
    void DrawVictory();
    void DrawMenu();
    void DrawWorldMap();
    void DrawLevelPanel();
    void DrawTerrain();
    void DrawBackgroundElements();

    bool LevelUnlocked(int i) const;
    void DrawSpriteAt(char const* name, int frame, XY topleft, float scale = 1.f);

    // ui rects
    bool InCircle(XY p, XY c, float r) const;
    void ButtonCircle(XY c, float r, char const* label, RGBA8 fill, bool enabled, float iconScale = 1.f);
};

} // namespace kr
