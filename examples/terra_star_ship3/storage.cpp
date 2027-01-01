#include "storage.h"
#include "planet.h"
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
    if (result != MDB_SUCCESS) throw std::runtime_error(mdb_strerror(result));
}

struct Transaction {
    std::unique_ptr<MDB_txn, decltype(&mdb_txn_abort)> txn{nullptr, mdb_txn_abort};
    MDB_dbi db{};
    char name[11] = "terra_star";
    MDB_val header{sizeof(name)-1, name};
    char fogName[15] = "terra_star_fog";
    MDB_val fogKey{sizeof(fogName)-1, fogName};
    char shipName[16] = "terra_star_ship";
    MDB_val shipKey{sizeof(shipName)-1, shipName};
    char viewName[16] = "terra_star_view";
    MDB_val viewKey{sizeof(viewName)-1, viewName};
    char cargoName[17] = "terra_star_cargo";
    MDB_val cargoKey{sizeof(cargoName)-1, cargoName};

    void ReadCargo(Universe& world) {
        world.cargo = {};
        MDB_val data{};
        int rc = mdb_get(txn.get(), db, &cargoKey, &data);
        if (rc == MDB_NOTFOUND) return; // a new or not-yet-saved world has an empty hold
        Check(rc);
        auto& counts = world.cargo.counts;
        if (data.mv_size != sizeof(counts)) throw std::runtime_error("Invalid cargo size");
        std::memcpy(counts.data(), data.mv_data, sizeof(counts));
        constexpr uint64_t limit = uint64_t(Universe::width)*Universe::width;
        for (int i=0; i<terra::materialCount; ++i) {
            if (counts[i] > limit-world.cargo.total || (counts[i] && !HasTreasure(Cell(i))))
                throw std::runtime_error("Invalid mineral cargo");
            world.cargo.total += counts[i];
        }
        world.cargo.savedTotal = world.cargo.total;
    }

    void WriteCargo(Universe::Cargo& cargo) {
        MDB_val data{sizeof(cargo.counts), cargo.counts.data()};
        Check(mdb_put(txn.get(), db, &cargoKey, &data, 0));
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
            MDB_val value{sizeof(data), &data};
            Check(mdb_put(txn.get(), db, &viewKey, &value, 0));
        } else {
            int rc = mdb_del(txn.get(), db, &viewKey, nullptr);
            if (rc != MDB_NOTFOUND) Check(rc);
        }
    }

    void ReadView(Universe& world) {
        world.viewState = {};
        MDB_val data{};
        int rc = mdb_get(txn.get(), db, &viewKey, &data);
        if (rc == MDB_NOTFOUND) return;
        Check(rc);
        ViewData saved{};
        if (data.mv_size != sizeof(ViewData)) throw std::runtime_error("Invalid view zoom");
        std::memcpy(&saved, data.mv_data, sizeof(saved));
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
            MDB_val value{sizeof(data), &data};
            Check(mdb_put(txn.get(), db, &shipKey, &value, 0));
        } else {
            int rc = mdb_del(txn.get(), db, &shipKey, nullptr);
            if (rc != MDB_NOTFOUND) Check(rc);
        }
    }

    void ReadPose(Universe& world) {
        world.shipPose = {};
        MDB_val data{};
        int rc = mdb_get(txn.get(), db, &shipKey, &data);
        if (rc == MDB_NOTFOUND) return;
        Check(rc);
        ShipData saved{};
        if (data.mv_size != sizeof(ShipData)) throw std::runtime_error("Invalid ship pose");
        std::memcpy(&saved, data.mv_data, sizeof(saved));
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

    explicit Transaction(MDB_env* env) {
        MDB_txn* t{};
        Check(mdb_txn_begin(env, nullptr, 0, &t));
        txn.reset(t);
        Check(mdb_dbi_open(t, nullptr, 0, &db));
    }
    void Commit() { Check(mdb_txn_commit(txn.release())); }

    struct WorldInfo {
        uint64_t version{4}, width{Universe::width}, side{Universe::side}, seed{}, bodies{};
        uint64_t fogBlock{Universe::fogBlock};
    };
    static_assert(sizeof(WorldInfo) == 48);

    void PutFog(void const* words) {
        std::vector<uint8_t> compressed(ZSTD_compressBound(Universe::fogBytes));
        auto n = ZSTD_compress(compressed.data(), compressed.size(), words, Universe::fogBytes, 1);
        if (ZSTD_isError(n)) throw std::runtime_error(ZSTD_getErrorName(n));
        MDB_val value{n, compressed.data()};
        Check(mdb_put(txn.get(), db, &fogKey, &value, 0));
    }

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
        WorldInfo info{};
        if (data.mv_size < sizeof(info)) throw std::runtime_error("Missing star catalogue");
        std::memcpy(&info, data.mv_data, sizeof(info));
        if (info.version != WorldInfo{}.version
            || info.width != Universe::width || info.side != Universe::side
            || info.fogBlock != Universe::fogBlock || !info.bodies || info.bodies > 1000000
            || data.mv_size != sizeof(info) + info.bodies * sizeof(Body))
            throw std::runtime_error("Incompatible Terra Star world");
        world.seed = info.seed;
        // A loaded world is a complete baked snapshot: it never reads or
        // validates the planet library again.
        world.planetLibrary.reset();
        world.bodies.resize(info.bodies);
        std::memcpy(world.bodies.data(), static_cast<char*>(data.mv_data)+sizeof(info), info.bodies*sizeof(Body));
        for (auto& b : world.bodies) {
            if (unsigned(b.x) >= info.width || unsigned(b.y) >= info.width || b.radius < 1
                || b.radius > Universe::width || unsigned(b.type) >= std::size(Body::names))
                throw std::runtime_error("Invalid body in star catalogue");
        }
        world.IndexGiants();
        {
            MDB_val fogData{};
            Check(mdb_get(txn.get(), db, &fogKey, &fogData));
            world.explored.assign(Universe::fogBytes, 0);
            auto n = ZSTD_decompress(world.explored.data(), Universe::fogBytes,
                                     fogData.mv_data, fogData.mv_size);
            if (n != int(Universe::fogBytes))
                throw std::runtime_error("Invalid fog of war state");
            world.exploredRevision = world.savedExploredRevision = 0;
        }
        ReadPose(world);
        ReadView(world);
        ReadCargo(world);
        // Only the transaction owner calls LMDB. The mapped bytes stay valid
        // until all workers return, before this transaction is released.
        struct CompressedChunk { uint32_t id; MDB_val data; };
        std::vector<CompressedChunk> input;
        input.reserve(16384);
        world.chunks.clear();
        world.chunks.resize(Universe::count);
        {
            MDB_cursor* rawCursor{};
            Check(mdb_cursor_open(txn.get(), db, &rawCursor));
            struct CursorGuard {
                MDB_cursor* cursor;
                ~CursorGuard() { if (cursor) mdb_cursor_close(cursor); }
            } cursor{rawCursor};
            MDB_val key{}, value{};
            for (int rc = mdb_cursor_get(cursor.cursor, &key, &value, MDB_FIRST);
                 rc == MDB_SUCCESS;
                 rc = mdb_cursor_get(cursor.cursor, &key, &value, MDB_NEXT)) {
                if (key.mv_size != sizeof(uint32_t)) continue;
                uint32_t id{};
                std::memcpy(&id, key.mv_data, sizeof(id));
                if (id >= Universe::count) throw std::runtime_error("Invalid chunk key");
                input.push_back({id, value});
            }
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
            std::unique_ptr<Health> health;
            // Untouched chunks store cells only. Combined cell+health frames
            // keep the scratch path and reuse its cell half.
            auto contentSize = ZSTD_getFrameContentSize(in.data.mv_data, in.data.mv_size);
            if (contentSize == sizeof(Cells)) {
                auto n = ZSTD_decompress(dst->data(), sizeof(Cells), in.data.mv_data, in.data.mv_size);
                if (n != sizeof(Cells))
                    throw std::runtime_error("Invalid star terrain chunk size");
            } else {
                ChunkData decoded;
                auto n = ZSTD_decompress(&decoded, sizeof(decoded), in.data.mv_data, in.data.mv_size);
                if (n == sizeof(Cells)) *dst = decoded.cells;
                else if (n == sizeof(ChunkData)) {
                    *dst = decoded.cells;
                    auto savedHealth = std::make_unique_for_overwrite<Health>();
                    *savedHealth = decoded.health;
                    health = std::move(savedHealth);
                } else {
                    throw std::runtime_error("Invalid star terrain chunk size");
                }
            }
            auto& cells = *dst;
            // MSVC's STL vectorizes these scans for bytes, but not for Cell enums.
            auto first = reinterpret_cast<unsigned char const*>(cells.data());
            auto last = first + cells.size();
            if (*std::max_element(first, last) >= terra::materialCount)
                throw std::runtime_error("Invalid star terrain chunk");
            uint32_t occupied = uint32_t(cells.size() - std::count(first, last, static_cast<unsigned char>(vacuum)));
            if (!occupied) return;
            if (health) {
                for (size_t j = 0; j < cells.size(); ++j) {
                    auto hp = (*health)[j], full = Universe::MaxHealth(cells[j]);
                    if (hp > full || (!hp && full)) throw std::runtime_error("Invalid terrain health");
                }
                chunk.health = std::move(health);
            }
            chunk.occupied = occupied;
            chunk.cells = Universe::CellsPtr::Borrow(dst);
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
        PutFog(world.explored.data());
        // A freshly planned / rebuilt world has no saved ship pose; drop any
        // stale entry in case this is called on a non-empty database.
        int shipRc = mdb_del(txn.get(), db, &shipKey, nullptr);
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

void Storage::EnsureLibrary(PlanetRepository* repository) {
    std::unique_ptr<PlanetRepository> owned;
    if (!repository) {
        owned = std::make_unique<PlanetRepository>();
        repository = owned.get();
    }
    repository->Open(directory);
    auto result = std::make_shared<PlanetLibrary>();
    for (auto const& entry : repository->List()) {
        PlanetDesign design = repository->Load(entry.id);
        PlanetAsset asset;
        asset.id = uint32_t(entry.id);
        asset.tier = uint32_t(PlanetRepository::TierForRadius(design.recipe.radius));
        asset.recipe = design.recipe;
        design.Render(asset.cells);
        result->AddAsset(std::move(asset));
    }
    if (result->Assets().empty())
        result = std::make_shared<PlanetLibrary>(PlanetLibrary::Build());
    library = result;
}

void Storage::Open(fs::path const& dir, Universe& world, uint64_t initialSeed, LoadProgress& progress,
                   PlanetRepository* repository) {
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
        // Creating a new world reads the current planets.mdb repository and
        // snapshots its rendered designs into the baked map. Opening an
        // existing save never reads or validates the repository.
        EnsureLibrary(repository);
        world.Plan(initialSeed, library);
        tx.CommitWorld(world, progress);
        for (auto& chunk : world.chunks) chunk.savedRevision = chunk.revision;
    }
}

void Storage::Finish(Universe& world) {
    if (!writer.valid()) return;
    writer.get();
    for (auto& s : pending) world.chunks[s.id].savedRevision = s.revision;
    if (hasFog) world.savedExploredRevision = fogRevision;
    if (hasPose) world.shipPose.savedRevision = poseRevision;
    if (hasView) world.viewState.savedRevision = viewRevision;
    if (hasCargo) world.cargo.savedTotal = cargoSnapshot.total;
    pending.clear();
    hasFog = false;
    hasPose = false;
    hasView = false;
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
        Transaction tx(env.get());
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
    if (writer.valid()) {
        try { writer.get(); }
        catch (...) {
            env.reset();
            writer = {};
            throw;
        }
        writer = {};
    }
    env.reset();
    library.reset();
    pending.clear();
    directory.clear();
}

void Storage::Rebuild(Universe& world, uint64_t seed, LoadProgress& progress, PlanetRepository* repository) {
    Finish(world);
    Universe replacement;
    // Rebuild always snapshots the current planets.mdb repository.
    EnsureLibrary(repository);
    replacement.Plan(seed, library);
    Transaction tx(env.get());
    Check(mdb_drop(tx.txn.get(), tx.db, 0));
    tx.CommitWorld(replacement, progress);
    for (auto& chunk : replacement.chunks) chunk.savedRevision = chunk.revision;
    world = std::move(replacement);
}

} // namespace terra_star
