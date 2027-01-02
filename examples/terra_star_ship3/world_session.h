#pragma once
#include "storage.h"
#include "view.h"

namespace terra_star {

// Owned by Game. Leaving the mining scene never cancels or restarts a load.
struct WorldSession {
    std::filesystem::path mapPath;
    uint64_t seed{2026};
    Universe world;
    View view;
    LoadProgress progress;
    std::chrono::steady_clock::time_point started;
    bool ready{};

    bool Loading() const { return loader.valid(); }
    void Start();
    bool Finish(bool wait);
    void Save(bool wait);
    void SaveFull();
    int RestoreDisk(int x, int y, int radius) { return ready ? storage.RestoreDisk(world, x, y, radius) : 0; }
    void Unload();
    void Discard();

private:
    Storage storage;
    // Destroyed first: even during unwinding the async work joins before its data goes away.
    std::future<void> loader;
};

} // namespace terra_star
