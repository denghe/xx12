#pragma once
#include "pch.h"
#include "room_data.h"
#include "xx_log.h"
#include <set>
#include <unordered_map>

// Mirrors Audio.GameSound: a named effect with alternate takes, an equalization
// volume and an optional minimum retrigger delay in milliseconds (100 Hz clock).
struct RoboSound {
    std::string name;
    std::vector<xx::Shared<xx::SoundSource>> clips;
    float eqVolume{1.f};
    int minDelayMs{};
    int lastPlayedMs{-1000000};
    bool Ready() const { return !clips.empty() && clips[0]; }
};

struct RoboAssets {
    xx::Frame menu, logo, story1, story2, story3, walls, riot, levelFrame, levelOK, levelOKOver;
    xx::Frame loadingImage, loadingBar, loadingCorner;
    xx::Frame titleButton, titleButtonOver, titleButtonGlow, unlockPanel, unlockButton;
    xx::Frame storyShip1, storyShip2;
    xx::Shared<xx::BMFont> fontTitle, fontChrome, fontPixelation;
    std::array<std::vector<xx::Frame>, 19> particleSets;
    std::vector<xx::Frame> doorFrames;
    std::array<xx::Frame, 46> decalImages;
    std::array<xx::Frame, 60> freeDecalImages;
    std::array<xx::Frame, 15> pulseImages;
    std::array<xx::Frame, 2> flickerImages;
    std::array<xx::Frame, 6> explosionScars;
    xx::Frame respawnOff, respawnOn, decalFree33, decalFree20, pulse01, pulse04, ship, doorMask;
    xx::Frame commWindow, okButton, controlHelp;
    std::array<xx::Frame, 9> foreman;
    xx::Frame floor, shop, chassis, chest, shuttle, complete, beam, cashDrop, cashSmall, cashHeavy, shieldDrop;
    xx::Frame uncommonGlow, rareGlow, levelStar, levelStar2, flare;
    std::array<xx::Frame,6> playerHead;
    std::array<xx::Frame,20> playerLegs;
    std::array<xx::Frame,22> icons, guns, projectiles;
    std::array<xx::Frame, 17> tiles;
    std::array<xx::Frame, 29> props;
    xx::Frame laserTile, flameTile, redGlow;
    std::array<xx::Frame, 5> pits;
    std::array<std::vector<xx::Frame>, 39> bodies, shots;
    std::vector<xx::Frame> legs, ring, smoke, trail;
    xx::Frame flash, flame, glow, light, turretBase;
    xx::Frame enemyBullet, door, invButton, mapButton, menuButton;
    xx::Frame shield, xp, inventory, controls, mapRoom, mapComplete, mapGoal, mapHere, mapHidden, mapShop, mapPortal;
    // HUDDisplay screens: original panel art, buttons, map connectors and portraits.
    xx::Frame shieldEmpty, xpEmpty, hudCash, hudLevel;
    xx::Frame healthBacking, healthOverlay, shieldLow;
    xx::Frame keyIcon, arrow, keyRequired;
    xx::Frame statsPanel, itemDescription, itemDescriptionSmall, inventoryTitle, itemSale, invSlot;
    xx::Frame menuTemplate, menuTemplateOver;
    xx::Frame invButtonGlow, mapButtonGlow;
    std::array<xx::Frame, 4> mapConn;
    xx::Frame mapYouAreHere;
    std::array<xx::Frame, 9> droidFrames, alienFrames;
};

// GameHelp is the in-game tutorial popup (original InventoryScreen.Help).
enum class RoboScreen { Title, Story, Help, Credits, SaveSlots, EnterName, Missions, Game, Map, Inventory, Paused, GameOver, Shop, Complete, LevelUp, GameHelp, End };
enum class RoboLaunchStage { None, Loading, Scene, Transition };

struct RoboEnemy {
    enum class Kind { Alien, Droid, Spider, Hulk } kind{};
    enum class State { Idle, Chase, Strafe, Retreat, Attack, Dead } state{ State::Chase };
    int originalType{}, xpReward{};
    XY pos{};
    XY velocity{};
    float hp{ 3.f }, maxHp{ 3.f }, speed{ 35.f };
    int destination{-1}, waypoint{-1}, blockedTicks{}, randomTicks{}, wanderX{}, wanderY{};
    float legAngle{}, legPhase{}, runAway{1.5f};
    XY legPos{}, waypointPos{};
    bool direct{true};
    int ticks{}, phase{}, offset{}, rearOffset{}, delay{}, cycle{}, period{}, toughness{}, frozen{};
    bool missiles{}, wasFrozen{}, contact{};
    float heading{};
    float animTime{}, flashTimer{}, attackPulse{};
    int created{}, frame{}, burstCount{};
    float angle{}, radius{}, spriteScale{1.f}, glow{};
    XY spritePos{};
    std::array<XY,2> mounts{};
    bool flying{};
    int id{};
    // GameObjectBase shouldTeleport: -1 = no teleport; 0 pending; 1..49 fading in; >=50 done.
    int teleporting{-1};
    // GameObjectBase falling: progress 0..100 after walking over a pit.
    int fallProgress{};
    bool fallSilent{};
    XY fallStart{};
};

// RewardText / PickupText floating messages from the original SWF.
struct RoboRewardText {
    std::string text;
    xx::RGBA8 color{0,253,253,255};
    XY pos{400,300};
    int age{}, delay{}, extraLife{};
};
struct RoboPickupText {
    std::string text;
    xx::RGBA8 color{0,253,253,255};
    XY pos{};
    int age{};
};

struct RoboBullet {
    XY pos{}, velocity{};
    float damage{ 1.f }, life{ 2.f };
    bool enemy{};
    bool explosive{}, piercing{};
    float splashRadius{};
    int weaponIndex{}, source{-1}, frame{};
    float angle{}, age{};
    std::vector<int> hits;
    int item{}, mods{}, ticks{}, beamDuration{};
    XY origin{}, target{}, beamScale{};
    bool missile{}, bounced{};
    bool staticBeam{}, staticHit{};
};

// IDs 1..15 are five gun families with three tiers each, 16..21 are upgrades.
struct Item {
    int id{}, attribute{}, mods{}, rapid{}, boost{};
    enum Mod { Pierce=1, Rapid=2, Knockback=4, Freeze=8, Speed=16 };
    int Family() const { return (id-1)/3; }
    bool Gun() const { return id>0 && id<=15; }
    int Required() const;
    int Value() const;
    int Interval() const;
    std::string Name(bool titleCase=false) const;
    std::string Description() const;
};

struct RoboPickup {
    enum class Kind { Key, Cash, Chest } kind{};
    XY pos{};
    int index{};
};

struct RoboEffect {
    enum class Kind { Hit, Charge, Spawn, Muzzle, Explosion, Trail, Acid } kind{};
    XY pos{};
    float life{}, maxLife{ 1.f }, radius{ 20.f };
    xx::RGBA8 color{ 255, 180, 60, 220 };
    float angle{}, size{};
    int frame{};
};

struct Block {
    XY pos, half;
    int frame, hp{6};
    int flash{};
    xx::SoundHandle ambient{};
    // FloorProp visual transform from decalSet (applied by GameObject.syncObj in the original).
    float rotation{}, scaleX{1.f}, scaleY{1.f}, alpha{1.f};
};

// Original decalSet hazards: LaserTile (kind 1) and FlameThrowerTile (kind 2).
struct RoboTileTrap {
    int kind{};
    XY pos{};
    float rotation{}, scaleX{1.f}, scaleY{1.f};
    int ticks{}, target{-1};
    int phaseA{}, phaseB{};
};

enum class RoboFxLayer : int { Background, Floor, BelowPlayer, Player, AbovePlayer, AfterAbovePlayer };

enum class RoboParticleSet : int {
    Purple, SmokeD, SmokeC, SmokeB, Ring, Trail, Shellcase,
    Shrapnel, Shrapnel2, Shrapnel3, GunFlash, GunFlash2,
    LaserFlash, PulseFlash, LaserHit, GasDestroy, Medkit, TeleportRing, ShieldLow
};

struct RoboParticle {
    int set{}, frame{}, lastFrame{}, animSpeed{1};
    int totalLife{}, currentLife{}, spawnTick{};
    XY pos{}, vel{}, accel{};
    float rotation{}, dRotation{}, aRotation{};
    float startScale{1}, endScale{1}, scale{1};
    float startAlpha{1}, endAlpha{1}, alpha{1};
    float friction{}, baseWidth{}, baseHeight{};
    float tintR{1}, tintG{1}, tintB{1};
    bool additive{}, stayAfterDeath{}, fall{}, globalEmit{}, toKill{}, dead{};
    int layer{};
};

struct RoboFloorMark {
    xx::Frame frame;
    XY pos{};
    float rotation{}, scale{1};
    uint8_t r{255}, g{255}, b{255};
};

struct Tile {
    XY pos;
    int frame;
    xx::Frame base;
};

struct RoboRoomLightState {
    int kind{}, image{};
    XY pos{};
    float rotation{}, scaleX{1}, scaleY{1}, alpha{};
    int ticks{}, randTicks{}, enabledTicks{}, cutoff{5};
};

struct RoboCommWindowState {
    bool active{}, killed{}, soundStarted{}, talking{};
    int ticks{}, killTicks{}, textShown{-1};
    int talk{}, talkDirection{1}, talkLimit{5}, blink{}, blinkRange{200}, frame{};
};

struct RoboControlHelpState {
    bool active{};
    int slideTicks{}, rc{};
};

// BMText is single-line. Split while laying out so DrawCached only submits quads.
struct RoboText {
    std::array<xx::BMText,8> lines;
    int count{};
    void SetEx(xx::Shared<xx::BMFont> font, std::string_view text, XY pos, float size, xx::RGBA8 color, XY anchor, float lineHeight = 0.f);
    void DrawCached() const {
        for (int i=0; i<count; ++i) lines[i].DrawCached();
    }
};

// Original scene objects from MainMenu_constructor / Story*_constructor.
// The filters are evaluated at 100 Hz, matching GameSceneStack's 10 ms ticks.
struct StageEffectSpec {
    const char* image;
    float x, y, alpha, scaleX, scaleY, rotation;
    bool additive;
    float rotateSpeed, pulseSpeed;
    int blinkInterval;
    float blinkAlpha;
};

struct StageEffect {
    xx::Frame frame;
    float x{}, y{}, baseAlpha{1.f}, scaleX{1.f}, scaleY{1.f}, baseRotation{};
    bool additive{};
    float rotateSpeed{}, pulseSpeed{};
    int blinkInterval{};
    float blinkAlpha{1.f};
    int pulseTicks{}, blinkTicks{};
    float rotation{}, alpha{1.f};
    void Init(StageEffectSpec const& spec, xx::Frame f);
    void Reset(std::mt19937& rng);
    void Advance();
};

struct Game : xx::GameBaseEx {
    static constexpr float cStageW = 800.f;
    static constexpr float cStageH = 600.f;

    RoboAssets assets;

    // --- Audio bank (mirrors Actionscript Sounds.as) ------------------------
    RoboSound sndShoot, sndLaserShoot, sndGrenadeShoot, sndShotgunShoot, sndPulseShoot;
    RoboSound sndExplosion, sndWallHit, sndObjectHit, sndRocketHit, sndRocketShoot;
    RoboSound sndEnemyShoot, sndEnemySpawn, sndGasTankDestroy, sndTrap, sndDoorOpen, sndDoorClose;
    std::array<RoboSound, 39> sndAttack;
    RoboSound sndPickup, sndPickupKey, sndPickupItem, sndPickupWeapon, sndShieldPickup, sndTreasureOpen;
    RoboSound sndInvPickup, sndInvPlace, sndSlide;
    RoboSound sndLevelUp, sndMissionComplete, sndTeleport, sndTextPrint, sndTextPrintLoop;
    RoboSound sndShieldsLow, sndShieldsCritical, sndMedkit, sndExperienceTick;
    std::array<RoboSound, 10> sndQuest;
    std::array<RoboSound, 4> sndAlienTalk;
    RoboSound sndLaserBeam, sndPlayerLaserHit, sndFlameTurretFire;
    std::array<RoboSound, 29> sndPropSounds;
    RoboSound sndIntroTrack, sndMenuTrack, sndDroneBig, sndCavern;
    // Mirrors GameSoundChannel / GameSoundScene("Main") state.
    enum class RoboMusicKind { None, Intro, Menu, Drone };
    RoboMusicKind musicKind{RoboMusicKind::None};
    xx::Shared<xx::SoundSource> musicClip;
    float musicEq{1.f}, musicCurrent{1.f}, musicTarget{1.f};
    int musicFadeMs{}, musicFadeElapsedMs{}, musicStopMs{}, musicStopElapsedMs{};
    bool musicStopping{};
    xx::SoundHandle questVoice{}, textVoice{}, shopVoice{}, cavernHandle{}, inventoryTextVoice{}, expVoice{};
    int inventoryOpenedCount{}, inventoryTextTicks{}, expVoiceUntilMs{}, shieldsLastWarnTick{-1000000};
    xx::SoundHandle fakeAudioHandle{0x40000000};
    bool hudWasOpen{};
    void LoadSoundBank();
    RoboSound* AttackSound(int type, bool missile);
    xx::SoundHandle PlaySfx(RoboSound& snd, int specific = -1);
    void StopVoice(xx::SoundHandle& handle, char const* name);
    void AudioLog(std::string const& event);
    void UpdateAudio(float dt);
    void SetMainMusic(RoboSound& snd, RoboMusicKind kind, int fadeMs, bool loop);
    void DuckMainMusic();
    void FadeOutMainMusic(int ms);
    void PlayShopVoice(int index);
    void StopCommVoice();
    void UpdateCavernAmbient();
    void StepTileTraps();
    void StartPropAmbient();
    void StopPropAmbient();
    RoboScreen screen{ RoboScreen::Title };
    RoboScreen previousScreen{ RoboScreen::Title };
    std::vector<RoboEnemy> enemies;
    std::vector<RoboBullet> bullets;
    std::vector<RoboPickup> pickups;
    struct Drop {
        int x,y;
        XY pos;
        Item item; // 0 cash, -1 shield, positive IDs use the inventory catalog
        XY velocity{};
        float anim{};
        bool tutorial{}; // PickupWeapon.pickMeUp tutorial drop (auto-opens Inventory on pickup)
    };
    std::vector<Drop> drops;
    int dropCount{};
    bool pendingTutorialInventory{};
    void DropLoot(XY pos,int rank,bool crate=false);
    std::set<std::tuple<int,int,int>> roomLoot, broken;
    bool enraged{};
    std::vector<XY> traps;
    void MoveEnemy(RoboEnemy& e,float angle,float distance);
    bool ClearRectangle(int from,int to,bool flying) const;
    std::array<bool,165> walkable{}, flyable{};
    std::array<int,165> nextCell{};
    int roomTicks{};
    struct Controls { XY move, target; bool fire; };
    void StepGame(Controls input);
    bool campaignTest{};
    void RunCampaignTest();
    bool CollectLoot();
    bool AddToBag(Item item);
    int nextEnemyId{};
    std::vector<Tile> tiles;
    std::vector<Block> blocks;
    std::string_view floorGrid;
    std::array<int,165> distanceField;
    int routeOrigin{-1};
    std::set<std::pair<int,int>> unlocked;
    std::array<bool,4> doorLocked{};
    int pitIndex{};
    std::vector<RoboEffect> effects;
    std::vector<RoboParticle> particles;
    std::unordered_map<int, std::vector<RoboFloorMark>> floorMarks;
    std::array<float, 4> doorOpen{};
    bool roomHasRespawn{}, roomHasShip{};
    int teleportDelta = 50;
    std::vector<RoomDecal> roomDecals;
    std::vector<RoboRoomLightState> roomLights;
    std::vector<RoboTileTrap> roomTraps;
    RoboCommWindowState commWindow;
    RoboControlHelpState controlHelp;
    XY respawnPos{}, shipPos{ 200.f, 300.f };
    std::array<int, 8> shipGlowPhase{};
    std::array<int, 4> respawnGlowPhase{};
    std::array<int, 3> shopGlowPhase{};
    std::array<int, 4> weaponShotCount{};
    std::array<RoboText, 16> labels;
    RoboText levelShieldLabel, levelShieldPlus, levelShieldValue;
    RoboText levelDamageLabel, levelDamagePlus, levelDamageValue, levelOkLabel;
    std::array<RoboText, 5> slotLabels;
    // Frontend: original preloader, three-part intro, title effects and menu art.
    std::unordered_map<std::string, xx::Frame> fxFrames;
    std::vector<StageEffect> menuFx, storyFx[3], ship1Fx, ship2Fx;
    std::array<RoboText, 3> titleLabels, titleShadows;
    std::array<RoboText, 3> optionLabels, optionLabelShadows;
    std::array<RoboText, 7> optionButtonLabels, optionButtonShadows;
    std::array<RoboText, 7> creditLabels, creditShadows;
    std::array<RoboText, 6> slotButtonLabels, slotButtonShadows;
    std::array<RoboText, 4> enterNameLabels, enterNameShadows;
    std::array<RoboText, 12> missionButtonLabels, missionButtonShadows;
    std::array<RoboText, 3> missionEpisodeLabels, missionEpisodeShadows;
    RoboText missionTitle, missionTitleShadow;
    std::string enterNameDraft;
    float enterNameTextWidth{};
    int enterNameReturnPage{}, enterNameRevision{};
    int missionsReturnPage{}, currentMission{};
    RoboText skipLabel, skipShadow, storyText, storyShadow, unregisteredLabel;
    RoboLaunchStage launchStage{ RoboLaunchStage::None };
    bool launchEnabled{}, skipIntroRequested{}, stateSpecified{};
    int launchScene{}, launchFromScene{}, launchToScene{};
    bool launchNextActive{};
    float launchTime{}, launchTransTime{}, launchTransActiveAt{}, launchTransTotal{};
    float loadingAlpha{}, loadingProgress{};
    double launchAccum{};
    int storyTicks{}, storyShownChars{ -1 };
    bool menuInitialized{};
    int titleTicks{};
    int menuFromPage{}, menuToPage{}, menuAnimTicks{ 80 };
    int menuPageHover{ -1 };
    int menuTextTicks{ -1 }, menuTextAnim{ -1 }, menuTextFrom{ -1 }, menuTextTo{ -1 };
    int menuTextSlots{ -1 }, slotTextRevision{};
    int menuTextMission{ -1 }, menuTextName{ -1 };
    float menuTextScale{ -1.f };
    float notifierX{ 976.f };
    int titleHoverBtn{ -1 };
    bool soundOn{ true }, detailHigh{ true };
    bool skipHover{};
    double menuAccum{};
    bool chinese{};
    bool headless{};
    bool resetSaveRequested{};
    int requestedSaveSlot{-1}, requestedWeapon{-1};
    std::string requestedLoadout;
    std::string testInstance;
    float enemyDensity{1.f};
    int requestedEpisode{-1};
    int requestedRoomX{}, requestedRoomY{};
    bool requestedRoom{};
    bool mousePrev{}, awaitRelease{}, verifyRooms{};
    void VerifyRooms();
    bool started{};
    bool musicOn{ true };
    int level{ 1 };
    int score{}, credits{ 0 }, keys{};
    int totalKills{}; // Profile "totalkills": lifetime kills shown in stats and the End scene.
    int endCash{}, endKills{}; // Slot totals snapshotted when the End scene opens.
    float shield{1.f}, experience{};
    int xp{}, queuedXP{}, levelPause{};
    int levelUpTicks{}, levelUpShieldCount{}, levelUpDamageCount{};
    int XPForLevel() const { return 500*level*(level+1); }
    void UpdateExperience();
    void CheckLevelUp();
    void ConfirmLevelUp();
    int episode{}, roomX{}, roomY{};
    bool roomCleared{};
    std::array<bool, 4> roomDoorOpen{};
    std::vector<XY> roomCoords;
    struct MapCell {
        XY pos;      // cell center (stage coordinates)
        XY leftTop;  // cell top-left (stage coordinates)
        int x,y;
        bool visited{}, portal{}, shopPortal{}, goal{}, complete{}, here{};
    };
    std::vector<MapCell> mapCells;
    XY mapGridOrigin{};
    void LayoutMap();
    static constexpr int bagStart=8, stockStart=36, slotCount=64;
    std::array<Item,slotCount> gear{};
    std::array<XY,slotCount> slotPos{};
    std::array<XY,4> muzzle{};
    int dragSlot{-1}, hoverSlot{-1}, stockTicks{}, gameTicks{}, noticeTicks{};
    std::string notice;
    // Original RewardText / PickupText objects (TextLayer and Floor layers).
    std::vector<RoboRewardText> rewardTexts;
    std::vector<RoboPickupText> pickupTexts;
    void AddRewardText(std::string text, xx::RGBA8 color={0,253,253,255}, XY pos={400,300}, int delay=0, int extraLife=0);
    void AddPickupText(std::string text, xx::RGBA8 color={0,253,253,255}, XY pos={400,300});
    // GameLevel ambushRoom / hasHadTrap and the GameLevel.pickupValid per-level limits.
    bool ambushActive{};
    int ambushProgress{};
    bool hasHadTrap{}, hadWeaponPickup{}, hadItemPickup{};
    void StepAmbush();
    bool CanCreateTrap() const;
    // GameObjectBase.falling / MainScene death sequence and RespawnPoint bookkeeping.
    int playerFalling{};
    XY playerFallStart{};
    bool dying{};
    int deathTicks{};
    int spawnRoomX{-1000}, spawnRoomY{-1000};
    bool respawnSeek{};
    bool PlayerOverPit() const;
    void StartPlayerDeath();
    void FinishDeath();
    void ReclaimRoom(int x, int y);
    bool IsStartRoom(int x, int y) const;
    // Original PlayerBase help flags and the per-episode visited rooms that drive
    // the pulsing HUD button glow and the Map teleport targets.
    bool inventoryHelp{}, mapHelp{}, shopHelp{}, teleportHelp{};
    int roomsExplored{};
    std::set<std::pair<int,int>> visited;
    // HUDDisplay animation state (shared by Map/Inventory/Shop/Pause/Help).
    int uiTicks{};
    std::string uiSpeech;
    int mapTeleportCell{-1}, mapTeleportProgress{};
    // HUDDisplay shared geometry (stage coordinates).
    static constexpr XY hudOkCenter{400.5f,568.5f};
    static constexpr XY hudButtonSize{161.f,41.f};
    static constexpr XY pauseQuitCenter{400.5f,303.5f};
    static constexpr XY pauseContinueCenter{400.5f,364.5f};
    static constexpr XY pauseButtonSize{153.f,43.f};
    static constexpr XY helpOkCenter{286.5f,287.5f};
    // Inventory / Shop panel placement measured from the original SWF.
    static constexpr XY invPanelCenter{400.f,344.f};
    static constexpr XY invStatsTopLeft{110.f,149.f};
    static constexpr XY invWeaponsTopLeft{111.f,307.f};
    static constexpr XY invDescriptTopLeft{393.f,152.f};
    static constexpr XY invTitleTopLeft{395.f,359.f};
    static constexpr XY invBagTopLeft{394.f,370.f};
    static constexpr XY shopDescriptTopLeft{103.f,149.f};
    static constexpr XY shopWeaponsTopLeft{104.f,307.f};
    static constexpr XY shopSaleTopLeft{395.f,153.f};
    static constexpr XY shopStockTopLeft{394.f,164.f};
    static constexpr XY shopTitleTopLeft{395.f,357.f};
    static constexpr XY shopBagTopLeft{394.f,368.f};
    static constexpr int invCellStep=42;
    void TriggerHelp();
    void EnterHudScreen(RoboScreen target);
    void CloseInventoryScreen();
    void SetHudSpeech(std::string text);
    void DrawCombatActors();
    void DrawHudScreen();
    void DrawHudBars();
    void DrawHudBackdrop();
    void DrawHudButtons();
    void DrawEnemyHealthBar();
    XY cursor{}, shopPos{}, shuttlePos{};
    bool shopReady{}, completed{};
    double tickRemainder{};
    int finalWave{}, lastMedkit{-101};
    std::set<std::pair<int,int>> cleared, objectives;
    std::set<std::tuple<int,int,int>> collected;
    std::mt19937 rng{std::random_device{}()};
    int Roll(int lo,int hi) { return std::uniform_int_distribution<int>(lo,hi)(rng); }
    void LoadInventoryAssets();
    void LayoutSlots(bool shop);
    Item GenerateItem(bool shop, bool rare=false, bool upgrade=false);
    void OpenShop();
    void UpdateInventory(bool click);
    void RefreshInventory();
    void MoveItem(int from,int to);
    void QuickEquip(int family);
    int Bonus(int id) const;
    void HitPlayer(float damage, XY origin);
    float Capacity() const { return 100.f+10*(level-1); }
    void UpdateMission();
    int GoalQuota() const;
    std::string ObjectiveText() const;
    void NextMission();
    void ApplyDifficulty();
    void SetToughness(RoboEnemy& e,int difficulty);
    void Attack(RoboEnemy& e,float angle,float dist);
    int VerifyCombat(std::ostream& report);
    int saveSlot{};
    std::array<bool,5> occupied{};
    std::array<RoboText,5> editLabels, deleteLabels;
    RoboText acceptLabel, cancelLabel, saveErrorLabel;
    RoboText hudLabel, hudShadow;
    bool slotsDirty{true}, saveError{}, traceInput{};
    bool autoplayCheat{};
    int crashTestAfter{-1}, deviceLossAfter{-1};
    std::string startupProbe;
    int probeFrame{};
    bool probeNoSdf{}, probeNoText{}, probeNoImages{}, probeClearOnly{};
    void ProbeStage(std::string_view stage);
    void Delay() override;
    void LoadGraphicsAssets();
    int autoplayDoorCursor{};
    float simulationSpeed{1.f};
    std::string traceLast;
    uint32_t traceFileCounter{};
    std::string traceFileScreen;
    uint32_t traceBufferedLines{};
    xx::LogChannel traceChannel{};
    void TraceState();
    void RefreshSlots();
    void LeaveGame();
    bool editingSaveName{};
    bool deleteConfirm{};
    std::string saveName;
    std::string saveNameDraft;
    std::filesystem::path saveRoot;
    std::filesystem::path savePath;
    XY player{ 400.f, 300.f };
    XY aim{ 400.f, 300.f };
    float playerRotation{}, legRotation{}, legTarget{}, bodyRotation{};
    int stride{}, playerFlash{};
    XY playerVelocity{}, legPosition{};
    std::array<int,4> recoil{};
    std::array<XY,4> gunPositions{};
    void UpdatePlayerMotion(XY move);
    double runSeconds{};
    double runStartTime{};
    float lastScale{};

    void Init() override;
    void GfxInit() override;
    void Update() override;
    void Draw() override;
    void OnExit() override;
    void OnFocus(bool focused_) override;

    XY StageOrigin() const;
    XY StageToWorld(XY p) const;
    XY WorldToStage(XY p) const;
    void DrawFrameStage(xx::Frame& f, XY p, XY anchor = { .5f, .5f }, XY s = { 1.f, 1.f }, xx::RGBA8 c = xx::RGBA8_White, float rot = 0.f);
    void DrawRectStage(XY p, XY size, xx::RGBA8 c, float radius = 0.f, float border = 0.f, xx::RGBA8 borderColor = {});
    void DrawText(RoboText& text, std::string_view value, XY p, float size, xx::RGBA8 color, XY anchor = { 0.f, .5f });
    void RefreshTextLayout();
    void RefreshDynamicText();
    void BeginGame();
    void ResetGame();
    void LoadCombatAssets();
    void DrawCombat();
    void DrawCombatOverlay();
    int RoomMarkKey() const { return roomX * 1000 + roomY; }
    std::vector<int> EmitParticles(std::string_view name, XY pos, float rotationOffset, int defaultLayer);
    void AdvanceParticle(RoboParticle& p);
    bool FloorCellExists(XY p) const;
    void BakeFloorMark(RoboParticle const& p);
    void MarkExplosion(XY center);
    void DoShrapnel(int count, float r, float g, float b, XY pos, float baseAngle = -9999.f);
    void StepParticles();
    void DrawParticleLayer(int layer);
    void DrawFloorMarks();
    void DrawRoomDecals(bool freeDecals);
    void DrawRoomLights();
    void StepRoomLights();
    void StartCommWindow();
    void SkipCommWindow();
    void StepCommWindow();
    void DrawCommWindow();
    void DrawControlHelp();
    void StepCombat(float dt);
    void UpdateEnemy(RoboEnemy& e, float dt);
    void Shoot(RoboEnemy& e, float angle, float side=0, float forward=0, float speed=1, bool missile=false, bool rear=false);
    void HitEnemy(RoboEnemy& enemy, RoboBullet const& shot);
    void DamageBlock(Block& b, int amount);
    void Blast(XY pos, float radius, float damage, bool enemy);
    void RefreshDoors();
    void BuildRoutes();
    XY FreePosition(XY p, float radius, bool flying = false) const;
    Block* BlockAt(XY p, float radius);
    void SpawnEnemy(RoboEnemy::Kind kind, XY pos, int originalType = 0, int toughness = 0, bool shouldTeleport = false);
    void UpdateMounts();
    void FirePlayer();
    void UpdateGame(float dt);
    void UpdateScreenInput();
    bool HitButton(XY p, XY size) const;
    void SelectSaveSlot(int slot);
    std::filesystem::path SaveSlotPath(int slot) const;
    std::string SaveSlotSummary(int slot) const;
    void BuildEpisodeMap();
    void EnterRoom(int x, int y, int fromDirection = -1);
    void EnterAdjacentRoom(int direction);
    RoboRoomDef const* FindRoom(int x, int y) const;
    bool HasAdjacentRoom(int direction) const;
    void SaveGame();
    std::string SerializeProgress() const;
    void LoadSave();
    void ResetSave();
    void BeginSaveNameEdit();
    void CommitSaveNameEdit();
    void CancelSaveNameEdit();
    std::string ReadSaveName(int slot) const;
    std::string ProfileLabel(int slot, std::string const& name) const;
    bool IsSolidAt(XY p, float radius, bool flying = false, bool pitsSolid = true) const;
    void MoveActor(XY& p, XY delta, float radius, bool flying = false, bool pitsSolid = true);
    xx::Frame LoadFrame(std::string_view name);
    xx::Shared<xx::SoundSource> LoadSound(std::string_view name, bool looping = false);
    xx::Shared<xx::BMFont> LoadBMFont(std::string_view name);
    xx::Frame& FxFrame(std::string_view name);
    void LoadFrontendAssets();
    void BuildStageEffects();
    void ResetEffects(std::vector<StageEffect>& effects);
    void StartLaunchFlow();
    void StartStoryScene(int scene, bool playMusic);
    void StartTitleMenu();
    void SkipLaunchToTitle();
    void StepLaunch(float dt);
    void StepStoryTick(int scene);
    void StepMenuTick();
    void UpdateLaunchInput();
    void UpdateMenuHover();
    void UpdateMenuPageInput(bool click);
    void UpdateSaveSlotsInput(bool click);
    void GoMenuPage(RoboScreen target);
    void StartMission(int mission);
    bool AnyProfileExists() const;
    int ReadCurrentMission(int slot) const;
    void ReadSaveTotals(int slot, int& cash, int& kills) const;
    void CreateProfileWithName(int slot, std::string const& name);
    void LoadPrefs();
    void SavePrefs() const;
    void ApplyPrefs();
    float MenuSlideOffset(int page, float dx) const;
    float MenuSlideOffsetY(int page, float dy) const;
    void RefreshMenuText();
    void RefreshStoryText();
    void AdvanceStoryText(int scene, int chars);
    int StoryDurationTicks(int scene) const { return scene == 3 ? 560 : 700; }
    void DrawStageEffectList(std::vector<StageEffect>& effects, XY offset = {}, float alpha = 1.f, bool applyMenuLod = false);
    void DrawBlackOverlay(float alpha);
    void DrawStageCorners();
    void DrawLoading();
    void DrawIntroScene(int scene, float overlay = 0.f);
    void DrawTitleScene(bool controls);
    void DrawTitleButton(int index, XY topLeft);
    void DrawMenuButtonVisual(XY center, bool overImage, bool selectedGlow, bool hoverGlow, bool down);
    void DrawMenuItems();
};

extern Game gg;

inline char const* Tr(char const* en, char const* zh) {
    return gg.chinese ? zh : en;
}

template<typename... Args>
std::string TrFmt(std::format_string<Args...> en, std::format_string<Args...> zh, Args&&... args) {
    return std::format(gg.chinese ? zh : en, std::forward<Args>(args)...);
}

// Keep the original typewriter clock, but never expose a partial UTF-8 character.
inline std::string_view TypedPrefix(std::string_view text, size_t bytes) {
    if (bytes >= text.size()) return text;
    while (bytes && (static_cast<unsigned char>(text[bytes]) & 0xc0) == 0x80) --bytes;
    return text.substr(0, bytes);
}

struct RoboLine {
    std::string_view en, zh;
    std::string_view Get() const { return gg.chinese ? zh : en; }
    // The English reveal duration also controls the voice and teleport gate.
    std::string_view Typed(int step) const {
        auto text = Get();
        return TypedPrefix(text, text.size() * std::clamp(step, 0, int(en.size())) / en.size());
    }
};
