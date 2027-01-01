#pragma once
#include "universe.h"
#include <filesystem>
#include <future>
#include <lmdb.h>

namespace terra_star {

class PlanetRepository;

class Storage {
    struct Snapshot {
        uint32_t id;
        uint64_t revision;
        std::unique_ptr<Universe::Cells> cells;
        std::unique_ptr<Universe::Health> health;
    };
    std::unique_ptr<MDB_env, decltype(&mdb_env_close)> env{nullptr, mdb_env_close};
    std::filesystem::path directory;
    std::shared_ptr<PlanetLibrary const> library;
    std::vector<Snapshot> pending;
    Universe::FogBits fogSnapshot;
    uint64_t fogRevision{};
    bool hasFog{};
    Universe::ShipPose poseSnapshot{};
    uint64_t poseRevision{};
    bool hasPose{};
    Universe::ViewState viewSnapshot{};
    uint64_t viewRevision{};
    bool hasView{};
    Universe::Cargo cargoSnapshot{};
    bool hasCargo{};
    std::future<void> writer;
    void Finish(Universe& world);
    void EnsureLibrary(PlanetRepository* repository);

public:
    void Open(std::filesystem::path const& dir, Universe& world, uint64_t initialSeed, LoadProgress& progress,
              PlanetRepository* repository = nullptr);
    void Save(Universe& world, bool wait);
    void Rebuild(Universe& world, uint64_t seed, LoadProgress& progress, PlanetRepository* repository = nullptr);
    void Close();
};

} // namespace terra_star
