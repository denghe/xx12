#pragma once
#include "pch.h"
#include "room_data.h"
#include "xx_log.h"
#include <set>

struct RoboAssets {
    xx::Frame menu, logo, story1, story2, story3, walls, riot, levelFrame, levelOK;
    xx::Frame floor, shop, chassis, chest, shuttle, complete, beam, cashDrop, cashSmall, cashHeavy, shieldDrop;
    xx::Frame uncommonGlow, rareGlow, levelStar, levelStar2;
    std::array<xx::Frame,6> playerHead;
    std::array<xx::Frame,20> playerLegs;
    xx::Shared<xx::SoundSource> levelSound;
    std::array<xx::Frame,22> icons, guns, projectiles;
    std::array<xx::Shared<xx::SoundSource>,5> fireSounds;
    xx::Shared<xx::SoundSource> pickupSound, placeSound, winSound, rocketSound;
    std::array<xx::Frame, 17> tiles;
    std::array<xx::Shared<xx::SoundSource>,39> attackSounds;
    xx::Shared<xx::SoundSource> spawnSound, gasSound;
    std::array<xx::Frame, 29> props;
    std::array<xx::Frame, 5> pits;
    std::array<std::vector<xx::Frame>, 39> bodies, shots;
    std::vector<xx::Frame> legs, ring, smoke, trail;
    xx::Frame flash, flame, glow, light, turretBase;
    xx::Frame enemyBullet, door, invButton, mapButton, menuButton;
    xx::Frame shield, xp, inventory, controls, mapRoom, mapComplete, mapGoal, mapHere, mapHidden, mapShop, mapPortal;
    xx::Shared<xx::SoundSource> explosion, enemyShoot, menuMusic;
};

enum class RoboScreen { Title, Story, Help, Credits, SaveSlots, Game, Map, Inventory, Paused, GameOver, Shop, Complete, LevelUp };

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
};

struct Tile {
    XY pos;
    int frame;
    xx::Frame base;
};

// BMText is single-line. Split while laying out so DrawCached only submits quads.
struct RoboText {
    std::array<xx::BMText,8> lines;
    int count{};
    void SetEx(xx::Shared<xx::BMFont> font, std::string_view text, XY pos, float size, xx::RGBA8 color, XY anchor);
    void DrawCached() const {
        for (int i=0; i<count; ++i) lines[i].DrawCached();
    }
};

struct Game : xx::GameBaseEx {
    static constexpr float cStageW = 800.f;
    static constexpr float cStageH = 600.f;

    RoboAssets assets;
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
    };
    std::vector<Drop> drops;
    int dropCount{};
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
    RoboText titleText, subtitleText, hudText, helpText, overlayText, creditsText;
    std::array<RoboText, 16> labels;
    std::array<RoboText, 5> slotLabels;
    bool headless{};
    bool resetSaveRequested{};
    int requestedSaveSlot{-1}, requestedWeapon{-1};
    std::string requestedLoadout;
    std::string testInstance;
    // AMD's DxcCache has a ten-slot shared-directory limit on the tested driver.
    // Give every process a private cache directory by default.
    bool isolatedAmdCache{true};
    Microsoft::WRL::ComPtr<ID3D12Device> diagnosticDevice;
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
        XY pos;
        int x,y;
        bool portal;
        xx::Frame base, marker;
    };
    std::vector<MapCell> mapCells;
    XY mapScale{};
    void LayoutMap();
    static constexpr int bagStart=8, stockStart=36, slotCount=64;
    std::array<Item,slotCount> gear{};
    std::array<XY,slotCount> slotPos{};
    std::array<XY,4> muzzle{};
    int dragSlot{-1}, hoverSlot{-1}, stockTicks{}, gameTicks{}, noticeTicks{};
    std::string notice;
    XY cursor{}, shopPos{}, shuttlePos{};
    bool shopReady{}, completed{};
    double tickRemainder{};
    int finalWave{}, lastMedkit{-101};
    std::set<std::pair<int,int>> cleared, objectives;
    std::set<std::tuple<int,int,int>> collected;
    std::mt19937 rng{std::random_device{}()};
    int Roll(int lo,int hi) { return std::uniform_int_distribution<int>(lo,hi)(rng); }
    void LoadInventoryAssets();
    Item GenerateItem(bool shop, bool rare=false, bool upgrade=false);
    void OpenShop();
    void UpdateInventory(bool click);
    void RefreshInventory();
    void DrawInventory();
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
    bool slotsDirty{true}, saveError{}, traceInput{};
    bool autoplayCheat{};
    int crashTestAfter{-1}, deviceLossAfter{-1};
    bool restoringGraphics{};
    std::string startupProbe;
    int probeFrame{};
    bool probeNoSdf{}, probeNoText{}, probeNoImages{}, probeClearOnly{};
    void ProbeStage(std::string_view stage);
    void Delay() override;
    void RecordRecovery(std::string_view event, HRESULT reason = S_OK) const;
    bool OnDeviceLost(HRESULT reason) override;
    void OnDeviceRestored() override;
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
    void SpawnEnemy(RoboEnemy::Kind kind, XY pos, int originalType = 0, int toughness = 0);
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
    bool IsSolidAt(XY p, float radius, bool flying = false) const;
    void MoveActor(XY& p, XY delta, float radius, bool flying = false);
    xx::Frame LoadFrame(std::string_view name);
    xx::Shared<xx::SoundSource> LoadSound(std::string_view name, bool looping = false);
};

extern Game gg;
