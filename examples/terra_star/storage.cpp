#include "storage.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>
#include <zstd.h>

namespace terra_star {
namespace {

namespace fs = std::filesystem;
using Cells = Universe::Cells;
static_assert(sizeof(Body) == 20 && sizeof(Cells) == Universe::side * Universe::side);

void Check(int result) {
    if (result != MDB_SUCCESS) throw std::runtime_error(mdb_strerror(result));
}

struct Transaction {
    std::unique_ptr<MDB_txn, decltype(&mdb_txn_abort)> txn{nullptr, mdb_txn_abort};
    MDB_dbi db{};
    char name[11] = "terra_star";
    MDB_val header{sizeof(name)-1, name};

    explicit Transaction(MDB_env* env) {
        MDB_txn* t{};
        Check(mdb_txn_begin(env, nullptr, 0, &t));
        txn.reset(t);
        Check(mdb_dbi_open(t, nullptr, 0, &db));
    }
    void Commit() { Check(mdb_txn_commit(txn.release())); }

    struct WorldInfo {
        uint64_t version{1}, width{Universe::width}, side{Universe::side}, seed{}, bodies{};
    };

    // Absence of the Terra Star header is only valid in a completely empty DB.
    bool Read(Universe& world) {
        MDB_val data{};
        int result = mdb_get(txn.get(), db, &header, &data);
        if (result == MDB_NOTFOUND) {
            MDB_stat stat{};
            Check(mdb_stat(txn.get(), db, &stat));
            if (stat.ms_entries) throw std::runtime_error("Not a Terra Star world");
            return false;
        }
        Check(result);
        WorldInfo info;
        if (data.mv_size < sizeof(info)) throw std::runtime_error("Missing star catalogue");
        std::memcpy(&info, data.mv_data, sizeof(info));
        if (info.version != WorldInfo{}.version || info.width != Universe::width || info.side != Universe::side
            || !info.bodies || info.bodies > 1000000 || data.mv_size != sizeof(info) + info.bodies * sizeof(Body))
            throw std::runtime_error("Incompatible Terra Star world");
        world.seed = info.seed;
        world.bodies.resize(info.bodies);
        std::memcpy(world.bodies.data(), static_cast<char*>(data.mv_data)+sizeof(info), info.bodies*sizeof(Body));
        for (auto& b : world.bodies) {
            if (unsigned(b.x) >= info.width || unsigned(b.y) >= info.width || b.radius < 1
                || b.radius > Universe::width || unsigned(b.type) >= std::size(Body::names))
                throw std::runtime_error("Invalid body in star catalogue");
        }
        world.IndexGiants();
        for (uint32_t id = 0; id < Universe::count; ++id) {
            MDB_val key{sizeof(id), &id};
            auto& chunk = world.chunks[id];
            chunk = {};
            int rc = mdb_get(txn.get(), db, &key, &data);
            if (rc == MDB_NOTFOUND) continue;
            Check(rc);
            auto& cells = *(chunk.cells = std::make_unique_for_overwrite<Cells>());
            auto n = ZSTD_decompress(cells.data(), cells.size(), data.mv_data, data.mv_size);
            if (n != cells.size() || *std::max_element(cells.begin(), cells.end()) >= terra::materialCount)
                throw std::runtime_error("Invalid star terrain chunk");
            chunk.occupied = uint32_t(cells.size() - std::count(cells.begin(), cells.end(), vacuum));
            if (!chunk.occupied) chunk.cells.reset();
        }
        return true;
    }

    struct Input { uint32_t id; Cells const* cells; };

    // One scratch buffer per worker. Retain only the compressed bytes while
    // the transaction owner waits to write the results in stable key order.
    void Write(std::vector<Input> const& input) {
        std::vector<std::vector<uint8_t>> bytes(input.size());
        std::atomic<size_t> next{};
        auto worker = [&] {
            std::vector<uint8_t> scratch(ZSTD_compressBound(sizeof(Cells)));
            for (size_t i; (i = next++) < input.size();) {
                auto cells = input[i].cells;
                if (!cells) continue;
                auto n = ZSTD_compress(scratch.data(), scratch.size(), cells->data(), cells->size(), 1);
                if (ZSTD_isError(n)) throw std::runtime_error(ZSTD_getErrorName(n));
                bytes[i].assign(scratch.data(), scratch.data()+n);
            }
        };
        auto threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
        std::vector<std::future<void>> jobs;
        for (unsigned i = 1; i < threads && i < input.size(); ++i)
            jobs.push_back(std::async(std::launch::async, worker));
        worker();
        for (auto& job : jobs) job.get();
        for (size_t i = 0; i < input.size(); ++i) {
            auto id = input[i].id;
            MDB_val key{sizeof(id), &id};
            if (!input[i].cells) {
                int rc = mdb_del(txn.get(), db, &key, nullptr);
                if (rc != MDB_NOTFOUND) Check(rc);
            } else {
                MDB_val value{bytes[i].size(), bytes[i].data()};
                Check(mdb_put(txn.get(), db, &key, &value, 0));
            }
        }
    }

    void WriteWorld(Universe const& world) {
        WorldInfo info;
        info.seed = world.seed;
        info.bodies = world.bodies.size();
        std::vector<char> buf(sizeof(info) + info.bodies*sizeof(Body));
        std::memcpy(buf.data(), &info, sizeof(info));
        std::memcpy(buf.data()+sizeof(info), world.bodies.data(), info.bodies*sizeof(Body));
        MDB_val data{buf.size(), buf.data()};
        Check(mdb_put(txn.get(), db, &header, &data, 0));
        std::vector<Input> input;
        for (uint32_t id = 0; id < Universe::count; ++id)
            if (auto cells = world.chunks[id].cells.get()) input.push_back({id, cells});
        Write(input);
    }
};

} // namespace

void Storage::Open(fs::path const& dir, Universe& world, uint64_t initialSeed) {
    directory = fs::absolute(dir).lexically_normal();
    if (!directory.has_filename()) directory = directory.parent_path();
    fs::create_directories(directory);
    MDB_env* handle{};
    Check(mdb_env_create(&handle));
    env.reset(handle);
    Check(mdb_env_set_mapsize(handle, size_t(3) << 30));
    auto path = directory.u8string();
    Check(mdb_env_open(handle, reinterpret_cast<char const*>(path.c_str()), 0, 0664));
    Transaction tx(handle);
    if (!tx.Read(world)) {
        world.Generate(initialSeed);
        tx.WriteWorld(world);
        tx.Commit();
    }
}

void Storage::Finish(Universe& world) {
    if (!writer.valid()) return;
    writer.get();
    for (auto& s : pending) world.chunks[s.id].savedRevision = s.revision;
    pending.clear();
}

void Storage::Save(Universe& world, bool wait) {
    if (writer.valid() && !wait && writer.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    Finish(world);
    pending.clear();
    for (uint32_t i = 0; i < Universe::count; ++i) {
        auto& c = world.chunks[i];
        if (c.revision != c.savedRevision)
            pending.push_back({i, c.revision, c.cells ? std::make_unique<Cells>(*c.cells) : nullptr});
    }
    if (pending.empty()) return;
    writer = std::async(std::launch::async, [this] {
        Transaction tx(env.get());
        std::vector<Transaction::Input> input;
        for (auto& s : pending) input.push_back({s.id, s.cells.get()});
        tx.Write(input);
        tx.Commit();
    });
    if (wait) Finish(world);
}

void Storage::Rebuild(Universe& world, uint64_t seed) {
    Finish(world);
    Universe replacement;
    replacement.Generate(seed);
    // Keep the last committed snapshot. Never recursively delete a sibling of
    // a user-supplied --world directory, or rename the live database away.
    auto backup = directory;
    backup += ".backup";
    auto marker = backup / ".terra_star";
    if (fs::create_directory(backup)) fs::create_directory(marker);
    if (!fs::is_directory(marker)) throw std::runtime_error("Backup directory belongs to another application");
    auto temp = marker / "data.mdb";
    fs::remove(temp);
    auto path = marker.u8string();
    Check(mdb_env_copy2(env.get(), reinterpret_cast<char const*>(path.c_str()), MDB_CP_COMPACT));
    fs::rename(temp, backup / "data.mdb");

    Transaction tx(env.get());
    Check(mdb_drop(tx.txn.get(), tx.db, 0));
    tx.WriteWorld(replacement);
    tx.Commit();
    world = std::move(replacement);
}

} // namespace terra_star
