#pragma once
#include <array>
#include <random>
#include <vector>

namespace zoo {

enum class Phase {
    Intro, Drop, Ready, Swap, Undo, Special, Vanish, Award,
    LevelUp, NoMoves, Shake, Scatter, Over
};

// Numbers correspond to DefineSound IDs in the SWF.
enum Sound {
    Fall = 2, Explosion, Confirm = 5, Quit, Sweep = 9, Opening, Hover,
    Up4, Up3, Up2, Up1, Clear, Stuck, Last = 20, Points = 22, Curtain,
    Cancel, Pick, Exchange, Land, Warning, Level, Error, Music
};

struct Run {
    int start, step, length;
    int points(int level, int chain) const;
};

struct Board {
    static constexpr int special = 9;
    std::array<int, 64> cells{};
    std::vector<Run> matches() const;
    bool canSwap(int a, int b) const;
    bool hasMove() const;
};

struct Award {
    int x, y, value;
};

struct Game {
    explicit Game(unsigned seed) : rng(seed) {}
    std::mt19937 rng;
    Board board;
    Phase phase = Phase::Intro;
    float age{};
    int level{}, score{}, chain{}, selected = -1, other = -1;
    int timeLeft{}, lastAnimal{}, roulette{}, bomb{}, quote{};
    bool paused{};
    std::array<int, 9> caught{};
    std::array<int, 64> fall{}, vx{}, vy{};
    std::array<int, 64> shakeDir{};
    std::array<bool, 64> removed{};
    std::vector<Award> awards;
    std::vector<Sound> sounds;

    int types() const { return level < 7 ? 7 : 8; }
    int goal() const { return level + 2; }
    int dropOffset(int i) const;
    void start();
    void click(int cell);
    void tick(float frameStep = 1.f); // frameStep is measured in original 15 Hz frames.
    float dropOffset(int i, float frameAge) const;
    void pause();

private:
    float timerUnits{};
    int bonus{}, warnings{};
    bool specialOnBoard{}, validSwap{};
    std::vector<Run> lines;
    int random(int limit);
    void enter(Phase next);
    void beginLevel();
    int newTile(int excludeX = 0, int excludeY = 0);
    void deal();
    void refill();
    void settle();
    void vanish();
    void award();
    void updateGoals();
    void countdown(float frameStep);
};

} // namespace zoo
