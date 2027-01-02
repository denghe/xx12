#include "storage.h"
#include <algorithm>
#include <atomic>
#include <cmath>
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
    if (result != MDB_SUCCESS) throw std::runtime_error(xx::LMDBError(result));
}

// Both full loads and the editor's restore brush validate the same two chunk formats.
void DecodeChunk(std::string_view data, Cells& cells, Universe::Chunk& chunk) {
    std::unique_ptr<Health> health;
    if (ZSTD_getFrameContentSize(data.data(), data.size()) == sizeof(Cells)) {
        if (ZSTD_decompress(cells.data(), sizeof(Cells), data.data(), data.size()) != sizeof(Cells))
            throw std::runtime_error("Invalid star terrain chunk size");
    } else {
        ChunkData decoded;
        auto n = ZSTD_decompress(&decoded, sizeof(decoded), data.data(), data.size());
        if (n == sizeof(ChunkData)) health = std::make_unique<Health>(decoded.health);
        else if (n != sizeof(Cells)) throw std::runtime_error("Invalid star terrain chunk size");
        cells = decoded.cells;
    }
    // MSVC vectorizes these scans for bytes, but not for Cell enums.
    auto first = reinterpret_cast<unsigned char const*>(cells.data());
    auto last = first + cells.size();
    if (*std::max_element(first, last) >= terra::materialCount)
        throw std::runtime_error("Invalid star terrain chunk");
    chunk.occupied = uint32_t(cells.size() - std::count(first, last, static_cast<unsigned char>(vacuum)));
    if (health) {
        for (size_t j = 0; j < cells.size(); ++j) {
            auto hp = (*health)[j], full = Universe::MaxHealth(cells[j]);
            if (hp > full || (!hp && full)) throw std::runtime_error("Invalid terrain health");
        }
        chunk.health = std::move(health);
    }
}

struct Transaction {
    xx::LMDBTxn txn;
    MDB_dbi db{};
    static constexpr std::string_view header = "terra_star";
    static constexpr std::string_view fogKey = "terra_star_fog";
    static constexpr std::string_view shipKey = "terra_star_ship";
    static constexpr std::string_view viewKey = "terra_star_view";
    static constexpr std::string_view cargoKey = "terra_star_cargo";

    void ReadCargo(Universe& world) {
        world.cargo = {};
        std::string_view data;
        int rc = txn.Get(db, cargoKey, data);
        if (rc == MDB_NOTFOUND) return; // a new or not-yet-saved world has an empty hold
        Check(rc);
        auto& counts = world.cargo.counts;
        if (data.size() != sizeof(counts)) throw std::runtime_error("Invalid cargo size");
        std::memcpy(counts.data(), data.data(), sizeof(counts));
        constexpr uint64_t limit = uint64_t(Universe::width)*Universe::width;
        for (int i=0; i<terra::materialCount; ++i) {
            if (counts[i] > limit-world.cargo.total || (counts[i] && !HasTreasure(Cell(i))))
                throw std::runtime_error("Invalid mineral cargo");
            world.cargo.total += counts[i];
        }
        world.cargo.savedTotal = world.cargo.total;
    }

    void WriteCargo(Universe::Cargo& cargo) {
        Check(txn.Put(db, cargoKey, xx::LMDBView(cargo.counts)));
    }

    struct ShipData {
        double x, y, heading, scale;
        uint64_t valid;
    };
    struct ViewData {
        double zoom;
        double minimapReduction;
        uint64_t valid;
    };

    void WriteView(Universe::ViewState const& state) {
        if (state.valid) {
            ViewData data{state.zoom, state.minimapReduction, 1};
            Check(txn.Put(db, viewKey, xx::LMDBView(data)));
        } else {
            int rc = txn.Del(db, viewKey);
            if (rc != MDB_NOTFOUND) Check(rc);
        }
    }

    void ReadView(Universe& world) {
        world.viewState = {};
        std::string_view data;
        int rc = txn.Get(db, viewKey, data);
        if (rc == MDB_NOTFOUND) return;
        Check(rc);
        ViewData saved{};
        if (data.size() != sizeof(ViewData)) throw std::runtime_error("Invalid view zoom");
        std::memcpy(&saved, data.data(), sizeof(saved));
        if (!saved.valid) return;
        if (!std::isfinite(saved.zoom) || saved.zoom <= 0 || saved.zoom > 1e6
            || !std::isfinite(saved.minimapReduction))
            throw std::runtime_error("Invalid view zoom");
        world.viewState.valid = true;
        world.viewState.zoom = saved.zoom;
        world.viewState.minimapReduction = std::clamp(saved.minimapReduction, 100.0, 10000.0);
        world.viewState.revision = world.viewState.savedRevision = 1;
    }

    void WritePose(Universe::ShipPose const& pose) {
        if (pose.valid) {
            ShipData data{pose.x, pose.y, pose.heading, pose.scale, 1};
            Check(txn.Put(db, shipKey, xx::LMDBView(data)));
        } else {
            int rc = txn.Del(db, shipKey);
            if (rc != MDB_NOTFOUND) Check(rc);
        }
    }

    void ReadPose(Universe& world) {
        world.shipPose = {};
        std::string_view data;
        int rc = txn.Get(db, shipKey, data);
        if (rc == MDB_NOTFOUND) return;
        Check(rc);
        ShipData saved{};
        if (data.size() != sizeof(ShipData)) throw std::runtime_error("Invalid ship pose");
        std::memcpy(&saved, data.data(), sizeof(saved));
        if (!saved.valid) return;
        if (!std::isfinite(saved.x) || !std::isfinite(saved.y) || !std::isfinite(saved.heading)
            || !std::isfinite(saved.scale) || saved.scale < 1.0 || saved.scale > 200.0
            || saved.x < 0 || saved.y < 0 || saved.x > Universe::width || saved.y > Universe::width)
            throw std::runtime_error("Invalid ship pose");
        world.shipPose.valid = true;
        world.shipPose.x = saved.x;
        world.shipPose.y = saved.y;
        world.shipPose.heading = saved.heading;
        world.shipPose.scale = saved.scale;
        world.shipPose.revision = world.shipPose.savedRevision = 1;
    }

    explicit Transaction(xx::LMDB& lmdb) {
        Check(txn.Begin(lmdb, 0));
        Check(txn.OpenDbi(db));
    }
    void Commit() { Check(txn.Commit()); }

    struct WorldInfo {
        uint64_t version{4}, width{Universe::width}, side{Universe::side}, seed{}, bodies{};
        uint64_t fogBlock{Universe::fogBlock};
    };
    static_assert(sizeof(WorldInfo) == 48);

    void PutFog(void const* words) {
        std::vector<uint8_t> compressed(ZSTD_compressBound(Universe::fogBytes));
        auto n = ZSTD_compress(compressed.data(), compressed.size(), words, Universe::fogBytes, 1);
        if (ZSTD_isError(n)) throw std::runtime_error(ZSTD_getErrorName(n));
        Check(txn.Put(db, fogKey, {reinterpret_cast<char const*>(compressed.data()), size_t(n)}));
    }

    // Absence of the Terra Star header is only valid in a completely empty DB.
    bool Read(Universe& world, LoadProgress& progress) {
        std::string_view data;
        int result = txn.Get(db, header, data);
        if (result == MDB_NOTFOUND) {
            MDB_stat stat{};
            Check(txn.Stat(db, stat));
            if (stat.ms_entries) throw std::runtime_error("Not a Terra Star world");
            return false;
        }
        Check(result);
        WorldInfo info{};
        if (data.size() < sizeof(info)) throw std::runtime_error("Missing star catalogue");
        std::memcpy(&info, data.data(), sizeof(info));
        if (info.version != WorldInfo{}.version
            || info.width != Universe::width || info.side != Universe::side
            || info.fogBlock != Universe::fogBlock || info.bodies > 1000000
            || data.size() != sizeof(info) + info.bodies * sizeof(Body))
            throw std::runtime_error("Incompatible Terra Star world");
        world.seed = info.seed;
        // A loaded world is a complete baked snapshot: it never reads or
        // validates the planet library again.
        world.planetLibrary.reset();
        world.bodies.resize(info.bodies);
        if (info.bodies) std::memcpy(world.bodies.data(), data.data()+sizeof(info), info.bodies*sizeof(Body));
        for (auto& b : world.bodies) {
            if (unsigned(b.x) >= info.width || unsigned(b.y) >= info.width || b.radius < 1
                || b.radius > Universe::width || unsigned(b.type) >= std::size(Body::names))
                throw std::runtime_error("Invalid body in star catalogue");
        }
        world.IndexGiants();
        {
            std::string_view fogData;
            Check(txn.Get(db, fogKey, fogData));
            world.explored.assign(Universe::fogBytes, 0);
            world.ResetFogCache();
            auto n = ZSTD_decompress(world.explored.data(), Universe::fogBytes,
                                     fogData.data(), fogData.size());
            if (n != int(Universe::fogBytes))
                throw std::runtime_error("Invalid fog of war state");
            world.exploredRevision = world.savedExploredRevision = 0;
        }
        ReadPose(world);
        ReadView(world);
        ReadCargo(world);
        // Only the transaction owner calls LMDB. The mapped bytes stay valid
        // until all workers return, before this transaction is released.
        struct CompressedChunk { uint32_t id; std::string_view data; };
        std::vector<CompressedChunk> input;
        input.reserve(16384);
        world.chunks.clear();
        world.chunks.resize(Universe::count);
        {
            xx::LMDBCursor cursor;
            Check(txn.OpenCursor(db, cursor));
            std::string_view key, value;
            int rc = cursor.First(key, value);
            for (; rc == MDB_SUCCESS; rc = cursor.Next(key, value)) {
                if (key.size() != sizeof(uint32_t)) continue;
                uint32_t id{};
                std::memcpy(&id, key.data(), sizeof(id));
                if (id >= Universe::count) throw std::runtime_error("Invalid chunk key");
                input.push_back({id, value});
            }
            if (rc != MDB_NOTFOUND) Check(rc);
        }
        // One contiguous arena keeps the parallel decode free of per-chunk
        // heap locks and page-zeroing: each worker decompresses straight into
        // its slot, so chunk cells are complete when borrowed by the world.
        world.cellArena.reset();
        world.cellArena = std::make_unique_for_overwrite<Cells[]>(input.size());
        progress.RunParallel(LoadProgress::Reading, int(input.size()), [&](int i) {
            auto const& in = input[i];
            auto& chunk = world.chunks[in.id];
            Cells* dst = &world.cellArena[i];
            DecodeChunk(in.data, *dst, chunk);
            if (chunk.occupied) chunk.cells = Universe::CellsPtr::Borrow(dst);
            chunk.generated = true;
        });
        // A complete baked map is stored. Empty chunks are represented by the
        // generated bit in the catalogue and need no cell allocation.
        for (auto& chunk : world.chunks) chunk.generated = true;
        return true;
    }

    struct Input { uint32_t id; Cells const* cells; Health const* health; };

    // One scratch buffer per worker. Retain only the compressed bytes while
    // the transaction owner waits to write the results in stable key order.
    void Write(std::vector<Input> const& input, LoadProgress* progress = nullptr) {
        if (progress) progress->Begin(LoadProgress::Compressing, int(input.size()));
        if (input.empty()) return;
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
            auto key = xx::LMDBView(id);
            if (!input[i].cells) {
                int rc = txn.Del(db, key);
                if (rc != MDB_NOTFOUND) Check(rc);
            } else {
                Check(txn.Put(db, key, {reinterpret_cast<char const*>(bytes[i].data()), bytes[i].size()}));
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
        Check(txn.Put(db, header, {buf.data(), buf.size()}));
        PutFog(world.explored.data());
        // A freshly planned / rebuilt world has no saved ship pose; drop any
        // stale entry in case this is called on a non-empty database.
        int shipRc = txn.Del(db, shipKey);
        if (shipRc != MDB_NOTFOUND) Check(shipRc);
        WriteView({});
        std::vector<Input> input;
        for (uint32_t id = 0; id < Universe::count; ++id)
            if (auto cells = world.chunks[id].cells.get()) input.push_back({id, cells, world.chunks[id].health.get()});
        Write(input, &progress);
        progress.Begin(LoadProgress::Committing);
        Commit();
    }
};

} // namespace


void Storage::Open(fs::path const& mapPath, Universe& world, uint64_t initialSeed, LoadProgress& progress) {
    restoreChunks.clear();
    auto path = fs::absolute(mapPath).lexically_normal();
    if (!path.has_filename()) throw std::runtime_error("Invalid map file path");
    auto parent = path.parent_path();
    if (!parent.empty()) fs::create_directories(parent);
    xx::LMDBOptions options;
    options.flags = MDB_NOSUBDIR;
    options.mapSize = size_t(3) << 30;
    options.maxReaders = 126;
    Check(lmdb.Init(path, options));
    Transaction tx(lmdb);
    if (!tx.Read(world, progress)) {
        // A fresh map is blank until the editor's auto-fill creates a star
        // catalogue and terrain.
        world.ResetEmpty(initialSeed);
        tx.CommitWorld(world, progress);
        for (auto& chunk : world.chunks) chunk.savedRevision = chunk.revision;
    }
}

int Storage::RestoreDisk(Universe& world, int cx, int cy, int radius) {
    Finish(world);
    // Preload the entire footprint before painting: a read failure cannot leave a partial stamp.
    constexpr int side = Universe::side;
    if (radius < 0 || radius >= side / 2 || cx < 0 || cy < 0 || cx >= world.size.x || cy >= world.size.y)
        throw std::invalid_argument("Invalid restore brush");
    if (restoreChunks.size() > 12) restoreChunks.clear(); // at most four new chunks per stamp
    xx::LMDBTxn tx;
    MDB_dbi db{};
    bool reading = false;
    for (int y = std::max(0, cy - radius) / side; y <= std::min(world.size.y - 1, cy + radius) / side; ++y)
        for (int x = std::max(0, cx - radius) / side; x <= std::min(world.size.x - 1, cx + radius) / side; ++x) {
            uint32_t id = y * Universe::cols + x;
            if (restoreChunks.contains(id)) continue;
            if (!reading) {
                Check(tx.BeginReadOnly(lmdb));
                Check(tx.OpenDbi(db));
                reading = true;
            }
            Universe::Chunk chunk;
            std::string_view data;
            int rc = tx.Get(db, xx::LMDBView(id), data);
            if (rc != MDB_NOTFOUND) {
                Check(rc);
                chunk.cells = std::make_unique_for_overwrite<Cells>();
                DecodeChunk(data, *chunk.cells, chunk);
            }
            restoreChunks.emplace(id, std::move(chunk));
        }
    auto material = [&](int x, int y) {
        auto& chunk = restoreChunks.at(Universe::Id(x, y));
        return chunk.cells ? (*chunk.cells)[Universe::Index(x, y)] : vacuum;
    };
    return world.PaintDiskCells(cx, cy, radius, material, [&](int x, int y) {
        auto& chunk = restoreChunks.at(Universe::Id(x, y));
        return chunk.health ? (*chunk.health)[Universe::Index(x, y)] : Universe::MaxHealth(material(x, y));
    });
}

void Storage::Finish(Universe& world) {
    if (!writer.valid()) return;
    writer.get();
    restoreChunks.clear();
    for (auto& s : pending) world.chunks[s.id].savedRevision = s.revision;
    if (hasFog) world.savedExploredRevision = fogRevision;
    if (hasPose) world.shipPose.savedRevision = poseRevision;
    if (hasView) world.viewState.savedRevision = viewRevision;
    if (hasCargo) world.cargo.savedTotal = cargoSnapshot.total;
    pending.clear();
    hasFog = false;
    hasPose = false;
    hasView = false;
    hasCargo = false;
}

void Storage::WriteWorld(Universe& world, LoadProgress& progress) {
    Finish(world);
    pending.clear();
    hasFog = hasPose = hasView = hasCargo = false;
    Transaction tx(lmdb);
    Check(tx.txn.Drop(tx.db));
    tx.CommitWorld(world, progress);
    restoreChunks.clear();
    for (auto& chunk : world.chunks) chunk.savedRevision = chunk.revision;
    world.exploredRevision = world.savedExploredRevision = 0;
    world.shipPose = {};
    world.viewState = {};
    world.cargo = {};
    progress.Begin(LoadProgress::Complete);
}

void Storage::Save(Universe& world, bool wait) {
    if (writer.valid() && !wait && writer.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    Finish(world);
    pending.clear();
    hasFog = false;
    hasPose = false;
    hasView = false;
    for (uint32_t i = 0; i < Universe::count; ++i) {
        auto& c = world.chunks[i];
        if (c.revision != c.savedRevision)
            pending.push_back({i, c.revision,
                c.cells ? std::make_unique<Cells>(*c.cells) : nullptr,
                c.health ? std::make_unique<Health>(*c.health) : nullptr});
    }
    if (world.exploredRevision != world.savedExploredRevision) {
        hasFog = true;
        fogRevision = world.exploredRevision;
        fogSnapshot = world.explored;
    }
    if (world.shipPose.revision != world.shipPose.savedRevision) {
        hasPose = true;
        poseRevision = world.shipPose.revision;
        poseSnapshot = world.shipPose;
    }
    if (world.viewState.revision != world.viewState.savedRevision) {
        hasView = true;
        viewRevision = world.viewState.revision;
        viewSnapshot = world.viewState;
    }
    hasCargo = world.cargo.total != world.cargo.savedTotal;
    if (hasCargo) cargoSnapshot = world.cargo;
    if (pending.empty() && !hasFog && !hasPose && !hasView && !hasCargo) return;
    writer = std::async(std::launch::async, [this] {
        Transaction tx(lmdb);
        if (hasFog) tx.PutFog(fogSnapshot.data());
        if (hasPose) tx.WritePose(poseSnapshot);
        if (hasView) tx.WriteView(viewSnapshot);
        if (hasCargo) tx.WriteCargo(cargoSnapshot);
        if (!pending.empty()) {
            std::vector<Transaction::Input> input;
            input.reserve(pending.size());
            for (auto& s : pending) input.push_back({s.id, s.cells.get(), s.health.get()});
            tx.Write(input);
        }
        tx.Commit();
    });
    if (wait) Finish(world);
}

void Storage::Close() {
    restoreChunks.clear();
    if (writer.valid()) {
        try { writer.get(); }
        catch (...) {
            lmdb.Close();
            writer = {};
            throw;
        }
        writer = {};
    }
    lmdb.Close();

    pending.clear();
}


} // namespace terra_star
