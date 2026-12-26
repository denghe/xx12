#pragma once

#include "volume.h"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace cake {

// Only the worker thread touches the volume. Requests, including resets, run in FIFO order.
class VolumeWorker {
    std::mutex mutex;
    std::condition_variable_any wake;
    std::deque<std::move_only_function<void(Volume&)>> queue;
    std::jthread thread{[this](std::stop_token stop) {
        Volume volume;
        for (;;) {
            std::unique_lock lock(mutex);
            wake.wait(lock, stop, [&] { return !queue.empty(); });
            if (stop.stop_requested()) {
                return;
            }
            auto job = std::move(queue.front());
            queue.pop_front();
            lock.unlock();
            job(volume);
        }
    }};

    template<class F>
    auto Submit(F fn) {
        std::packaged_task task(std::move(fn));
        auto future = task.get_future();
        {
            std::lock_guard guard(mutex);
            queue.emplace_back(std::move(task));
        }
        wake.notify_one();
        return future;
    }

    // The simulation thread owns these futures. Discarding one never waits for the worker.
    std::future<Mesh> loading;
    std::future<std::optional<Cut>> cutting;

    static bool Ready(auto const& job) {
        return job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

public:
    VolumeWorker() : loading(Submit([](Volume& volume) { return volume.Initial(); })) {}

    bool TryTakeInitial(Mesh& mesh) {
        if (!Ready(loading)) {
            return false;
        }
        mesh = loading.get();
        return true;
    }

    void BeginCut(Float3 position, Float3 along) {
        cutting = Submit([position, along](Volume& volume) { return volume.Carve(position, along); });
    }

    // False means pending; a completed empty result is a rejected cut.
    bool TryTakeCut(std::optional<Cut>& result) {
        if (!Ready(cutting)) {
            return false;
        }
        result = cutting.get();
        return true;
    }

    void Reset() {
        Submit([](Volume& volume) { volume.Reset(); });
        cutting = {};
    }
};

} // namespace cake
