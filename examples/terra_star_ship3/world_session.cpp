#include "world_session.h"

namespace terra_star {

void WorldSession::Start() {
    // A startup preload may still own the session (or have finished without
    // Finish() being called yet). Consume it before starting a fresh load.
    if (loader.valid()) {
        loader.get();
        loader = {};
    }
    ready = false;
    view.Reset();
    progress.Begin(LoadProgress::Opening);
    started = std::chrono::steady_clock::now();
    uint64_t initialSeed = seed;
    loader = std::async(std::launch::async, [this, initialSeed] {
        storage.Open(mapPath, world, initialSeed, progress);
        // Star-chart pages are refreshed lazily when the chart is opened; the
        // map starts empty, so there is nothing to prebuild during loading.
        progress.Begin(LoadProgress::Complete);
    });
}

bool WorldSession::Finish(bool wait) {
    if (!Loading()) return ready;
    if (!wait && loader.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    try {
        loader.get();
    } catch (...) {
        storage.Close();
        throw;
    }
    ready = true;
    return true;
}

void WorldSession::Save(bool wait) {
    if (ready) storage.Save(world, wait);
}

void WorldSession::SaveFull() {
    if (ready) storage.WriteWorld(world, progress);
}

void WorldSession::Unload() {
    if (loader.valid()) {
        try { loader.get(); } catch (...) {}
        loader = {};
    }
    if (ready) {
        storage.Save(world, true);
        ready = false;
    }
    storage.Close();
    world = Universe{};
    view.Reset();
}

void WorldSession::Discard() {
    if (loader.valid()) {
        try { loader.get(); } catch (...) {}
        loader = {};
    }
    ready = false;
    storage.Close();
    world = Universe{};
    view.Reset();
}

} // namespace terra_star
