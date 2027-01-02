#include "storage.h"
#include <zstd.h>
#include <atomic>
#include <thread>

namespace terra {
namespace {

void Check(int result) {
    if (result != MDB_SUCCESS) throw std::runtime_error(xx::LMDBError(result));
}

// Keep the original six-word on-disk layout. The seed belongs to the saved world.
struct WorldInfo {
    uint64_t version{1}, width{Terrain::width}, height{Terrain::height}, side{Terrain::side};
    uint64_t seed{}, spawnY{};
};
static_assert(sizeof(WorldInfo) == 6 * sizeof(uint64_t));

struct Transaction {
    xx::LMDBTxn txn;
    MDB_dbi db{};
    static constexpr std::string_view worldKey = "world";

    explicit Transaction(xx::LMDB const& lmdb) {
        Check(txn.Begin(lmdb, 0));
        Check(txn.OpenDbi(db));
    }
    void Commit() { Check(txn.Commit()); }

    void WriteCompressed(uint32_t id, std::vector<uint8_t> const& bytes) {
        Check(txn.Put(db, xx::LMDBView(id),
                      {reinterpret_cast<char const*>(bytes.data()), bytes.size()}));
    }

    void WriteWorldInfo(Terrain const& world) {
        WorldInfo info;
        info.seed = world.seed;
        info.spawnY = uint64_t(world.start.y / Terrain::tile);
        Check(txn.Put(db, worldKey, xx::LMDBView(info)));
    }

    void Write(uint32_t id, Terrain::Cells const& cells) {
        std::vector<uint8_t> buffer(ZSTD_compressBound(cells.size()));
        auto n = ZSTD_compress(buffer.data(), buffer.size(), cells.data(), cells.size(), 1);
        if (ZSTD_isError(n)) throw std::runtime_error("Terra: compression failed");
        buffer.resize(n);
        WriteCompressed(id, buffer);
    }

    void Read(uint32_t id, Terrain::Cells& cells) {
        std::string_view data;
        Check(txn.Get(db, xx::LMDBView(id), data));
        auto n = ZSTD_decompress(cells.data(), cells.size(), data.data(), data.size());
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

xx::LMDBOptions Options() {
    xx::LMDBOptions options;
    options.mapSize = size_t(2) << 30;
    options.maxReaders = 126;
    return options;
}

void Storage::Open(std::filesystem::path const& dir, Terrain& world, uint64_t initialSeed) {
    directory = dir;
    std::filesystem::create_directories(dir);
    Check(lmdb.Init(dir, Options()));
    world.chunks.resize(Terrain::cols * Terrain::rows);
    Transaction tx(lmdb);
    std::string_view data;
    int result = tx.txn.Get(tx.db, tx.worldKey, data);
    if (result == MDB_NOTFOUND) {
        MDB_stat stat{};
        Check(tx.txn.Stat(tx.db, stat));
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
        if (data.size() != sizeof(info)) throw std::runtime_error("Terra: invalid metadata");
        memcpy(&info, data.data(), sizeof(info));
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
        std::filesystem::create_directories(temporary);
        xx::LMDB candidate;
        Check(candidate.Init(temporary, Options()));
        Transaction tx(candidate);
        tx.WriteWorldInfo(rebuilt);
        auto compressed = CompressChunks(rebuilt.chunks.size(), [&](size_t id) -> Terrain::Cells const& { return rebuilt.chunks[id].cells; });
        for (auto& chunk : compressed) tx.WriteCompressed(chunk.id, chunk.bytes);
        tx.Commit();
    }

    // Closing LMDB before the directory rename is required on Windows.
    lmdb.Close();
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
        Check(lmdb.Init(directory, Options()));
        throw;
    }
    Check(lmdb.Init(directory, Options()));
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
        Transaction tx(lmdb);
        auto compressed = CompressChunks(pending.size(), [&](size_t i) -> Terrain::Cells const& { return pending[i].cells; });
        for (auto& chunk : compressed) tx.WriteCompressed(pending[chunk.id].id, chunk.bytes);
        tx.Commit();
    });
    if (wait) Finish(world);
}

} // namespace terra
