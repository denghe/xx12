#pragma once
#include <algorithm>
#include <atomic>
#include <future>
#include <thread>
#include <vector>

namespace terra_star {

struct LoadProgress {
    enum Stage { Opening, Waiting, Reading, Generating, Compressing, Writing, Committing, Overview, Complete };
    struct Status {
        Stage stage;
        int percent;
        bool operator==(Status const&) const = default;
    };

    Status Get() const { return status.load(std::memory_order_relaxed); }

    // The loader changes stages only after joining all workers from the previous one.
    void Begin(Stage stage, int units = 1) {
        auto range = RangeFor(stage);
        start = range.first;
        span = range.last - start;
        total = units;
        done.store(0, std::memory_order_relaxed);
        status.store({stage, start}, std::memory_order_relaxed);
    }

    void Advance() {
        int n = done.fetch_add(1, std::memory_order_relaxed) + 1;
        int percent = start + n * span / total;
        // A worker may publish after another worker has already passed it.
        auto old = Get();
        while (percent > old.percent &&
               !status.compare_exchange_weak(old, {old.stage, percent}, std::memory_order_relaxed)) {}
    }

    // The loader participates, and the last async futures also join on error.
    // No work may outlive the stage or the data borrowed by its callback.
    void RunParallel(Stage stage, int units, auto&& process) {
        Begin(stage, std::max(1, units));
        if (!units) {
            Advance();
            return;
        }
        std::atomic<int> next{};
        auto worker = [&] {
            try {
                for (int i; (i = next.fetch_add(1, std::memory_order_relaxed)) < units;) {
                    process(i);
                    Advance();
                }
            } catch (...) {
                next.store(units, std::memory_order_relaxed);
                throw;
            }
        };
        auto threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
        std::vector<std::future<void>> jobs;
        for (unsigned i = 1; i < threads && i < unsigned(units); ++i)
            jobs.push_back(std::async(std::launch::async, worker));
        worker();
        for (auto& job : jobs) job.get();
    }

private:
    // Estimate each stage's share of the job. Commit has no intermediate
    // callbacks, so hold its percentage until it returns.
    struct Range { int first, last; };
    Range RangeFor(Stage stage) const {
        switch (stage) {
        case Reading:     return {1, 48};
        case Generating:  return {1, 60};
        case Compressing: return {60, 76};
        case Writing:     return {76, 78};
        case Committing:  return {78, 78};
        case Overview:    return {Get().stage == Reading ? 48 : 82, 99};
        case Complete:    return {100, 100};
        default:          return {0, 0};
        }
    }

    std::atomic<Status> status{Status{Opening, 0}};
    std::atomic<int> done{};
    int start{}, span{}, total{};
};

} // namespace terra_star
