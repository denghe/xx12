#include "progress.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <cerrno>

namespace snake {
namespace {
using Word = uint32_t;
constexpr Word capacity = historyLimit + 1;
constexpr Word apple = 0x20000000, shell = 0x40000000, edible = 0x60000000, tree = 0x80000000;
constexpr Word currentVersion = 0x534e0003;

// Original GPU GameState, in 32-bit words. Transient input, popups and sound
// events occupy space in the file but must not play again after a restart.
struct Record {
    Word version{currentVersion}, serial{}, next{};
    Word mode{}, head{}, direction{}, length{}, apples{}, score{}, best{}, seed{};
    Word elapsed{}, safety{}, count{}, eatenCell{cellCount}, eatenMs{}, lostMs{}, whites{}, sheds{};
    Word stage{}, treeCount{}, treeTurn{}, trees[endlessStage]{}, treeSteps{};
    Word transient[3 + 3*24 + 1 + 13]{};
    Word cells[cellCount]{};
    Word checksum{};
};
static_assert(sizeof(Record) == 2724 && offsetof(Record,cells) == 119*4);
constexpr size_t oldSize = sizeof(Record) - cols*sizeof(Word);

Word Digest(void const* bytes, size_t size) {
    Word hash = 2166136261u;
    auto p = static_cast<unsigned char const*>(bytes);
    for (size_t i = 0; i < size; ++i) hash = (hash ^ p[i])*16777619u;
    return hash;
}

Record Encode(Board const& b, Mode mode, int best, bool safety) {
    Record r;
    constexpr Word modes[]{0,1,2,2,3,4}; // Frozen and paused both reopen in the menu.
    r.mode = modes[int(mode)];
    r.head = b.head;
    r.direction = b.direction;
    r.length = b.length;
    r.score = b.score;
    r.best = best;
    r.seed = b.seed;
    r.safety = safety;
    r.whites = b.whites;
    r.sheds = b.sheds;
    r.stage = r.treeCount = b.stage;
    std::copy(b.trees.begin(),b.trees.end(),r.trees);
    r.treeSteps = b.treeSteps;
    for (int i = 0; i < cellCount; ++i) {
        auto& c = b.cells[i];
        switch (c.kind) {
        case Kind::Empty: break;
        case Kind::Body: r.cells[i] = c.age; break;
        case Kind::Tree: r.cells[i] = tree; break;
        case Kind::Apple: r.cells[i] = apple | c.tier; ++r.apples; break;
        case Kind::Skin:
            r.cells[i] = (c.decay ? shell : edible) | (Word(c.skinId)<<24) |
                         (Word(c.decay)<<14) | (Word(c.links)<<10) | c.age;
            break;
        }
    }
    return r;
}

bool Decode(void const* data, size_t size, Record& r, Board& b) {
    if (size != sizeof(r) && size != oldSize && size != sizeof(r)-9*4) return false;
    auto bytes = static_cast<unsigned char const*>(data);
    Word checksum;
    size -= sizeof(checksum);
    std::memcpy(&checksum,bytes+size,sizeof(checksum));
    if (Digest(bytes,size) != checksum) return false;
    r = {};
    if (size == offsetof(Record,checksum)-9*4) {
        // Pre-campaign saves have just one tree centre in place of the stage block.
        constexpr auto at = offsetof(Record,stage);
        std::memcpy(&r,bytes,at);
        if (r.version != 0x534e0002) return false;
        r.stage = r.treeCount = 1;
        std::memcpy(r.trees,bytes+at,4);
        std::memcpy(&r.treeSteps,bytes+at+4,size-at-4);
        r.sheds = std::min(r.sheds,1u);
    } else {
        std::memcpy(&r,bytes,size);
        if (size == oldSize-4) {
            if (r.version != 0x534e0001) return false;
            // The old 16-row board used nine age bits; the new last row stays empty.
            for (auto& v : r.cells) if (v >= 0x10000000u) v = (v & 511u) | ((v & ~511u)<<1);
        } else if (r.version != currentVersion) return false;
    }
    if (r.mode > 7 || r.direction >= None || r.head >= cellCount || r.safety > 1 ||
        r.length < initialLength || r.length > cellCount || r.cells[r.head] != r.length ||
        r.next >= capacity || r.count > historyLimit || r.treeSteps >= 5 ||
        r.stage < 1 || r.stage > endlessStage || r.treeCount != r.stage ||
        (r.mode == 4 && r.stage == endlessStage) || r.sheds > cellCount ||
        r.score > INT32_MAX-32 || r.best > INT32_MAX || r.whites >= INT32_MAX) return false;
    b = {};
    b.stage = r.stage;
    for (int j = 0; j < b.stage; ++j) {
        auto center = r.trees[j];
        // Refill scans a 7x7 square without per-cell bounds checks.
        if (center%cols < 3 || center%cols >= cols-3 || center/cols < 3 || center/cols >= rows-3) return false;
        b.trees[j] = center;
    }
    b.head = r.head;
    b.direction = Direction(r.direction);
    b.length = r.length;
    b.score = r.score;
    b.seed = r.seed;
    b.whites = r.whites;
    b.sheds = r.sheds;
    b.treeSteps = r.treeSteps;
    std::array<bool,cellCount+1> ages{};
    Word bodies{};
    for (int i = 0; i < cellCount; ++i) {
        Word v = r.cells[i];
        if (!v) continue;
        auto& c = b.cells[i];
        switch (v & 0xe0000000u) {
        case 0:
            if (v > r.length || ages[v]) return false;
            ages[v] = true;
            ++bodies;
            c = Cell::Body(v);
            break;
        case apple:
            if (v > apple+Red) return false;
            c = Cell::Apple(Tier(v-apple));
            break;
        case tree: c.kind = Kind::Tree; break;
        case shell: case edible:
            c.kind = Kind::Skin;
            c.age = v & 1023;
            c.links = (v>>10) & 15;
            c.decay = (v>>14) & 1023;
            c.skinId = (v>>24) & 31;
            if (!c.age || c.age > cellCount || bool(c.decay) != ((v & 0xe0000000u) == shell)) return false;
            break;
        default: return false;
        }
    }
    return bodies == r.length;
}

void Check(int code) { if (code) throw code; }

using Environment = std::unique_ptr<MDB_env,decltype(&mdb_env_close)>;
Environment Connect(std::filesystem::path const& file, bool readOnly) {
    MDB_env* raw{};
    Check(mdb_env_create(&raw));
    Environment env(raw,mdb_env_close);
    Check(mdb_env_set_mapsize(raw,32u<<20));
    auto name = file.u8string();
    Check(mdb_env_open(raw,reinterpret_cast<char const*>(name.c_str()),MDB_NOSUBDIR | (readOnly ? MDB_RDONLY : 0),0600));
    return env;
}

struct Transaction {
    std::unique_ptr<MDB_txn,decltype(&mdb_txn_abort)> txn{nullptr,mdb_txn_abort};
    MDB_dbi db{};
    explicit Transaction(MDB_env* env, bool readOnly) {
        MDB_txn* raw{};
        Check(mdb_txn_begin(env,nullptr,readOnly ? MDB_RDONLY : 0,&raw));
        txn.reset(raw);
        Check(mdb_dbi_open(raw,nullptr,0,&db));
    }
    bool Read(Word slot, Record& r, Board& b) {
        MDB_val key{sizeof(slot),&slot}, data{};
        int result = mdb_get(txn.get(),db,&key,&data);
        if (result == MDB_NOTFOUND) return false;
        Check(result);
        return Decode(data.mv_data,data.mv_size,r,b);
    }
    void Put(Word slot, Record& r) {
        r.checksum = Digest(&r,offsetof(Record,checksum));
        MDB_val key{sizeof(slot),&slot}, data{sizeof(r),&r};
        Check(mdb_put(txn.get(),db,&key,&data,0));
    }
};
} // namespace

void Progress::Fail(int code) {
    failed = true;
    std::fprintf(stderr,"Snake progress: %s (%d)\n",code < 0 ? mdb_strerror(code) : "file error",code);
}

void Progress::Open(std::filesystem::path const& file, Simulation& sim,
                    std::filesystem::path const& original, bool readOnly) {
    *this = Progress{};
    // Never publish a partially decoded branch. Try the previous checkpoint
    // when either the newest root or one of its referenced slots is damaged.
    auto recover = [&](auto read, bool imported) {
        Record roots[2];
        Board boards[2];
        bool valid[]{read(0,roots[0],boards[0]),read(1,roots[1],boards[1])};
        int newest = valid[1] && (!valid[0] || roots[1].serial > roots[0].serial);
        for (int index : {newest,1-newest}) {
            if (!valid[index]) continue;
            auto& r = roots[index];
            std::deque<Board> history;
            Word first = (r.next+capacity-r.count)%capacity;
            for (Word i = 0; i < r.count; ++i) {
                Record past;
                Board b;
                if (!read(2+(first+i)%capacity,past,b)) break;
                history.push_back(b);
            }
            if (history.size() != r.count) continue;
            sim.Stop();
            sim.frozenMenu = false;
            sim.events = {};
            sim.board = boards[index];
            sim.best = r.best;
            sim.safety = r.safety != 0;
            sim.mode = !r.mode ? Mode::Ready : r.mode == 4 ? Mode::Cleared :
                       r.mode == 3 || r.mode == 7 ? Mode::Lost : Mode::Paused;
            sim.history.swap(history);
            sim.firstSlot = first;
            sim.savedSteps = imported ? 0 : sim.StepsLeft();
            if (!imported) { serial = r.serial; Remember(sim); }
            return;
        }
        throw int(MDB_CORRUPTED);
    };
    auto load = [&](MDB_env* db, bool imported) {
        Transaction t(db,true);
        if (!imported) revision = mdb_txn_id(t.txn.get());
        MDB_stat stats{};
        Check(mdb_stat(t.txn.get(),t.db,&stats));
        if (!stats.ms_entries) return false;
        recover([&](Word slot, Record& r, Board& b) { return t.Read(slot,r,b); },imported);
        return true;
    };
    try {
        if (file.empty()) throw int(EINVAL);
        if (!readOnly && !file.parent_path().empty()) std::filesystem::create_directories(file.parent_path());
        if (!readOnly || std::filesystem::exists(file)) {
            env = Connect(file,readOnly);
            if (load(env.get(),false)) {
                if (readOnly) env.reset();
                return;
            }
        }
        if (readOnly) env.reset();
        sim.savedSteps = 0;
        if (!original.empty()) {
            auto source = std::filesystem::is_directory(original) ? original/"data.mdb" : original;
            auto legacy = source;
            legacy.replace_extension(".bin");
            bool found = false;
            if (std::filesystem::exists(source) && (!std::filesystem::exists(file) || !std::filesystem::equivalent(source,file))) {
                auto sourceEnv = Connect(source,true);
                found = load(sourceEnv.get(),true);
            }
            if (!found && std::filesystem::exists(legacy)) {
                std::ifstream input(legacy,std::ios::binary);
                recover([&](Word slot, Record& r, Board& b) {
                    std::array<char,oldSize> bytes;
                    input.clear();
                    input.seekg(slot*oldSize);
                    return input.read(bytes.data(),bytes.size()) && Decode(bytes.data(),bytes.size(),r,b);
                },true);
            }
        }
        if (!readOnly) Save(sim);
    } catch (int code) { env.reset(); Fail(code); }
      catch (std::filesystem::filesystem_error const& e) { env.reset(); Fail(e.code().value()); }
}

void Progress::Remember(Simulation const& sim) {
    mode = sim.mode;
    safety = sim.safety;
    steps = sim.StepsLeft();
    seed = sim.board.seed;
}

void Progress::Save(Simulation& sim) {
    if (!env || failed) return;
    int n = sim.StepsLeft();
    if (sim.savedSteps == n && steps == n && sim.mode == mode && sim.safety == safety && sim.board.seed == seed) return;
    try {
        Transaction t(env.get(),false);
        // Refuse to overwrite a branch another running instance has advanced.
        if (mdb_txn_id(t.txn.get()) != revision+1) throw int(MDB_BAD_TXN);
        for (int i = sim.savedSteps; i < n; ++i) {
            auto past = Encode(sim.history[i],Mode::Playing,sim.best,sim.safety);
            t.Put(2+(sim.firstSlot+i)%capacity,past);
        }
        auto root = Encode(sim.board,sim.mode,sim.best,sim.safety);
        root.next = (sim.firstSlot+n)%capacity;
        root.count = n;
        root.serial = serial+1;
        t.Put(root.serial%2,root);
        Check(mdb_txn_commit(t.txn.release()));
        ++revision;
        ++serial;
        sim.savedSteps = n;
        Remember(sim);
    } catch (int code) { Fail(code); }
}
} // namespace snake
