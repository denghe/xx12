#pragma once
#include "pch.h"
#include "game.h"

struct ScenePlay : xx::SceneBase {
	static constexpr int32_t cInfDist{ 1000000 };
	// The HUD/map art extracted from the SWF sits 10px above where the original renders it.
	static constexpr float cHudShiftY{ 10.f };

	struct Tower {
		int32_t id{};
		TowerKind kind{ TowerKind::Wall };
		int32_t c{}, r{};         // top-left of 2x2 sub-cell footprint
		int32_t level{ 0 };       // 0..4
		int32_t invested{ 0 };    // total gold spent
		float cooldown{ 0.f };
		float angle{ 0.f };       // radians
		float muzzleTimer{ 0.f };
		float fanAnim{ 0.f };
		float pulseRing{ 0.f };   // for Freeze/Sonic ring visual
		float pulseAlpha{ 0.f };
		XY Center() const {
			return {
				Game::cGridX + (c + 1.f) * Game::cSubCell,
				Game::cGridY + (r + 1.f) * Game::cSubCell
			};
		}
	};

	struct Enemy {
		int32_t id{};
		int32_t type{ 0 };        // 0..14 (14 = air gunship)
		bool isAir{};
		bool isBoss{};
		bool fromTop{};           // true: top->bottom, false: left->right
		XY pos{};
		float angle{ 0.f };
		float hp{};
		float maxHp{};
		float baseSpeed{};
		int32_t reward{};
		int32_t scoreVal{};
		int32_t lifeCost{ 1 };
		float slowMult{ 1.f };
		float slowTimer{ 0.f };
		float animTimer{ 0.f };
		float hitFlash{ 0.f };
		float visualScale{ 1.f };
	};

	struct Projectile {
		enum class Kind : int32_t { Bullet, Plasma, Missile, AaMissile };
		Kind kind{ Kind::Bullet };
		XY pos{};
		XY vel{};
		float angle{ 0.f };
		float speed{ 240.f };
		float damage{};
		float splash{};
		int32_t targetId{ -1 };
		XY lastTargetPos{};
		float life{ 2.5f };
		float smokeTimer{ 0.f };
	};

	struct Effect {
		enum class Kind : int32_t { Blood, Boom, Sonic, Ice, Smoke };
		Kind kind{ Kind::Boom };
		XY pos{};
		float age{};
		float duration{ 0.4f };
		float scale{ 1.f };
	};

	struct FloatText {
		xx::BMText text;
		XY pos{};
		float age{};
		float duration{ 0.85f };
		xx::RGBA8 baseColor{ 255, 225, 90, 255 };
	};

	struct SpawnItem {
		int32_t type{};
		bool isAir{};
		bool isBoss{};
		bool fromTop{};
		float hp{};
		float speed{};
		int32_t reward{};
		int32_t scoreVal{};
		int32_t lifeCost{ 1 };
		float scale{ 1.f };
	};

	enum class Phase : int32_t {
		Prep = 0,     // before wave 1 starts
		Playing,
		Victory,
		GameOver,
	};

	MissionDef mission{};
	Phase phase{ Phase::Prep };
	bool paused{ false };
	bool fastMode{ false };

	int32_t gold{ 19 };
	int32_t health{ 20 };
	int32_t maxHealth{ 20 };
	int32_t score{ 0 };
	int32_t wave{ 0 };         // current wave number (1-based once started)
	int32_t kills{ 0 };
	float waveTimer{ 0.f };    // countdown to next wave auto-start
	float spawnTimer{ 0.f };
	int32_t nextTowerId{ 1 };
	int32_t nextEnemyId{ 1 };
	float sfxCooldownVulcan{};
	float sfxCooldownBoom{};
	float sfxCooldownSplat{};
	float animClock{};
	float screenShake{};

	// Grid: 0 = empty, -1 = static obstacle, >0 = towerId
	std::array<std::array<int32_t, Game::cCols>, Game::cRows> grid{};
	std::array<std::array<int32_t, Game::cCols>, Game::cRows> distRight{};
	std::array<std::array<int32_t, Game::cCols>, Game::cRows> distBottom{};

	std::vector<Tower> towers;
	std::vector<Enemy> enemies;
	std::vector<Projectile> projectiles;
	std::vector<Effect> effects;
	std::vector<FloatText> floatTexts;
	std::vector<SpawnItem> spawnQueue;

	// Selection / Build state
	std::optional<TowerKind> buildKind;
	int32_t selectedTowerId{ -1 };
	int32_t hoverSlot{ -1 };
	int32_t hoverC{ -1 };
	int32_t hoverR{ -1 };
	bool hoverValid{ false };
	bool hoverInGrid{ false };
	bool sidebarDirty{ true };
	bool hudDirty{ true };

	// HUD button hover flags (buttons are baked into hud_overlay.png).
	bool hoverStart{}, hoverSend{}, hoverQuit{}, hoverMute{};

	// Cached BMTexts (updated in Update / setters, never in Draw)
	xx::BMText txtHealth;
	xx::BMText txtGold;
	xx::BMText txtScore;
	xx::BMText txtTime;
	xx::BMText txtLevel;
	xx::BMText txtStartLabel;
	xx::BMText txtSendLabel;
	xx::BMText txtQuitLabel;
	xx::BMText txtMuteLabel;

	xx::BMText txtInfoTitle;
	xx::BMText txtInfoDesc1;
	xx::BMText txtInfoDesc2;
	xx::BMText txtInfoDesc3;
	xx::BMText txtInfoCost;
	xx::BMText txtInfoRange;
	xx::BMText txtInfoSpeed;
	xx::BMText txtInfoDamage;

	xx::BMText txtUpgCost;
	xx::BMText txtUpgRange;
	xx::BMText txtUpgSpeed;
	xx::BMText txtUpgDamage;
	xx::BMText txtUpgTitle;
	xx::BMText txtSellLabel;
	xx::BMText txtSellValue;
	xx::BMText txtUpgradeLabel;

	xx::BMText txtOverlayTitle;
	xx::BMText txtOverlayStats;

	// Track last displayed HUD integers to avoid rebuilding text every frame
	int32_t lastGold{ -1 }, lastScore{ -1 }, lastWave{ -1 }, lastSec{ -1 }, lastHealth{ -1 };
	Phase lastPhase{ Phase::Prep };

	bool mouseLeftPrev{};
	bool mouseRightPrev{};
	std::array<bool, GLFW_KEY_LAST + 1> keyPrev{};
	bool KeyJustPressed(int key);

	void Init();
	void Update() override;
	void Draw() override;
	void OnResize(bool modeChanged_) override;

	void ResetGame();
	void RebuildUI();
	void SyncHudTexts();
	void SyncSidebarTexts();
	void SyncOverlayTexts();
	void SpawnFloatText(XY pos, std::string const& s, xx::RGBA8 col);

	// Grid & BFS pathfinding
	bool IsInsideGrid(int32_t c, int32_t r) const { return c >= 0 && c < Game::cCols && r >= 0 && r < Game::cRows; }
	void RecomputeFlowFields();
	void ComputeBfsTo(bool toBottom, std::array<std::array<int32_t, Game::cCols>, Game::cRows>& dist, int32_t blockC = -1, int32_t blockR = -1) const;
	bool CanPlaceTowerAt(int32_t c, int32_t r, TowerKind kind) const;

	// Actions
	Tower* FindTowerById(int32_t id);
	Tower const* FindTowerById(int32_t id) const;
	Enemy* FindEnemyById(int32_t id);
	void TryPlaceTower(int32_t c, int32_t r);
	void SelectTower(int32_t id);
	void SellSelected();
	void UpgradeSelected();
	void TriggerNextWave();
	void QueueWave(int32_t w);
	void HandleMouse();
	void HandleKeys();

	// Simulation ticks
	void StepSim(float dt);
	void StepSpawning(float dt);
	void StepEnemies(float dt);
	void StepTowers(float dt);
	void StepProjectiles(float dt);
	void StepEffects(float dt);
	void DamageEnemy(Enemy& e, float dmg);
	void ApplyAreaDamage(XY center, float radius, float dmg, bool hitsAir, float slowFactor = 1.f, float slowDur = 0.f);

	static void GetBuildSlotRect(int32_t idx, float& x, float& y, float& w, float& h);
	static bool HitTestRect(XY p, float x, float y, float w, float h);
	static void GetHudButtonRect(int32_t idx, float& x, float& y, float& w, float& h);
	void DrawTowerSprite(Tower const& t);
};
