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
using Health = Universe::Health;
using ChunkData = Universe::ChunkData;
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
    bool Read(Universe& world, LoadProgress& progress) {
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
        // Only the transaction owner calls LMDB. The mapped bytes stay valid
        // until all workers return, before this transaction is released.
        struct CompressedChunk { uint32_t id; MDB_val data; };
        std::vector<CompressedChunk> input;
        input.reserve(Universe::count);
        for (uint32_t id = 0; id < Universe::count; ++id) {
            MDB_val key{sizeof(id), &id};
            world.chunks[id] = {};
            int rc = mdb_get(txn.get(), db, &key, &data);
            if (rc == MDB_NOTFOUND) continue;
            Check(rc);
            input.push_back({id, data});
        }
        progress.RunParallel(LoadProgress::Reading, int(input.size()), [&](int i) {
            auto const& in = input[i];
            auto& chunk = world.chunks[in.id];
            ChunkData decoded;
            auto n = ZSTD_decompress(&decoded, sizeof(decoded), in.data.mv_data, in.data.mv_size);
            if (n != sizeof(Cells) && n != sizeof(ChunkData))
                throw std::runtime_error("Invalid star terrain chunk size");
            chunk.cells = std::make_unique<Cells>(decoded.cells);
            auto& cells = *chunk.cells;
            // MSVC's STL vectorizes these scans for bytes, but not for Cell enums.
            auto first = reinterpret_cast<unsigned char const*>(cells.data());
            auto last = first + cells.size();
            if (*std::max_element(first, last) >= terra::materialCount)
                throw std::runtime_error("Invalid star terrain chunk");
            chunk.occupied = uint32_t(cells.size() - std::count(first, last, static_cast<unsigned char>(vacuum)));
            if (!chunk.occupied) chunk.cells.reset();
            else if (n == sizeof(ChunkData)) {
                for (size_t j = 0; j < cells.size(); ++j) {
                    auto hp = decoded.health[j], full = Universe::MaxHealth(cells[j]);
                    if (hp > full || (!hp && full)) throw std::runtime_error("Invalid terrain health");
                }
                chunk.health = std::make_unique<Health>(decoded.health);
            }
        });
        return true;
    }

    struct Input { uint32_t id; Cells const* cells; Health const* health; };

    // One scratch buffer per worker. Retain only the compressed bytes while
    // the transaction owner waits to write the results in stable key order.
    void Write(std::vector<Input> const& input, LoadProgress* progress = nullptr) {
        if (progress) progress->Begin(LoadProgress::Compressing, int(input.size()));
        std::vector<std::vector<uint8_t>> bytes(input.size());
        std::atomic<size_t> next{};
        auto worker = [&] {
            std::vector<uint8_t> scratch(ZSTD_compressBound(sizeof(ChunkData)));
            for (size_t i; (i = next++) < input.size();) {
                auto cells = input[i].cells;
                if (!cells) continue;
                // Keep the original cell-only format for untouched chunks.
                ChunkData packed;
                void const* data = cells;
                size_t size = sizeof(Cells);
                if (input[i].health) {
                    packed.cells = *cells;
                    packed.health = *input[i].health;
                    data = &packed;
                    size = sizeof(packed);
                }
                auto n = ZSTD_compress(scratch.data(), scratch.size(), data, size, 1);
                if (ZSTD_isError(n)) throw std::runtime_error(ZSTD_getErrorName(n));
                bytes[i].assign(scratch.data(), scratch.data()+n);
                if (progress) progress->Advance();
            }
        };
        auto threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
        std::vector<std::future<void>> jobs;
        for (unsigned i = 1; i < threads && i < input.size(); ++i)
            jobs.push_back(std::async(std::launch::async, worker));
        worker();
        for (auto& job : jobs) job.get();
        if (progress) progress->Begin(LoadProgress::Writing, int(input.size()));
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
            if (progress) progress->Advance();
        }
    }

    void CommitWorld(Universe const& world, LoadProgress& progress) {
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
            if (auto cells = world.chunks[id].cells.get()) input.push_back({id, cells, world.chunks[id].health.get()});
        Write(input, &progress);
        progress.Begin(LoadProgress::Committing);
        Commit();
    }
};

} // namespace

void Storage::Open(fs::path const& dir, Universe& world, uint64_t initialSeed, LoadProgress& progress) {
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
    if (!tx.Read(world, progress)) {
        world.Generate(initialSeed, progress);
        tx.CommitWorld(world, progress);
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
            pending.push_back({i, c.revision,
                c.cells ? std::make_unique<Cells>(*c.cells) : nullptr,
                c.health ? std::make_unique<Health>(*c.health) : nullptr});
    }
    if (pending.empty()) return;
    writer = std::async(std::launch::async, [this] {
        Transaction tx(env.get());
        std::vector<Transaction::Input> input;
        for (auto& s : pending) input.push_back({s.id, s.cells.get(), s.health.get()});
        tx.Write(input);
        tx.Commit();
    });
    if (wait) Finish(world);
}

void Storage::Rebuild(Universe& world, uint64_t seed, LoadProgress& progress) {
    Finish(world);
    Universe replacement;
    replacement.Generate(seed, progress);
    Transaction tx(env.get());
    Check(mdb_drop(tx.txn.get(), tx.db, 0));
    tx.CommitWorld(replacement, progress);
    world = std::move(replacement);
}

} // namespace terra_star
