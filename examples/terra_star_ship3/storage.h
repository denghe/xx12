#pragma once
#include "universe.h"
#include <filesystem>
#include <future>
#include <unordered_map>
#include "xx_lmdb.h"

namespace terra_star {

class Storage {
    struct Snapshot {
        uint32_t id;
        uint64_t revision;
        std::unique_ptr<Universe::Cells> cells;
        std::unique_ptr<Universe::Health> health;
    };
    xx::LMDB lmdb;
    std::unordered_map<int, Universe::Chunk> restoreChunks;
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

public:
    void Open(std::filesystem::path const& mapPath, Universe& world, uint64_t initialSeed, LoadProgress& progress);
    void Save(Universe& world, bool wait);
    int RestoreDisk(Universe& world, int cx, int cy, int radius);
    // Replace the whole save (header, terrain, fog state) in one transaction.
    void WriteWorld(Universe& world, LoadProgress& progress);
    void Close();
};

} // namespace terra_star
