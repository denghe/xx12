#include "world_session.h"
#include "xx_time.h"

namespace terra_star {

void WorldSession::Start(bool rebuild) {
    bool opened = ready;
    // A startup preload may still own the session (or have finished without
    // Finish() being called yet). Consume it before starting a rebuild so the
    // map is always replaced instead of silently reusing the preloaded one.
    if (loader.valid()) {
        try {
            loader.get();
            opened = true;
        } catch (...) {
            if (!rebuild) throw;
        }
        loader = {};
    }
    ready = false;
    rebuilding = rebuild;
    view.Reset();
    progress.Begin(rebuild ? LoadProgress::Waiting : LoadProgress::Opening);
    started = std::chrono::steady_clock::now();
    uint64_t initialSeed = seed;
    loader = std::async(std::launch::async, [this, rebuild, opened, initialSeed] {
        if (rebuild) {
            // Rebuild assumes an open storage. A preloaded or already-ready
            // session keeps its environment; otherwise initialize it first.
            if (!opened) storage.Open(directory, world, initialSeed, progress, repository);
            storage.Rebuild(world, uint64_t(xx::NowEpoch10m()), progress, repository);
        }
        else storage.Open(directory, world, initialSeed, progress, repository);
        // Star-chart pages are refreshed lazily when the chart is opened; the
        // map starts empty, so there is nothing to prebuild during loading.
        progress.Begin(LoadProgress::Complete);
    });
}

bool WorldSession::Finish(bool wait) {
    if (!Loading()) return ready;
    if (!wait && loader.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    loader.get();
    rebuilding = false;
    ready = true;
    return true;
}

void WorldSession::Save(bool wait) {
    if (ready) storage.Save(world, wait);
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
    rebuilding = false;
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
    rebuilding = false;
}

} // namespace terra_star
