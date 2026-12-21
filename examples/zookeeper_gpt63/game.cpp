#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace zoo {

int Run::points(int level, int chain) const {
    return std::min(9999, (10 * level) << std::min(10, length - 3 + chain - 1));
}

std::vector<Run> Board::matches() const {
    std::vector<Run> result;
    for (int step : {1, 8}) {
        for (int line = 0; line < 8; ++line) {
            int base = step == 1 ? line * 8 : line;
            for (int i = 0; i < 8;) {
                int start = base + i * step, n = 1;
                while (i + n < 8 && cells[start + n * step] == cells[start]) ++n;
                if (n >= 3 && cells[start] && cells[start] != special)
                    result.push_back({start, step, n});
                i += n;
            }
        }
    }
    return result;
}

bool Board::canSwap(int a, int b) const {
    if (a < 0 || b < 0 || a >= 64 || b >= 64) return false;
    if (std::abs(a / 8 - b / 8) + std::abs(a % 8 - b % 8) != 1) return false;
    if (cells[a] == cells[b]) return false;
    auto makesLine = [&](int dst, int src) {
        int animal = cells[src];
        if (!animal || animal == special) return false;
        for (int step : {1, 8}) {
            int pos = step == 1 ? dst % 8 : dst / 8;
            int n = 1;
            for (int dir : {-1, 1}) {
                for (int i = pos + dir; i >= 0 && i < 8; i += dir) {
                    int cell = dst + (i - pos) * step;
                    if (cell == src || cells[cell] != animal) break;
                    ++n;
                }
            }
            if (n >= 3) return true;
        }
        return false;
    };
    return makesLine(a, b) || makesLine(b, a);
}

bool Board::hasMove() const {
    for (int i = 0; i < 64; ++i) {
        if (i % 8 < 7 && canSwap(i, i + 1)) return true;
        if (i < 56 && canSwap(i, i + 8)) return true;
    }
    return false;
}

int Game::random(int limit) {
    return std::uniform_int_distribution<int>(0, limit - 1)(rng);
}

void Game::enter(Phase next) {
    phase = next;
    age = 0;
}

void Game::start() {
    paused = false;
    level = 1;
    score = roulette = 0;
    sounds.clear();
    // The original lvupview plays the short confirmation cue before its
    // first board is dealt.
    sounds.push_back(Level);
    beginLevel();
}

void Game::beginLevel() {
    selected = other = -1;
    timeLeft = 50;
    timerUnits = 0;
    warnings = chain = lastAnimal = bomb = 0;
    caught.fill(0);
    board.cells.fill(0);
    awards.clear();
    enter(Phase::Intro);
}

int Game::newTile(int excludeX, int excludeY) {
    if (!specialOnBoard && random(300) == 0) {
        specialOnBoard = true;
        return Board::special;
    }
    int tile;
    do {
        tile = random(types()) + 1;
    } while (tile == excludeX || tile == excludeY);
    return tile;
}

void Game::deal() {
    auto& c = board.cells;
    specialOnBoard = false;
    for (int i = 0; i < 64; ++i) {
        int x = i % 8 >= 2 && c[i - 1] == c[i - 2] ? c[i - 1] : 0;
        int y = i >= 16 && c[i - 8] == c[i - 16] ? c[i - 8] : 0;
        c[i] = newTile(x, y);
    }
    fall.fill(238);
    sounds.push_back(Fall);
    enter(Phase::Drop);
}

void Game::refill() {
    auto& c = board.cells;
    for (int x = 0; x < 8; ++x) {
        int dst = x + 56;
        for (int src = dst; src >= 0; src -= 8) {
            if (removed[src]) continue;
            c[dst] = c[src];
            fall[dst] = (dst - src) / 8 * 34;
            dst -= 8;
        }
        int height = (dst + 8 - x) / 8;
        for (; dst >= 0; dst -= 8) {
            c[dst] = newTile();
            fall[dst] = height * 34;
        }
    }
    bomb = 0;
    awards.clear();
    enter(Phase::Drop);
}

int Game::dropOffset(int i) const {
    // The original falling steps are 5, 13, 21, ... stage pixels.
    return std::max(0, int(std::floor(fall[i] - age * (4.f * age + 1.f))));
}

float Game::dropOffset(int i, float frameAge) const {
    return std::max(0.f, float(fall[i]) - frameAge * (4.f * frameAge + 1.f));
}

void Game::settle() {
    sounds.push_back(Land);
    lines = board.matches();
    if (!lines.empty()) {
        vanish();
        return;
    }
    if (level < 10 && std::all_of(caught.begin() + 1, caught.begin() + types() + 1,
                                  [this](int n) { return n >= goal(); })) {
        sounds.push_back(Clear);
        sounds.push_back(Level);
        enter(Phase::LevelUp);
    } else if (!board.hasMove()) {
        sounds.push_back(Stuck);
        enter(Phase::NoMoves);
    } else {
        enter(Phase::Ready);
    }
}

void Game::click(int cell) {
    if (paused || phase != Phase::Ready || cell < 0 || cell >= 64) return;
    if (selected == -1) {
        sounds.push_back(Pick);
        if (board.cells[cell] == Board::special) {
            bomb = roulette + 1;
            chain = 0;
            enter(Phase::Special);
        } else {
            selected = cell;
        }
    } else if (cell == selected) {
        selected = -1;
        sounds.push_back(Cancel);
    } else if (std::abs(cell / 8 - selected / 8) + std::abs(cell % 8 - selected % 8) == 1) {
        other = cell;
        validSwap = board.canSwap(selected, other);
        sounds.push_back(Exchange);
        enter(Phase::Swap);
    } else {
        sounds.push_back(Error);
    }
}

void Game::vanish() {
    removed.fill(false);
    if (bomb) {
        sounds.push_back(Sweep);
        specialOnBoard = false;
        for (int i = 0; i < 64; ++i)
            removed[i] = board.cells[i] == bomb || board.cells[i] == Board::special;
    } else {
        ++chain;
        for (auto run : lines)
            for (int i = 0; i < run.length; ++i) removed[run.start + i * run.step] = true;
    }
    enter(Phase::Vanish);
}

void Game::award() {
    bonus = 0;
    auto add = [this](int start, int end, int points) {
        score += points;
        awards.push_back({55 + (start % 8 + end % 8) * 17, 72 + (start / 8 + end / 8) * 17, points});
    };
    if (bomb) {
        for (int i = 0; i < 64; ++i) {
            if (!removed[i]) continue;
            ++caught[bomb];
            ++bonus;
            add(i, i, level * 10);
        }
        sounds.push_back(Confirm);
    } else {
        // Intersections count once per line for both goals and time.
        for (auto run : lines) {
            caught[board.cells[run.start]] += run.length;
            bonus += run.length * chain;
            add(run.start, run.start + (run.length - 1) * run.step, run.points(level, chain));
        }
        constexpr Sound tones[]{Points, Up1, Up2, Up3, Up4};
        sounds.push_back(tones[std::min(chain, 5) - 1]);
    }
    enter(Phase::Award);
}

void Game::updateGoals() {
    timeLeft = std::min(100, timeLeft + int(bonus));
    if (timeLeft > 15) warnings = 0;
    if (level == 10 || lastAnimal) return;
    int remaining = 0, animal = 0;
    for (int i = 1; i <= types(); ++i) {
        if (caught[i] < goal()) { ++remaining; animal = i; }
    }
    if (remaining == 1) {
        lastAnimal = animal;
        sounds.push_back(Last);
    }
}

void Game::countdown(float frameStep) {
    float full = float((55 - 5 * level) * 15);
    timerUnits += 100.f * frameStep;
    timeLeft = std::max(0, timeLeft - int(timerUnits / full));
    bool changed = timerUnits >= full;
    timerUnits = std::fmod(timerUnits, full);
    if (!timeLeft) {
        selected = other = -1;
        for (int i = 0; i < 64; ++i) {
            shakeDir[i] = random(2) ? 1 : -1;
            vx[i] = random(80) - 39;
            vy[i] = random(80) - 39;
        }
        quote = random(3) * 10 + level - 1;
        sounds.push_back(Explosion);
        enter(Phase::Shake);
    } else if (changed && timeLeft <= 15 && warnings++ % 7 == 0) {
        sounds.push_back(Warning);
    }
}

void Game::pause() {
    if (phase != Phase::Ready) return;
    paused = !paused;
    if (paused) {
        selected = -1;
        sounds.push_back(Last);
    }
}

void Game::tick(float frameStep) {
    if (paused || phase == Phase::Over) return;
    age += frameStep;
    if (!bomb) roulette = int(std::floor(age)) % 7;
    if (phase == Phase::Ready) {
        countdown(frameStep);
        if (phase == Phase::Shake) return;
    }
    switch (phase) {
    case Phase::Intro:
        if (age >= 17) deal();
        break;
    case Phase::Drop:
        for (int i = 0; i < 64; ++i) if (dropOffset(i, age) > 0.f) return;
        settle();
        break;
    case Phase::Swap:
        if (age >= 5) {
            if (!validSwap) {
                enter(Phase::Undo);
                break;
            }
            std::swap(board.cells[selected], board.cells[other]);
            selected = other = -1;
            lines = board.matches();
            chain = 0;
            sounds.push_back(Confirm);
            vanish();
        }
        break;
    case Phase::Undo:
        if (age >= 5) {
            selected = other = -1;
            enter(Phase::Ready);
        }
        break;
    case Phase::Special:
        if (age >= 4) vanish();
        break;
    case Phase::Vanish:
        if (age >= 6) award();
        break;
    case Phase::Award:
        if (age >= 4 && age - frameStep < 4) updateGoals();
        if (age >= 6) refill();
        break;
    case Phase::LevelUp:
        if (age >= 14) { ++level; beginLevel(); }
        break;
    case Phase::NoMoves:
        if (age >= 3 && age - frameStep < 3) sounds.push_back(Fall);
        if (age >= 9) deal();
        break;
    case Phase::Shake:
        if (age >= 8) enter(Phase::Scatter);
        break;
    case Phase::Scatter:
        if (age >= 12) enter(Phase::Over);
        break;
    default: break;
    }
}

} // namespace zoo
