#pragma once
#include <array>
#include <cstdint>
#include <deque>

namespace snake {

constexpr int cols = 33, rows = 17, cellCount = cols * rows;
constexpr int initialLength = 5, endlessStage = 7, skinDelay = 20, historyLimit = 1000;
constexpr int periodUnits = 15000, maxFrameMs = 50, turnCapacity = 14;
constexpr int At(int x, int y) { return x + y * cols; }
constexpr int start = At(16, 7);

enum Direction { Right, Down, Left, Up, None };
enum class Mode { Ready, Playing, Frozen, Paused, Lost, Cleared };
enum class Kind : uint8_t { Empty, Body, Tree, Apple, Skin };
enum Tier : uint8_t { White, Green, Blue, Purple, Orange, Red };

// Feedback for the last successful step stays outside the rewind snapshots.
struct Events {
    bool turned{}, ate{}, bonus{}, shed{};
    Tier meal{};
    int ripened{-1};
};

struct Cell {
    Kind kind{};
    Tier tier{};
    uint16_t age{};       // Tail = 1, head = length.
    uint16_t decay{};     // A shed segment becomes edible at zero.
    uint8_t links{};      // Original neighbours of a shed segment, even after a bite.
    uint8_t skinId{};     // Adjacent sheds can have consecutive ages without being joined.
    static Cell Body(int age) { return {Kind::Body, White, uint16_t(age)}; }
    static Cell Apple(Tier tier = White) { return {Kind::Apple, tier}; }
    bool operator==(Cell const&) const = default;
};

// The entire reversible state, including the next fruit draw.
struct Board {
    std::array<Cell, cellCount> cells{};
    std::array<int, endlessStage> trees{};
    uint32_t seed{};
    int stage{1}, sheds{}, score{}, whites{}, treeSteps{};
    int head{start}, length{initialLength};
    Direction direction{Right};

    int Goal() const { return 10 + 2 * sheds; }
    int Pace() const;
    int GrassPercent() const {
        if (stage < endlessStage) return 20 + 80*(stage-1);
        return sheds >= 19 ? 800 : 420 + 20*sheds;
    }
    int DrawRow(int cell) const {
        if (cells[cell].kind == Kind::Body)
            while (cell+cols < cellCount && cells[cell+cols].kind == Kind::Body) cell += cols;
        return cell/cols;
    }
    uint8_t Links(int cell) const;
    void Init(uint32_t seed, int stage, int score);
    bool operator==(Board const&) const = default;

private:
    friend struct Simulation;
    Events Advance(Direction dir, int next, Board const& before);
    void Refill(Board const& before, int rolls, int discarded);
};

enum class Step { Idle, Moved, Blocked, Lost };

struct Simulation {
    Board board;
    Events events;
    Mode mode{Mode::Ready};
    int best{}, speed{100};
    bool safety{};

    explicit Simulation(uint32_t seed = 0) { board.Init(seed, 1, 0); }
    void Reset();
    void Space();
    void Menu();
    bool ClockFrozen() const { return mode == Mode::Frozen || (mode == Mode::Paused && frozenMenu); }
    void ToggleSafety();
    bool Undo();
    int StepsLeft() const { return int(history.size()); }

    // Key edges arrive in order, independent of the direction still held this frame.
    Step Press(Direction dir);
    Step Update(int ms, Direction held = None);

private:
    friend class Progress;
    std::deque<Board> history;
    // The extra slot keeps the preceding checkpoint intact when the ring wraps.
    int firstSlot{}, savedSteps{};
    void ClearHistory() { history.clear(); savedSteps = firstSlot = 0; }
    std::deque<Direction> turns;
    Direction blocked{None};
    int elapsed{};        // Hundredths of a millisecond at the base pace.
    bool moving{}, firstRepeat{}, frozenMenu{};

    void Stop();
    Step Move(Direction dir);
};

} // namespace snake
