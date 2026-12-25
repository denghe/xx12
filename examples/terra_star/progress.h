#pragma once
#include <atomic>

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
