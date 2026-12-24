#include "storage.h"
#include <zstd.h>
#include <atomic>
#include <thread>

namespace terra {
namespace {

void Check(int result) {
    if (result != MDB_SUCCESS) throw std::runtime_error(mdb_strerror(result));
}

// Keep the original six-word on-disk layout. The seed belongs to the saved world.
struct WorldInfo {
    uint64_t version{1}, width{Terrain::width}, height{Terrain::height}, side{Terrain::side};
    uint64_t seed{}, spawnY{};
};
static_assert(sizeof(WorldInfo) == 6 * sizeof(uint64_t));

struct Transaction {
    std::unique_ptr<MDB_txn, decltype(&mdb_txn_abort)> txn{nullptr, mdb_txn_abort};
    MDB_dbi db{};
    char name[6] = "world";
    MDB_val worldKey{sizeof(name) - 1, name};

    explicit Transaction(MDB_env* env) {
        MDB_txn* t{};
        Check(mdb_txn_begin(env, nullptr, 0, &t));
        txn.reset(t);
        Check(mdb_dbi_open(t, nullptr, 0, &db));
    }
    void Commit() { Check(mdb_txn_commit(txn.release())); }

    void WriteCompressed(uint32_t id, std::vector<uint8_t> const& bytes) {
        MDB_val key{sizeof(id), &id}, data{bytes.size(), const_cast<uint8_t*>(bytes.data())};
        Check(mdb_put(txn.get(), db, &key, &data, 0));
    }

    void WriteWorldInfo(Terrain const& world) {
        WorldInfo info;
        info.seed = world.seed;
        info.spawnY = uint64_t(world.start.y / Terrain::tile);
        MDB_val data{sizeof(info), &info};
        Check(mdb_put(txn.get(), db, &worldKey, &data, 0));
    }

    void Write(uint32_t id, Terrain::Cells const& cells) {
        std::vector<uint8_t> buffer(ZSTD_compressBound(cells.size()));
        auto n = ZSTD_compress(buffer.data(), buffer.size(), cells.data(), cells.size(), 1);
        if (ZSTD_isError(n)) throw std::runtime_error("Terra: compression failed");
        buffer.resize(n);
        WriteCompressed(id, buffer);
    }

    void Read(uint32_t id, Terrain::Cells& cells) {
        MDB_val key{sizeof(id), &id}, data{};
        Check(mdb_get(txn.get(), db, &key, &data));
        auto n = ZSTD_decompress(cells.data(), cells.size(), data.mv_data, data.mv_size);
        if (n != cells.size())
            throw std::runtime_error("Terra: invalid chunk " + std::to_string(id));
    }
};

} // namespace

struct CompressedChunk {
    uint32_t id{};
    std::vector<uint8_t> bytes;
};

template<typename GetChunk>
std::vector<CompressedChunk> CompressChunks(size_t count, GetChunk&& getChunk) {
    std::vector<CompressedChunk> result(count);
    std::atomic<size_t> next{};
    std::mutex errorMutex;
    std::exception_ptr error;
    auto worker = [&] {
        try {
            for (;;) {
                {
                    std::lock_guard lock(errorMutex);
                    if (error) return;
                }
                auto id = next.fetch_add(1, std::memory_order_relaxed);
                if (id >= count) return;
                auto& out = result[id];
                out.id = uint32_t(id);
                auto const& cells = getChunk(id);
                out.bytes.resize(ZSTD_compressBound(cells.size()));
                auto n = ZSTD_compress(out.bytes.data(), out.bytes.size(), cells.data(), cells.size(), 1);
                if (ZSTD_isError(n)) throw std::runtime_error("Terra: compression failed");
                out.bytes.resize(n);
            }
        } catch (...) {
            std::lock_guard lock(errorMutex);
            if (!error) error = std::current_exception();
        }
    };
    auto threadCount = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    std::vector<std::jthread> workers;
    for (unsigned i = 1; i < threadCount; ++i) workers.emplace_back(worker);
    worker();
    workers.clear();
    if (error) std::rethrow_exception(error);
    return result;
}

MDB_env* CreateEnvironment(std::filesystem::path const& dir) {
    std::filesystem::create_directories(dir);
    MDB_env* handle{};
    Check(mdb_env_create(&handle));
    try {
        Check(mdb_env_set_mapsize(handle, size_t(2) << 30));
        auto path = dir.u8string();
        Check(mdb_env_open(handle, reinterpret_cast<char const*>(path.c_str()), 0, 0664));
    } catch (...) {
        mdb_env_close(handle);
        throw;
    }
    return handle;
}

void Storage::Open(std::filesystem::path const& dir, Terrain& world, uint64_t initialSeed) {
    directory = dir;
    env.reset(CreateEnvironment(dir));
    world.chunks.resize(Terrain::cols * Terrain::rows);
    Transaction tx(env.get());
    MDB_val data{};
    int result = mdb_get(tx.txn.get(), tx.db, &tx.worldKey, &data);
    if (result == MDB_NOTFOUND) {
        MDB_stat stat{};
        Check(mdb_stat(tx.txn.get(), tx.db, &stat));
        if (stat.ms_entries) throw std::runtime_error("Terra: missing world metadata");
        world.seed = initialSeed;
        world.Generate();
        tx.WriteWorldInfo(world);
        auto compressed = CompressChunks(world.chunks.size(), [&](size_t id) -> Terrain::Cells const& { return world.chunks[id].cells; });
        for (auto& chunk : compressed) tx.WriteCompressed(chunk.id, chunk.bytes);
        tx.Commit();
    } else {
        Check(result);
        WorldInfo info;
        if (data.mv_size != sizeof(info)) throw std::runtime_error("Terra: invalid metadata");
        memcpy(&info, data.mv_data, sizeof(info));
        if (info.version != WorldInfo{}.version || info.width != Terrain::width || info.height != Terrain::height
            || info.side != Terrain::side || info.spawnY >= Terrain::height)
            throw std::runtime_error("Terra: incompatible world metadata");
        world.seed = info.seed;
        world.start = {Terrain::size.x * .5f, info.spawnY * Terrain::tile};
        for (uint32_t id = 0; id < world.chunks.size(); ++id) tx.Read(id, world.chunks[id].cells);
    }
}

void Storage::Rebuild(Terrain& world, uint64_t seed) {
    // The old world is already persistent. Only join an in-flight incremental
    // checkpoint; do not compress and write it again before replacing it.
    Finish(world);
    Terrain rebuilt;
    rebuilt.chunks.resize(Terrain::cols * Terrain::rows);
    rebuilt.seed = seed;
    rebuilt.Generate();

    auto temporary = directory;
    temporary += ".rebuild.tmp";
    auto backup = directory;
    backup += ".backup";
    std::error_code ec;
    std::filesystem::remove_all(temporary, ec);
    if (ec) throw std::system_error(ec, "Terra: remove rebuild temporary directory");
    {
        auto candidate = std::unique_ptr<MDB_env, decltype(&mdb_env_close)>(CreateEnvironment(temporary), mdb_env_close);
        Transaction tx(candidate.get());
        tx.WriteWorldInfo(rebuilt);
        auto compressed = CompressChunks(rebuilt.chunks.size(), [&](size_t id) -> Terrain::Cells const& { return rebuilt.chunks[id].cells; });
        for (auto& chunk : compressed) tx.WriteCompressed(chunk.id, chunk.bytes);
        tx.Commit();
    }

    // Closing LMDB before the directory rename is required on Windows.
    env.reset();
    std::filesystem::remove_all(backup, ec);
    if (ec) throw std::system_error(ec, "Terra: remove old backup");
    try {
        std::filesystem::rename(directory, backup);
        try {
            std::filesystem::rename(temporary, directory);
        } catch (...) {
            std::filesystem::rename(backup, directory);
            throw;
        }
    } catch (...) {
        env.reset(CreateEnvironment(directory));
        throw;
    }
    env.reset(CreateEnvironment(directory));
    world = std::move(rebuilt);
}

void Storage::Finish(Terrain& world) {
    if (!writer.valid()) return;
    writer.get();
    for (auto& s : pending) world.chunks[s.id].savedRevision = s.revision;
    pending.clear();
}

void Storage::Save(Terrain& world, bool wait) {
    if (writer.valid() && !wait && writer.wait_for(0s) != std::future_status::ready) return;
    Finish(world);
    pending.clear();
    for (uint32_t id = 0; id < world.chunks.size(); ++id) {
        auto& chunk = world.chunks[id];
        if (chunk.revision != chunk.savedRevision)
            pending.emplace_back(id, chunk.revision, chunk.cells);
    }
    if (pending.empty()) return;
    writer = std::async(std::launch::async, [this] {
        Transaction tx(env.get());
        auto compressed = CompressChunks(pending.size(), [&](size_t i) -> Terrain::Cells const& { return pending[i].cells; });
        for (auto& chunk : compressed) tx.WriteCompressed(pending[chunk.id].id, chunk.bytes);
        tx.Commit();
    });
    if (wait) Finish(world);
}

} // namespace terra
