#include "simulation.h"
#include "progress.h"
#include "xx_lmdb.h"
#include "menu.h"
#include "visuals.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace snake;
namespace {
void Check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr,"FAILED: %s\n", what);
        std::exit(1);
    }
}

int Count(Board const& b, Kind k) {
    return int(std::count_if(b.cells.begin(), b.cells.end(), [=](auto& c) { return c.kind == k; }));
}

void Advance(Simulation& s, int ms, Direction held = None) {
    for (; ms > 0; ms -= 50) s.Update(std::min(ms,50), held);
}

void Opening() {
    for (int stage = 1; stage <= endlessStage; ++stage) {
        for (int seed = 0; seed < 128; ++seed) {
            Board b;
            b.Init(seed,stage,0);
            constexpr int grass[]{20,100,180,260,340,420,420};
            Check(b.GrassPercent() == grass[stage-1], "stage grass scale");
            Check(b.DrawRow(At(14,7)) == 9 && b.DrawRow(start) == 7, "vertical body shares lowest pivot");
            Check(Count(b,Kind::Tree) == 9 * stage && Count(b,Kind::Apple) == 1, "orchard footprints");
            Check(Count(b,Kind::Body) == 5 && b.cells[start].age == 5 && b.cells[At(14,9)].age == 1,
                  "initial bend");
            for (int i = 1; i < 5; ++i) Check(b.cells[start+i].kind == Kind::Empty, "clear opening lane");
        }
    }
    Simulation s(42);
    auto& b = s.board;
    Board endless;
    endless.Init(42,7,0);
    endless.sheds = 1;
    Check(endless.GrassPercent() == 440, "endless growth");
    endless.sheds = 20;
    Check(endless.GrassPercent() == 800, "endless grass capped");
    Check(b.trees[0] == 333 && b.cells[start+5] == Cell::Apple(), "seed 42 opening");
    s.Space();
    Advance(s,299);
    Check(b.head == start, "first stage 300 ms interval");
    Advance(s,901);
    Check(b.head == start + 4 && b.treeSteps == 4 && Count(b,Kind::Apple) == 1, "no early tree drop");
    auto before = b;
    Advance(s,300);
    Check(b.length == 6 && b.score == 1 && b.whites == 1 && b.treeSteps == 0, "first meal");
    Check(b.cells[400] == Cell::Apple() && b.cells[170] == Cell::Apple() && b.seed == 955863294,
          "seed 42 tree and global draw order");
    auto after = b;
    s.ToggleSafety();
    Check(s.Undo() && s.mode == Mode::Frozen && s.best == 1 && s.safety && b == before, "rewind restores clocks and random state");
    s.Press(Right);
    Check(b == after, "replay reproduces both apples");
    s.Undo();
    s.Press(Up);
    Check(b != after && s.Undo() && b == before, "branch after rewind");
    s.Press(Right);
    s.Menu();
    Check(s.Undo() && s.mode == Mode::Frozen && b == before, "undo closes the menu on the restored board");
}

void History() {
    Simulation s(42);
    s.ToggleSafety();
    // Keep the orchard stocked while circling a clear 3x3 square.
    auto& b = s.board;
    b.cells[b.trees[0]+2] = Cell::Apple(Red);
    Board oldest;
    constexpr Direction path[]{Right,Right,Down,Down,Left,Left,Up,Up};
    for (int i = 0; i < historyLimit+13; ++i) {
        if (i == 13) oldest = b;
        Check(s.Press(path[i%8]) == Step::Moved, "long route");
    }
    Check(s.StepsLeft() == historyLimit, "bounded history");
    for (int i = 0; i < historyLimit; ++i) Check(s.Undo(), "undo at capacity");
    Check(!s.Undo() && b == oldest, "oldest retained board");
}

void Persistence() {
    namespace fs = std::filesystem;
    auto dir = fs::temp_directory_path() / ("snake-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(fs::create_directory(dir),"isolated save directory");
    auto source = dir/"source.mdb", file = dir/"progress.mdb";
    Simulation s(42);
    s.ToggleSafety();
    s.board.cells[0] = {Kind::Skin,White,317,330,9,31};
    s.board.cells[1] = {Kind::Skin,White,316,0,6,31};
    Board opening = s.board;
    {
        Progress p;
        p.Open(source,s);
        for (int i = 0; i < 5; ++i) {
            Check(s.Press(Right) == Step::Moved,"advance to saved meal");
            p.Save(s);
        }
        Check(!p.Failed() && s.board.score == 1,"write original branch");
    }
    auto meal = s.board;
    fs::permissions(source, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                    fs::perm_options::remove);
    {
        Simulation preview(123);
        Progress p;
        p.Open(source,preview,{},true);
        Check(!p.Failed() && preview.board == meal && preview.StepsLeft() == 5,
              "read-only progress capture restores board and history");
    }
    {
        Simulation imported(123);
        Progress p;
        p.Open(file,imported,source);
        Check(!p.Failed() && imported.mode == Mode::Paused && imported.board == meal &&
              imported.StepsLeft() == 5 && imported.best == 1 && imported.safety,"import packed board and history");
        Check(imported.Undo() && imported.board.score == 0,"undo imported meal");
        p.Save(imported);
    }
    fs::permissions(source, fs::perms::owner_write, fs::perm_options::add);
    {
        Simulation resumed;
        Progress p;
        p.Open(file,resumed,source);
        Check(!p.Failed() && resumed.mode == Mode::Paused && resumed.StepsLeft() == 4 &&
              resumed.best == 1 && resumed.safety,"local branch takes precedence, frozen reopens paused");
        resumed.Menu();
        Check(resumed.Press(Right) == Step::Moved && resumed.board == meal,"replay imported RNG and tree timer");
        resumed.ToggleSafety();
        p.Save(resumed);
    }
    {
        Simulation resumed;
        Progress p;
        p.Open(file,resumed);
        Check(!resumed.safety && resumed.board == meal,"save safety with replay");
        for (int i = 0; i < 5; ++i) Check(resumed.Undo(),"rewind after reopening");
        Check(resumed.board == opening && resumed.best == 1,"oldest imported state");
        resumed.Reset();
        p.Save(resumed);
    }
    {
        Simulation resumed;
        Progress p;
        p.Open(file,resumed,source);
        Check(resumed.mode == Mode::Ready && !resumed.StepsLeft() && resumed.best == 1,"reset persists without reimport");
        resumed.ToggleSafety();
        resumed.board.cells[resumed.board.trees[0]+2] = Cell::Apple(Red);
        constexpr Direction path[]{Right,Right,Down,Down,Left,Left,Up,Up};
        for (int i = 0; i < historyLimit+13; ++i) {
            if (i == 13) opening = resumed.board;
            Check(resumed.Press(path[i%8]) == Step::Moved,"advance saved ring");
            if (i >= historyLimit-1) p.Save(resumed);
        }
        Check(!p.Failed(),"commit wrapped history");
    }
    {
        Simulation resumed;
        Progress p;
        p.Open(file,resumed);
        for (int i = 0; i < historyLimit; ++i) Check(resumed.Undo(),"reload wrapped history");
        Check(resumed.board == opening && !resumed.Undo(),"saved ring boundary");
    }
    // Damage only the newest history slot. The previous root still has four valid moves.
    {
        xx::LMDB env;
        xx::LMDBOptions options;
        options.flags = MDB_NOSUBDIR;
        options.mapSize = 32u << 20;
        options.maxReaders = 126;
        options.mode = 0600;
        Check(env.Init(source, options) == MDB_SUCCESS, "open test fixture");
        xx::LMDBTxn txn;
        MDB_dbi db{};
        uint32_t slot = 2+4;
        Check(txn.Begin(env, 0) == MDB_SUCCESS && txn.OpenDbi(db) == MDB_SUCCESS,
              "open test fixture transaction");
        std::string_view value;
        Check(txn.Get(db, xx::LMDBView(slot), value) == MDB_SUCCESS, "locate last move");
        std::string bytes(value);
        bytes.back() ^= 1;
        Check(txn.Put(db, xx::LMDBView(slot), bytes) == MDB_SUCCESS, "damage last checksum");
        Check(txn.Commit() == MDB_SUCCESS, "commit damaged checksum");
    }
    {
        Simulation previous;
        Progress p;
        p.Open(source,previous);
        Check(!p.Failed() && previous.StepsLeft() == 4 && previous.board.head == start+4 &&
              previous.board.score == 0 && previous.best == 0,"fallback to previous complete checkpoint");
    }
    fs::remove_all(dir);
}

void Steering() {
    Simulation s;
    auto& b = s.board;
    s.Press(Right);
    s.Press(Left);
    s.Press(Up);
    s.Press(Up);
    s.Press(Down);
    s.Press(Left);
    Advance(s,300,Right);
    Check(b.head == start+1-cols, "first queued turn");
    Advance(s,300,Right);
    Check(b.head == start-cols && b.direction == Left, "second turn ignores stale hold");
    s.Press(Down);
    s.Space();
    auto frozen = b;
    Advance(s,1200);
    Check(b == frozen && s.ClockFrozen(), "freeze stops movement and animation");
    s.Menu();
    s.Press(Right);
    Check(b == frozen && s.mode == Mode::Paused && s.ClockFrozen(), "frozen menu retains the frame");
    s.Menu();
    s.Space();
    Advance(s,300);
    Check(b.direction == Left, "freeze clears queued input");
    s.Menu();
    Check(s.mode == Mode::Paused && !s.ClockFrozen(), "menu entered from play animates");
    s.Reset();
    s.ToggleSafety();
    s.speed = 200;
    s.Press(Right);
    s.Press(Right);
    Advance(s,299,Right);
    Check(b.head == start+2, "manual taps and first hold delay");
    Advance(s,1,Right);
    Check(b.head == start+3, "first repeat at normal pace");
    Advance(s,149,Right);
    Check(b.head == start+3, "no early accelerated repeat");
    Advance(s,1,Right);
    Check(b.head == start+4, "repeat at selected speed");
    Advance(s,500);
    s.Press(Left);
    Check(b.head == start+4, "release and reverse");
    for (auto obstacle : {Cell{Kind::Tree}, Cell::Body(2), Cell{Kind::Skin,White,1,2}}) {
        b.cells[b.head+1] = obstacle;
        auto prior = b;
        Check(s.Press(Right) == Step::Blocked && s.Update(50,Right) == Step::Idle, "manual block latch");
        Check(b == prior && s.StepsLeft() == 4, "blocked move consumes nothing");
        s.Update(1);
    }
    s.ToggleSafety();
    Check(s.Press(Right) == Step::Lost && s.StepsLeft() == 4, "automatic collision");
    Check(s.Undo() && b.head == start+3, "rewind after death");
    b.cells[b.head+1] = Cell::Body(1);
    Check(s.Press(Right) == Step::Moved, "tail vacates on entry");
    s.Reset();
    b.head = At(32,16);
    Check(s.Press(Right) == Step::Lost, "wall collision");
}

void TurnCapacity() {
    Simulation s;
    auto& b = s.board;
    s.Space();
    Check(s.Update(0,Up) == Step::Moved && b.head == start-cols, "held key starts a stationary snake");
    s.Reset();
    s.Press(Right);
    for (int i = 0; i < 16; ++i) s.Press(i%2 ? Right : (i%4 ? Down : Up));
    for (int i = 0; i < 15; ++i) {
        // Remove random fruit and trees along the test route.
        for (auto& cell : b.cells) if (cell.kind != Kind::Body) cell = {};
        Advance(s,300);
        Check(b.direction == (i%2 || i == 14 ? Right : i%4 ? Down : Up), "14 buffered turns, one per step");
    }
}

void Orchard() {
    Simulation s(42);
    s.ToggleSafety();
    auto& b = s.board;
    b.Init(42,3,0);
    b.treeSteps = 4;
    b.cells[b.trees[1]+2*cols] = Cell::Apple(Red);
    s.Press(Right);
    Check(Count(b,Kind::Apple) == 4, "two barren trees refill while stocked tree skips");
    for (int t = 0; t < b.stage; ++t) {
        int fruits{};
        for (int y = -3; y <= 3; ++y) for (int x = -3; x <= 3; ++x)
            fruits += b.cells[b.trees[t]+At(x,y)].kind == Kind::Apple;
        Check(fruits == 1, "one apple per ring");
    }
    for (auto c : {Cell{Kind::Skin,White,1,2}, Cell{Kind::Skin,White,1,0}, Cell::Apple(), Cell::Apple(Orange)}) {
        s.Reset();
        b.Init(42,1,0);
        b.treeSteps = 4;
        b.cells[400] = c;
        s.Press(Right);
        Check(b.cells[400] == Cell::Apple(c.tier == Orange ? Red : Green), "tree skin conversion and tier upgrade");
    }
    s.Reset();
    b.Init(42,1,0);
    b.treeSteps = 4;
    b.head = b.trees[0]+2;
    b.cells[b.head+1] = Cell::Apple(Red);
    s.Press(Right);
    Check(b.score == 32 && Count(b,Kind::Apple) == 2, "red eaten on tree tick still suppresses that tree");
}

void Growth() {
    Simulation s;
    s.ToggleSafety();
    auto& b = s.board;
    for (int tier = White; tier <= Red; ++tier) {
        s.Reset();
        b.cells[start+1] = Cell::Apple(Tier(tier));
        s.Press(Right);
        Check(b.score == 1 << tier && b.length == 6 && b.whites == (tier == White), "tier points and growth");
    }
    for (int decay : {0,1}) {
        s.Reset();
        b.whites = 2;
        b.cells[start+1] = {Kind::Skin,White,1,uint16_t(decay)};
        s.Press(Right);
        Check(b.whites == 2 && b.score == 1 && b.length == 6 && Count(b,Kind::Apple) == 2, "skin meal including exact expiry");
    }
    for (int whites = 0; whites < 9; ++whites) {
        s.Reset();
        b.whites = whites;
        for (auto& c : b.cells) if (c.kind != Kind::Body) c = {Kind::Skin};
        b.cells[start+1] = Cell::Apple();
        b.cells[0] = {Kind::Skin,White,1,5};
        s.Press(Right);
        Check(Count(b,Kind::Apple) == 1 && b.cells[0] == Cell::Apple(whites%3 == 2 ? Blue : Green),
              "global roll skips edible skin, every third white rolls twice");
    }
    s.Reset();
    for (auto& c : b.cells) if (c.kind != Kind::Body) c = {Kind::Skin};
    b.cells[start+1] = Cell::Apple();
    b.cells[0] = Cell::Apple(Red);
    s.Press(Right);
    Check(b.cells[0] == Cell::Apple(Red) && Count(b,Kind::Apple) == 1, "global red cap");
    s.Reset();
    for (auto& c : b.cells) if (c.kind != Kind::Body) c = {Kind::Skin};
    b.cells[start+1] = Cell::Apple();
    s.Press(Right);
    b.cells[0] = b.cells[start+2] = {};
    s.Press(Right);
    Check(Count(b,Kind::Apple) == 0, "failed placement expires");
}

void Shedding() {
    Simulation s(42);
    s.ToggleSafety();
    auto& b = s.board;
    for (int i = 0; i < 5; ++i) {
        b.cells[b.head+1] = Cell::Apple();
        s.Press(Right);
    }
    Check(b.length == 5 && b.sheds == 1 && b.Goal() == 12 && Count(b,Kind::Skin) == 5, "first shed");
    auto tail = At(14,9);
    Check(b.cells[tail].skinId == 1 && b.Links(tail) == (1<<Up) && b.Links(start) == (1<<Left),
          "cut face stops at retained body");
    auto shed = b;
    Check(s.Undo() && s.Press(Right) == Step::Moved && b == shed, "rewind reproduces skin pattern and cut");
    b.cells[tail-cols].skinId = 2;
    Check(!b.Links(tail), "other sheds do not cover a cut");
    b.cells[tail-cols].skinId = 1;
    Check(b.cells[tail].decay == 21 && b.cells[tail].links == (1<<Up) && b.cells[start].decay == 25,
          "preserve original bend and delay");
    for (int i = 0; i < 22; ++i) {
        auto dir = i < 6 ? Right : i < 11 ? Down : Left;
        int next = b.head + (dir == Right ? 1 : dir == Down ? cols : -1);
        b.cells[next] = {};
        b.treeSteps = 0;
        Check(s.Press(dir) == Step::Moved, "walk past shed");
        Check(s.events.ripened == (i == 20 ? tail : -1), "first decay cue only");
        Check(b.Links(tail) == (1<<Up), "decay boundary stays joined");
        Check(b.cells[tail].decay == std::max(20-i,0) && b.cells[tail-cols].decay == std::max(21-i,0), "decay tail first");
    }
    s.Reset();
    for (int stage = 1; stage <= endlessStage; ++stage) {
        int score = b.score;
        int sheds = stage + 1;
        for (int i = 0; i < sheds; ++i) {
            b.cells.fill({Kind::Skin});
            b.head = At(26,7);
            b.length = b.Goal()-1;
            for (int j = 0; j < b.length; ++j) b.cells[b.head-j] = Cell::Body(b.length-j);
            b.cells[b.head+1] = Cell::Apple();
            b.treeSteps = 0;
            s.Press(Right);
            Check(Count(b,Kind::Body) == 5 && !Count(b,Kind::Apple), "fresh skin protected from refill");
        }
        if (stage == endlessStage) {
            Check(s.mode == Mode::Playing && b.Pace() == 108, "endless level pace");
        } else {
            Check(s.mode == Mode::Cleared, "stage clear");
            s.Space();
            Check(b.stage == stage+1 && b.score == score+sheds && !b.sheds && !s.StepsLeft(), "stage carry and new history");
        }
    }
    s.ToggleSafety();
    b.cells[b.head+1] = {Kind::Tree};
    Advance(s,150);
    Check(s.mode == Mode::Lost, "loss on endless stage");
    s.Space();
    Check(b.stage == endlessStage && !b.score && s.best && b.length == 5, "retry current stage");
}

void AnimationTiming() {
    Board board;
    AnimationClock time;
    time.Advance(90,200,board);
    Check(time.ms == 90 && time.flow == 100000, "only prism speed uses the frame cap");
    time.Advance(50,0,board);
    Check(time.ms == 140 && time.flow == 100000, "zero prism speed keeps other animation running");
    board.stage = endlessStage;
    board.sheds = 1;
    time.Advance(50,100,board);
    Check(time.flow == 155000, "endless flow follows level");
    board.sheds = 99;
    time.Advance(50,400,board);
    Check(time.flow == 1355000, "endless flow capped at six times base speed");
    board.stage = 6;
    time.flow = AnimationClock::period - 1000;
    time.Advance(2,100,board);
    Check(time.flow == 1000, "fixed-stage flow wraps at one period");
}

void Sliders() {
    for (auto& slider : sliders) {
        Check(slider.Thumb(slider.minimum) == -160 && slider.Thumb(slider.maximum) == 160, "slider bounds");
        Check(slider.Drag(-200) == slider.minimum && slider.Drag(200) == slider.maximum, "drag clamps");
        int center = slider.Thumb(slider.initial);
        for (int x = center-5; x <= center+5; ++x) Check(slider.Drag(x) == slider.initial, "default snap");
        for (int x = -160; x < 160; ++x) Check(slider.Drag(x) <= slider.Drag(x+1), "drag is monotonic");
    }
    Check(Track(Music).Thumb(20) == 96 && Track(Music).Drag(-32) == 10, "fine music control");
    Check(Track(Brightness).Drag(80) == 316 && Track(Brightness).Drag(-80) == 32, "log exposure");
    Check(Track(Speed).Drag(-80) == 55 && Track(Speed).Drag(80) == 150, "centered speed");
}
} // namespace

int main() {
    AnimationTiming();
    Sliders();
    Opening();
    History();
    Persistence();
    Steering();
    TurnCapacity();
    Orchard();
    Growth();
    Shedding();
    std::puts("Snake CPU tests passed: seed replay, steering, safety, orchard, meals, shedding, stages, autosave, import and rewind.");
}
