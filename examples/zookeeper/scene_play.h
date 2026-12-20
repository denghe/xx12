#pragma once
#include "pch.h"

struct ZooTile {
	int32_t kind{};      // 0 = empty, 1..8 = animal, 9 = special bomb
	float ox{}, oy{};    // visual offset in pixels (used for swap & falling)
	float fallSpeed{};
	float blinkTimer{};
	float blinkDur{};
	bool mad{};
	bool matched{};
	bool vanishing{};
};

struct ScorePopup {
	float x{}, y{};
	float life{};
	float maxLife{ 0.9f };
	int32_t value{};
	xx::RGBA8 color{};
	xx::BMText text;
};

struct ScenePlay : xx::SceneBase {
	enum class State {
		Playing,
		Swapping,
		SwapBack,
		Vanishing,
		Falling,
		LevelUpBanner,
		NoMoreBanner,
		Paused,
		QuitConfirm,
		GameOver,
	};

	static constexpr int32_t N = Game::cBoardN;

	ZooTile board[N][N]{};
	State state{ State::Playing };
	float stateTimer{};

	int32_t level{ 1 };
	int32_t lvupnum{ 3 };
	int32_t score{ 0 };
	int32_t chain{ 0 };
	int32_t vcheck[9]{};     // captured count per animal (1..8)
	int32_t remainOne{ 0 };  // 0 = none, 1..8 = last animal needed
	bool remainWarned{};

	float timerPct{ 50.f };  // 0..100
	float ftimeSec{ 50.f };  // seconds for 100%
	float lowTimeTick{};
	bool lowTimeWarn{};

	bool hasSel{};
	int32_t selX{}, selY{};
	bool dragging{};
	int32_t dragX{}, dragY{};
	XY dragStart{};

	int32_t swapX1{}, swapY1{}, swapX2{}, swapY2{};
	bool isBomSwap{};
	int32_t bomTargetKind{};

	float animTime{};
	bool mouseDownPrev{};
	std::array<bool, GLFW_KEY_LAST + 1> keyPrev{};

	std::vector<ScorePopup> popups;

	// Precomputed HUD texts (never mutated in Draw)
	xx::BMText txtScore;
	xx::BMText txtLevel;
	xx::BMText txtQuota[9];
	xx::BMText txtBanner;
	xx::BMText txtOverlayTitle;
	std::vector<xx::BMText> txtOverlayLines;

	std::mt19937 rng{ std::random_device{}() };

	void Init();
	void Update() override;
	void Draw() override;
	void OnResize(bool modeChanged_) override;

private:
	int32_t ActiveAnimalCount() const { return level < 7 ? 7 : 8; }
	int32_t RandomKind();
	void StartNewGame();
	void InitBoard(bool dropIn);
	void RebuildUI();
	void RefreshHudTexts();
	void RefreshOverlayTexts();
	void AddPopup(int32_t x, int32_t y, int32_t value, int32_t tier);

	bool FindMatches(bool markOnly);
	bool HasValidMove() const;
	bool CheckSwapCreatesMatch(int32_t x1, int32_t y1, int32_t x2, int32_t y2) const;
	void BeginSwap(int32_t x1, int32_t y1, int32_t x2, int32_t y2);
	void TriggerVanishFromMatches();
	void TriggerBomClear(int32_t targetKind);
	void ApplyGravityAndRefill();
	void UpdateRemainAndLevelUp();
	void EnterGameOver();

	bool KeyPressed(int key);
	XY CellTopLeft(int32_t x, int32_t y) const {
		return { Game::cBoardX + x * Game::cCellSize, Game::cBoardY + y * Game::cCellSize };
	}
	bool StageToCell(XY p, int32_t& outX, int32_t& outY) const;
};
