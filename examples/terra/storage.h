#pragma once
#include "terrain.h"
#include <future>
#include "xx_lmdb.h"

namespace terra {

// One transaction per checkpoint, one compressed value per logical chunk.
class Storage {
    struct Snapshot {
        uint32_t id;
        uint64_t revision;
        Terrain::Cells cells;
    };
    xx::LMDB lmdb;
    std::filesystem::path directory;
    std::vector<Snapshot> pending;
    std::future<void> writer; // joined before pending and lmdb are destroyed
    void Finish(Terrain& world);

public:
    void Open(std::filesystem::path const& dir, Terrain& world, uint64_t initialSeed);
    void Rebuild(Terrain& world, uint64_t seed);
    void Save(Terrain& world, bool wait);
};

} // namespace terra
