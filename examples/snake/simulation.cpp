#include "simulation.h"
#include <algorithm>
#include <cassert>
#include <cstdlib>

namespace snake {
namespace {
constexpr int fruitRadius = 3;

int Neighbour(int cell, Direction dir) {
    constexpr int dx[]{1,0,-1,0}, dy[]{0,1,0,-1};
    int x = cell % cols + dx[dir], y = cell / cols + dy[dir];
    return x >= 0 && y >= 0 && x < cols && y < rows ? At(x,y) : -1;
}

int Distance(int a, int b) {
    return std::max(std::abs(a % cols - b % cols), std::abs(a / cols - b / cols));
}

uint32_t Next(uint32_t seed) { return seed * 1664525u + 1013904223u; }

// Same unsigned priorities and tie break as the original shader's InterlockedMin.
int Pick(uint32_t seed, auto eligible) {
    uint32_t best = UINT32_MAX;
    for (int i = 0; i < cellCount; ++i) {
        if (!eligible(i)) continue;
        auto h = seed ^ i;
        h = (h ^ (h >> 16)) * 0x7feb352du;
        h = (h ^ (h >> 15)) * 0x846ca68bu;
        h ^= h >> 16;
        best = std::min(best, (h << 10) | i);
    }
    return best == UINT32_MAX ? -1 : int(best & 1023);
}
} // namespace

int Board::Pace() const {
    return stage == endlessStage ? std::min(300, 100 + sheds) : 50 + 50 * (stage - 1) / 6;
}

uint8_t Board::Links(int cell) const {
    uint8_t links{};
    auto& c = cells[cell];
    if (c.kind != Kind::Body && c.kind != Kind::Skin) return 0;
    for (int d = 0; d < 4; ++d) {
        int n = Neighbour(cell, Direction(d));
        if (n >= 0 && cells[n].kind == c.kind && cells[n].skinId == c.skinId && std::abs(cells[n].age - c.age) == 1)
            links |= 1 << d;
    }
    return links;
}

void Board::Init(uint32_t roundSeed, int number, int points) {
    *this = {};
    seed = Next(roundSeed);
    stage = number;
    score = points;
    constexpr int path[]{At(14,9), At(14,8), At(14,7), At(15,7), start};
    for (int i = 0; i < initialLength; ++i) cells[path[i]] = Cell::Body(i + 1);
    cells[start + 5] = Cell::Apple();
    for (int t = 0; t < stage; ++t) {
        int center = -1;
        for (int gap = 4; gap >= 2 && center < 0; --gap) {
            center = Pick(seed ^ (t * 0x9e3779b9u), [&](int i) {
                int x = i % cols, y = i / cols;
                if (x < fruitRadius || x >= cols - fruitRadius || y < fruitRadius || y >= rows - fruitRadius) return false;
                // Keep two rings clear around the starting path and its first apple.
                if (x >= 9 - fruitRadius && x <= 21 + fruitRadius && y >= 7 - fruitRadius && y <= 9 + fruitRadius) return false;
                for (int j = 0; j < t; ++j) if (Distance(i, trees[j]) <= gap) return false;
                return true;
            });
        }
        assert(center >= 0);
        trees[t] = center;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) cells[center + At(x,y)] = {Kind::Tree};
    }
}

void Board::Refill(Board const& before, int rolls, int discarded) {
    // Test every tree against the same pre-move board, even if the red apple
    // is being eaten now. Resolve the actual placements in tree order.
    bool drawing{};
    auto drop = [&](int center) {
        if (!drawing) {
            seed = Next(seed);
            drawing = true;
        }
        int winner = Pick(seed, [&](int i) {
            if (center >= 0 && Distance(i, center) > fruitRadius) return false;
            auto& cell = cells[i];
            if (cell.kind != Kind::Skin) return cell.kind == Kind::Empty || cell.kind == Kind::Apple;
            if (discarded && before.cells[i].kind == Kind::Body) return false;
            return center >= 0 || cell.decay > 0;
        });
        if (winner < 0) return false;
        auto& cell = cells[winner];
        auto tier = cell.kind == Kind::Apple ? Tier(std::min(int(Red), cell.tier + 1))
                  : cell.kind == Kind::Skin ? Green : White;
        cell = Cell::Apple(tier);
        seed = Next(seed);
        return true;
    };
    if (++treeSteps == 5) {
        treeSteps = 0;
        for (int t = 0; t < stage; ++t) {
            int center = trees[t];
            bool stocked{};
            for (int y = -fruitRadius; y <= fruitRadius && !stocked; ++y)
                for (int x = -fruitRadius; x <= fruitRadius; ++x) {
                    auto& item = before.cells[center + At(x,y)];
                    if (item.kind == Kind::Apple && item.tier == Red) { stocked = true; break; }
                }
            if (!stocked) drop(center);
        }
    }
    for (int i = 0; i < rolls; ++i) if (!drop(-1)) break;
}

Events Board::Advance(Direction dir, int next, Board const& before) {
    Events events;
    events.turned = dir != direction;
    auto food = cells[next];
    int rolls{}, discarded{};
    if (food.kind == Kind::Apple || food.kind == Kind::Skin) {
        events.ate = true;
        events.meal = food.tier;
        rolls = 1;
        score += 1 << food.tier;
        if (food.kind == Kind::Apple && food.tier == White && ++whites % 3 == 0) {
            ++rolls;
            events.bonus = true;
        }
        if (++length >= Goal()) {
            events.shed = true;
            discarded = length - initialLength;
            length = initialLength;
            ++sheds;
        }
    }
    for (int i = 0; i < cellCount; ++i) {
        auto& cell = cells[i];
        if (cell.kind == Kind::Skin && cell.decay) {
            --cell.decay;
            if (!cell.decay && cell.age == 1 && events.ripened < 0) events.ripened = i;
        }
        if (cell.kind != Kind::Body) continue;
        if (discarded && cell.age <= discarded) {
            cell.kind = Kind::Skin;
            cell.skinId = uint8_t(sheds & 31);
            cell.links = before.Links(i);
            cell.decay = skinDelay + cell.age;
        } else {
            cell.age -= rolls ? discarded : 1;
            if (!cell.age) cell = {};
        }
    }
    head = next;
    direction = dir;
    cells[head] = Cell::Body(length);
    Refill(before, rolls, discarded);
    return events;
}

void Simulation::Stop() {
    turns.clear();
    blocked = None;
    moving = firstRepeat = false;
    elapsed = 0;
}

void Simulation::Reset() {
    Stop();
    ClearHistory();
    board.Init(board.seed, 1, 0);
    mode = Mode::Ready;
}

void Simulation::Space() {
    turns.clear();
    if (mode == Mode::Lost || mode == Mode::Cleared) {
        bool advance = mode == Mode::Cleared;
        Stop();
        ClearHistory();
        board.Init(board.seed, board.stage + int(advance), advance ? board.score : 0);
    }
    mode = mode == Mode::Playing || mode == Mode::Paused ? Mode::Frozen : Mode::Playing;
}

void Simulation::Menu() {
    turns.clear();
    frozenMenu = mode == Mode::Frozen;
    if (mode == Mode::Playing || mode == Mode::Frozen) mode = Mode::Paused;
    else if (mode == Mode::Paused) mode = Mode::Frozen;
}

void Simulation::ToggleSafety() {
    safety = !safety;
    Stop();
}

bool Simulation::Undo() {
    if (history.empty()) return false;
    board = history.back();
    history.pop_back();
    savedSteps = std::min(savedSteps,StepsLeft());
    Stop();
    mode = Mode::Frozen;
    return true;
}

Step Simulation::Move(Direction dir) {
    int next = Neighbour(board.head, dir);
    auto dest = next < 0 ? Cell{} : board.cells[next];
    // The departing tail is free. Decay 1 expires on this very move.
    if (next < 0 || dest.kind == Kind::Tree || (dest.kind == Kind::Body && dest.age > 1) || dest.decay > 1) {
        Stop();
        if (safety) {
            blocked = dir;
            return Step::Blocked;
        }
        mode = Mode::Lost;
        return Step::Lost;
    }
    history.push_back(board);
    if (history.size() > historyLimit) {
        history.pop_front();
        firstSlot = (firstSlot+1) % (historyLimit+1);
        if (savedSteps) --savedSteps;
    }
    events = board.Advance(dir, next, history.back());
    best = std::max(best, board.score);
    if (board.stage < endlessStage && board.sheds >= board.stage + 1) mode = Mode::Cleared;
    return Step::Moved;
}

Step Simulation::Press(Direction dir) {
    if (dir == None) return Step::Idle;
    if (mode == Mode::Ready || mode == Mode::Frozen) mode = Mode::Playing;
    if (mode != Mode::Playing) return Step::Idle;
    if (safety) {
        Stop();
        if ((dir ^ board.direction) == 2) return Step::Idle;
        moving = firstRepeat = true;
        return Move(dir);
    }
    auto last = turns.empty() ? board.direction : turns.back();
    if (moving) {
        if (((dir ^ last) & 1) && turns.size() < turnCapacity) turns.push_back(dir);
        return Step::Idle;
    }
    moving = true;
    return Move((dir ^ last) == 2 ? last : dir);
}

Step Simulation::Update(int ms, Direction held) {
    if (mode != Mode::Playing) return Step::Idle;
    if (safety) {
        if (held == None || (held ^ board.direction) == 2) { Stop(); return Step::Idle; }
        if (held == blocked) return Step::Idle;
    }
    if (!moving && held != None) return Press(held);
    if (ms <= 0) return Step::Idle;
    moving = true;
    int multiplier = firstRepeat ? std::min(speed, 100) : speed;
    int pace = std::clamp(board.Pace() * multiplier / 100, 10, 300);
    elapsed += std::min(ms, maxFrameMs) * pace;
    if (elapsed < periodUnits) return Step::Idle;
    elapsed -= periodUnits;
    firstRepeat = false;
    auto dir = safety ? held : board.direction;
    if (!turns.empty()) {
        dir = turns.front();
        turns.pop_front();
    }
    return Move(dir);
}

} // namespace snake
