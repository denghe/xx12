#include "world_session.h"
#include "xx_time.h"

namespace terra_star {

void WorldSession::Start(bool rebuild) {
    assert(!Loading());
    ready = false;
    rebuilding = rebuild;
    view.Reset();
    progress.Begin(rebuild ? LoadProgress::Waiting : LoadProgress::Opening);
    started = std::chrono::steady_clock::now();
    loader = std::async(std::launch::async, [this, rebuild] {
        if (rebuild) {
            // The menu can request a rebuild before this session has ever
            // opened its LMDB environment. Rebuild assumes an open storage,
            // so initialize it first in that path; an already ready session
            // keeps using its existing environment.
            if (!ready) storage.Open(directory, world, 2026, progress);
            storage.Rebuild(world, uint64_t(xx::NowEpoch10m()), progress);
        }
        else storage.Open(directory, world, 2026, progress);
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

} // namespace terra_star
