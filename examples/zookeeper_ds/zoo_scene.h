#pragma once
#include "pch.h"
#include "zoo_assets.h"

// C++ port of the Flash game "ZOO KEEPER" (ROBOT, 2002).
// Logical stage is 350x360 (same as the SWF). All logic is stepped at 15 FPS like the original timeline.
struct ZooScene : xx::SceneBase {
	enum class State : uint8_t {
		Opening, Title, Howto1, Howto2, Story, Credit, HiScore,
		GameLvupView,    // start of game / after level-up: cells empty, "LEVEL n" + animal row (frames 99-115)
		GameLevelUp,     // all cells drop out with "LEVEL UP!!" banner (frames 95-98)
		GameNewBoard,    // generate board & fall all cells in (frames 116-118)
		GameNoMoreCheck, // remainNum / available-move check (frames 158-159)
		GameNoMoreFall,  // reshuffle: all cells drop out, then new board (frames 160-168)
		GameWait,        // player input, timer draining (frame 169)
		GameSwap,        // swap animation + revert / match check (frames 182-185)
		GameFall,        // gravity + refill (frames 121-125)
		GameVanish,      // vanishing tiles (frames 126-128)
		GameAddScore,    // popups, chain sounds, counters (frames 132-137)
		GameBom,         // special panel bomb (frames 141-153)
		GamePause,       // pause overlay
		GameQuit,        // mosaic curtain -> title (frames 200-202)
		GameOverShake,   // cells shake (frames 217-224)
		GameOverBom,     // cells fly away (frames 225-236)
		GameOverScreen,  // boss & score & buttons (frame 237)
	};
	enum class Anim : uint8_t { None, Fall, XShift, YShift, Vanish, Bom, Shake, AllFall, NoMoreFall };
	enum class Face : uint8_t { Empty, Nom, Sup, Blink, Mad, Rays, Orange };
	enum FaceIdx : int { kNom = 0, kSup = 1, kBlink = 2, kMad = 3 };

	struct Cell {
		float x{}, y{};       // draw top-left (logical px)
		int mychara{};        // 0 empty, 1..8 animal, 9 special panel
		Anim anim{};
		int t{};              // ticks in current anim
		int phase{};          // half-step toggle for fall/shift anims
		float stepnum{}, nxtY{}, endpos{}, movex{}, movey{};
		int dir{};
		Face face{};
		bool focus{};
		int blinkTicks{};     // landing blink countdown -> Nom
		int selSeq{ -1 };     // selection blink chain: -1 off, 0..2 blink, then Nom, then Rays
	};
	struct Popup { bool alive{}; float x{}, y{}; int score{}; int ticks{}; };
	struct Rect {
		float x{}, y{}, w{}, h{};
		bool Has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
	};

	static constexpr double kTick = 1.0 / 15.0;
	static constexpr float kCellX0 = 38.f, kCellY0 = 55.f, kCellStep = 34.f;

	ZooAssets A;
	State st{ State::Opening };
	double stTime{};
	double tickAcc{};
	int frameCount{};

	// input
	XY mouse{};       // logical (stage) coordinates
	bool mouseDown{}, prevDown{}, prevEsc{}, prevEnter{}, prevSpace{};
	int hoverKeyCur{}, hoverKeyPrev{};

	// rng
	uint32_t rng{ 0x12345678u };
	int Rnd(int n) { rng = rng * 1664525u + 1013904223u; return int((rng >> 8) % uint32_t(n > 0 ? n : 1)); }
	int Rnd1(int n) { return Rnd(n) + 1; }

	// title marquee
	float stripX{ 446.5f };

	// sound
	bool musicOn{ true };
	bool bgmPlaying{};
	void PlayBgm(std::string_view name);
	void StopBgm();
	void Sfx(xx::Shared<xx::SoundSource> const& s, float vol = 1.f, float pan = 0.f, float speed = 1.f);

	// story
	int storyPhase{};
	double storyTimer{};

	// hi-score (local replacement for the SWF's JavaScript connector)
	std::vector<int> hiScores;
	State hiScoreReturn{ State::Title };
	bool hiScorePanelBuilt{};
	static std::string HiScorePath();
	void LoadHiScores();
	void SaveHiScores();
	void SubmitHiScore(int value);
	void EnterHiScore(State ret);
	void LeaveHiScore();

	// UI overlays (xx::Label nodes on ui root)
	xx::Weak<xx::Label> msgLabel;

	// game data
	int board[8][8]{};
	int board2[8][8]{};
	Cell cells[8][8];
	Popup popups[32];
	int vcheck[9]{};
	int score{}, level{ 1 }, lvupnum{ 3 };
	int chainnum{}, shiftNum{}, shiftTime{ 1 }, fallingnum{}, moveCount{}, vanishnum{};
	int sx1{}, sy1{}, sx2{}, sy2{};
	int gmode{}; // 0 busy, 1 waiting/selecting, 2 second selection
	int bomboardnum{}, bomnum{}, remainNum{}, remainCheck{}, remainOne{}, remainpos{};
	int changeCheck{};
	int checkerDim[9]{};     // 0 = colored (complete), 1 = dim
	int checkerVisible[9]{};
	int cnumVal[9]{};
	int lvupViewMode{};      // 0 = lvupnumview1, 1 = lvupnumview2
	int komaFrame{ 1 };
	int komaTick{};
	bool komaRunning{ true };
	int addTick{};
	int bomPhase{};
	int swapPhase{};
	int lvupTicks{};
	int goTicks{};
	int goRnum{};
	int goArmTick{};
	std::string goText;
	int pauseIndex{ 1 };
	int quitTick{};
	bool fallEndPlayed{};

	// timer
	float xwidth{ 50.f }, gageXScale{ 50.f }, ftimeMs{ 50000.f };
	double rTimeMs{};
	double rmpix{};
	int noTimeCheck{};
	int gageDanger{};     // 0 normal (frame 1), 1 danger (frame 2)
	int dangerFlashTick{};

	// ---- lifecycle
	void Init();
	void Update() override;
	void Draw() override;
	void OnResize(bool modeChanged_) override { SceneBase::OnResize(modeChanged_); }

	// ---- flow
	void BeginState(State s);
	void GoTitle();
	void StartGame();
	void EnterLvupView();
	void EnterNewBoard();
	void EnterWait();
	void TimerReset();
	void TimerStart();
	void TimerStop();
	void GageChange(float num);
	void UpdateTimerDrain(double nowMs);
	void TriggerGameOver();
	void EnterPause();
	void ResumeFromPause();
	void EnterQuit();

	// ---- per-frame logic
	void Tick();
	void TickGame();
	void TickCells();
	void HandleClick(float px, float py);
	int ComputeHoverKey() const;
	void ApplyDebug(std::string const& spec);

	// ---- board logic
	int At(int y, int x) const { return (y >= 0 && y < 8 && x >= 0 && x < 8) ? board[y][x] : -1; }
	bool VanishCheck();
	bool CanMoveCheck();
	void CellResetForChange(Cell& c, int gy, int gx);
	void CellFall(Cell& c);
	void CellXShift(Cell& c, int dir);
	void CellYShift(Cell& c, int dir);
	void CellVanish(Cell& c);
	void CellBom(Cell& c);
	void CellShake(Cell& c);
	void CellAllFall(Cell& c);
	void CellNoMoreFall(Cell& c);
	void CellTick(Cell& c, int gy, int gx);
	void DoSwapLogic();
	void StartBomSequence();
	void ApplyCountersAndRemain();
	void AddPopup(float x, float y, int val);
	void EnterFall();
	void EnterVanish();
	void EnterAddScore();
	void EnterNoMoreCheck();
	void EnterLevelUp();

	// ---- rendering
	void DrawTex(xx::Texture* t, float x, float y, float sx = 1.f, float sy = 1.f, xx::RGBA8 color = xx::RGBA8_White);
	void DrawSubTex(xx::Texture* t, int srcX, int srcY, int srcW, int srcH, float x, float y);
	void DrawBtn(xx::Shared<xx::Texture> const tex[3], float x, float y, bool hover);
	void DrawDigits(xx::Texture* atlas, int cellW, int cellH, int pitch, int count, long long value, float x, float y);
	void DrawTinyNumber(int value, float cx, float y);
	void DrawLvupNeed(int value, float px, float py, float sc = 1.f, xx::RGBA8 color = xx::RGBA8_White);
	void DrawTitle();
	void DrawStory();
	void DrawGame();
	void DrawCells();
	void DrawPopups();
	void DrawHudTop();
	void DrawHudBottom();
	void DrawTimerBar();
	void DrawGameOver();

	// automation
	void Log(std::string_view s);
	void AutoPlay();
	bool FindMove(int& x1, int& y1, int& x2, int& y2);
	double autoNextTime{ 0.7 };
	int tourStep{};
	int tourSub{};
	void Tour();

	// misc
	void ClearUi();
	void HandleGamePlayClick(float px, float py);
	static void OpenUrl(char const* url);
};

// Characters that must be baked into the system BMFont (game-over messages, digits, ASCII).
std::u32string BuildZooFontChars();
extern char const* const kGoTexts[3][10];
