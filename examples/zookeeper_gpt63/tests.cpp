#include "game.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

using namespace zoo;

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Failure on line %d: %s\n", __LINE__, #condition); std::exit(1); \
} } while (0)

static void waitFor(Game& g, Phase phase) {
    for (int i = 0; i < 2000 && g.phase != phase; ++i) g.tick();
    CHECK(g.phase == phase);
}

static Board latin() {
    Board b;
    for (int i = 0; i < 64; ++i) b.cells[i] = 1 + (i / 8 + i % 8) % 7;
    return b;
}

static void rules() {
    Game g(42);
    g.start();
    waitFor(g, Phase::Ready);
    CHECK(g.timeLeft == 50 && !latin().hasMove());
    g.click(7);
    g.click(8);
    CHECK(g.selected == 7 && g.phase == Phase::Ready);
    g.click(7);
    CHECK(g.selected == -1);
    g.pause();
    for (int i = 0; i < 500; ++i) g.tick();
    CHECK(g.paused && g.timeLeft == 50);
    g.pause();
    g.board = latin();
    g.click(0);
    g.click(1);
    waitFor(g, Phase::Undo);
    waitFor(g, Phase::Ready);
    CHECK(g.board.cells == latin().cells && g.timeLeft == 50);
    g.start();
    waitFor(g, Phase::Ready);
    for (int i = 0; i < 374; ++i) g.tick();
    CHECK(g.timeLeft == 1);
    g.tick();
    CHECK(g.phase == Phase::Shake);
    waitFor(g, Phase::Over);

    g.start();
    waitFor(g, Phase::Ready);
    g.board = latin();
    auto& b = g.board.cells;
    // A horizontal four and vertical three intersect at cell 27.
    for (int i : {25,26,28,19,35,43}) b[i] = 2;
    b[29] = 3;
    CHECK(g.board.matches().empty());
    CHECK(!g.board.canSwap(7, 8) && !g.board.canSwap(27, 64));
    g.caught.fill(3);
    g.caught[2] = g.caught[6] = 0;
    g.click(19);
    g.click(27);
    waitFor(g, Phase::Award);
    CHECK(g.score == 30 && g.caught[2] == 7 && g.timeLeft == 50);
    waitFor(g, Phase::Drop);
    CHECK(g.timeLeft == 57 && g.lastAnimal == 6);
    g.caught[6] = 3;
    waitFor(g, Phase::LevelUp);
    int saved = g.score;
    waitFor(g, Phase::Ready);
    CHECK(g.level == 2 && g.goal() == 4 && g.score == saved);
    CHECK(!g.lastAnimal && g.timeLeft == 50 && !g.caught[2]);
    Run run{0,1,5};
    CHECK(run.points(3,2) == 240 && run.points(10,12) == 9999);

    g.start();
    waitFor(g, Phase::Ready);
    g.board = latin();
    g.board.cells[0] = Board::special;
    g.roulette = 1;
    int count = 1 + int(std::count(b.begin(), b.end(), 2));
    g.click(0);
    waitFor(g, Phase::Award);
    CHECK(g.score == count * 10 && g.caught[2] == count);
    waitFor(g, Phase::Drop);
    CHECK(g.timeLeft == 50 + count);

    g.start();
    waitFor(g, Phase::Drop);
    g.board = latin();
    g.caught[3] = 2;
    waitFor(g, Phase::NoMoves);
    waitFor(g, Phase::Ready);
    CHECK(g.caught[3] == 2 && g.timeLeft == 50);
}

static void simulate() {
    int cascades = 0;
    for (unsigned seed = 0; seed < 20; ++seed) {
        Game g(seed);
        g.start();
        for (int move = 0; move < 600; ++move) {
            waitFor(g, Phase::Ready);
            CHECK(g.board.matches().empty());
            CHECK(std::count(g.board.cells.begin(), g.board.cells.end(), Board::special) <= 1);
            CHECK(g.level <= 10 && g.types() == (g.level < 7 ? 7 : 8));
            int a = -1, b = -1;
            for (int i = 0; i < 64; ++i) {
                for (int j : {i + 1, i + 8}) {
                    if (j >= 64 || (j == i + 1 && i % 8 == 7)) continue;
                    Board trial = g.board;
                    std::swap(trial.cells[i], trial.cells[j]);
                    bool legal = !trial.matches().empty();
                    CHECK(g.board.canSwap(i,j) == legal);
                    if (legal) { a = i; b = j; }
                }
            }
            CHECK(a != -1);
            int previous = g.score;
            g.click(a);
            if (g.phase == Phase::Ready) g.click(b);
            waitFor(g, Phase::Ready);
            CHECK(g.score > previous && g.timeLeft <= 100);
            if (g.chain > 1) ++cascades;
            g.sounds.clear();
        }
        CHECK(g.level == 10);
    }
    CHECK(cascades > 0);
    std::printf("12000 moves, %d cascades, all levels passed.\n", cascades);
}

int main() {
    rules();
    simulate();
}
