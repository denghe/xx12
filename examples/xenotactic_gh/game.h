#pragma once
#include "pch.h"

enum class TowerKind : int32_t {
	Wall = 0,
	Vulcan,
	Plasma,
	Sam,
	Dca,
	Freeze,
	Sonic,
	Count
};

struct TowerLevelStats {
	int32_t cost;       // build cost for level 0, upgrade cost for level 1..4
	float range;        // stage pixels (0 for wall)
	float fireDelay;    // seconds between shots
	float damage;
	float splash;       // stage pixels (0 = single target)
	float slowFactor;   // 0..1 remaining speed multiplier (1 = no slow)
	float slowDur;      // seconds
};

struct TowerDef {
	TowerKind kind;
	char const* name;       // panel title
	char const* shortDesc;  // panel description (pre-wrapped with '\n')
	bool hitsGround;
	bool hitsAir;
	char const* speedName;  // panel SPEED: text
	std::array<TowerLevelStats, 5> lv;
};

struct GridRect {
	int32_t c0, r0, c1, r1; // inclusive
};

struct MissionDef {
	int32_t id;           // 1..6
	char const* title;    // "MISSION 1"
	char const* difficulty;
	int32_t alienLines;   // 1 or 2
	int32_t mapIdx;       // 0..3 (map_1..map_4)
	bool dualGate;        // left->right AND top->bottom
	int32_t startGold;
	int32_t maxHealth;
	int32_t totalWaves;
	float hpMult;
	xx::RGBA8 tint;       // subtle map lighting tint
	std::vector<GridRect> obstacles;
};

struct XenoAssets {
	xx::Frame bgTitle;
	xx::Frame bgMenu;
	xx::Frame bgHelp;
	xx::Frame hudOverlay;
	std::array<xx::Frame, 4> maps{};
	std::array<xx::Frame, 6> missionCards{};

	xx::Frame hpEmpty;
	xx::Frame hpFull;

	xx::Frame wall;
	xx::Frame vulcanBase;
	xx::Frame vulcanGun;
	xx::Frame muzzleFlash;
	xx::Frame plasma;
	xx::Frame sam;
	xx::Frame dca;
	xx::Frame sonic;
	std::array<xx::Frame, 7> fans{};

	xx::Frame missile;
	std::array<xx::Frame, 2> plasmaBalls{};
	std::array<xx::Frame, 3> iceFx{};
	std::array<xx::Frame, 12> sonicFx{};
	std::array<xx::Frame, 12> bloodFx{};
	std::array<xx::Frame, 10> boomFx{};

	// 15 enemy types, 3 frames for 0..2, 4 frames for 3..14
	std::array<std::vector<xx::Frame>, 15> enemies{};

	// Sound effects (Ogg Opus 48 kHz)
	xx::Shared<xx::SoundSource> bgmMain;
	xx::Shared<xx::SoundSource> bgmMenu;
	xx::Shared<xx::SoundSource> sndHover;
	xx::Shared<xx::SoundSource> sndClick;
	xx::Shared<xx::SoundSource> sndError;
	xx::Shared<xx::SoundSource> sndBuild;
	xx::Shared<xx::SoundSource> sndSell;
	xx::Shared<xx::SoundSource> sndVulcan;
	xx::Shared<xx::SoundSource> sndMissile;
	xx::Shared<xx::SoundSource> sndPlasma;
	xx::Shared<xx::SoundSource> sndFreeze;
	xx::Shared<xx::SoundSource> sndSonic;
	xx::Shared<xx::SoundSource> sndBoom;
	xx::Shared<xx::SoundSource> sndSplat;
	xx::Shared<xx::SoundSource> sndWave;
	xx::Shared<xx::SoundSource> sndHitBase;
};

struct Game : xx::GameBaseEx {
	static constexpr float cStageW{ 672.f };
	static constexpr float cStageH{ 504.f };

	// Exact pixel-verified sub-grid (every tower is 2x2 sub-cells = 32x32 px)
	static constexpr float cGridX{ 17.f };
	static constexpr float cGridY{ 73.f };
	static constexpr float cSubCell{ 16.f };
	static constexpr int32_t cCols{ 27 };
	static constexpr int32_t cRows{ 23 };

	static constexpr int32_t cGateLRRow0{ 7 };
	static constexpr int32_t cGateLRRow1{ 15 };
	static constexpr int32_t cGateTBCol0{ 9 };
	static constexpr int32_t cGateTBCol1{ 17 };

	XenoAssets assets;
	std::array<TowerDef, (size_t)TowerKind::Count> towerDefs{};
	std::array<MissionDef, 6> missions{};

	bool soundOn{ true };
	bool headless{};
	int32_t autoStartMission{ -1 };
	int32_t autoStartScreen{ 0 }; // 0=title, 1=missions, 2=help
	int32_t debugSlot{ -1 };      // screenshot helper: preselect a build slot
	float debugHoverX{ -1.f };
	float debugHoverY{ -1.f };
	bool debugStartWave{};        // screenshot helper: auto start the first wave
	int32_t debugPlaceC{ -1 };
	int32_t debugPlaceR{ -1 };
	std::string capturePath;
	bool captureDone{};
	bool sizeOverridden{};
	int32_t currentMission{ 0 };
	int32_t unlockedMissions{ 1 };   // how many missions are playable (first one always unlocked)
	int32_t highScore{ 0 };
	double runSeconds{};
	float runStartTime{};
	bool runClockStarted{};

	void Init() override;
	void GfxInit() override;
	void Update() override;
	void Draw() override;
	void OnExit() override;

	void InitTables();

	void PlaySfx(xx::Shared<xx::SoundSource> const& s, float vol = 0.7f);
	void PlayBgm(xx::Shared<xx::SoundSource> const& s, float vol = 0.35f);
	void StopBgm();
	void ToggleSound();
	void SaveHighScore();
	void LoadHighScore();
	bool IsMissionUnlocked(int32_t idx) const { return idx >= 0 && idx < unlockedMissions; }
	void UnlockNextMission();

	static XY StageOrigin();
	static XY StageToWorld(float sx, float sy);
	static XY WorldToStage(XY wp);

	void DrawRectStage(float x, float y, float w, float h, xx::RGBA8 col, float radius = 0.f, float border = 0.f, xx::RGBA8 borderCol = {}, XY anchor = { 0.f, 0.f });
	void DrawFrameStage(xx::Frame& f, float x, float y, XY anchor = { 0.f, 0.f }, XY scale = { 1.f, 1.f }, xx::RGBA8 col = xx::RGBA8_White, float rot = 0.f, xx::RGBA8 addCol = {});
	void DrawRingStage(float cx, float cy, float radius, float innerRatio, xx::RGBA8 col, float dashCount = 0.f, float innerFillAlpha = 0.f, float rot = 0.f);
	void DrawLineStage(float x0, float y0, float x1, float y1, float thickness, xx::RGBA8 col);

	void StartMission(int32_t idx);
	TowerDef const& GetTowerDef(TowerKind k) const { return towerDefs[(size_t)k]; }
};

extern Game gg;
