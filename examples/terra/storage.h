#pragma once
#include "terrain.h"
#include <future>
#include <lmdb.h>

namespace terra {

// One transaction per checkpoint, one compressed value per logical chunk.
class Storage {
    struct Snapshot {
        uint32_t id;
        uint64_t revision;
        Terrain::Cells cells;
    };
    std::unique_ptr<MDB_env, decltype(&mdb_env_close)> env{nullptr, mdb_env_close};
    std::filesystem::path directory;
    std::vector<Snapshot> pending;
    std::future<void> writer; // joined before pending and env are destroyed
    void Finish(Terrain& world);

public:
    void Open(std::filesystem::path const& dir, Terrain& world, uint64_t initialSeed);
    void Rebuild(Terrain& world, uint64_t seed);
    void Save(Terrain& world, bool wait);
};

} // namespace terra
