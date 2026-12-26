#pragma once
#include "simulation.h"
#include <filesystem>
#include <lmdb.h>
#include <memory>

namespace snake {

class Progress {
public:
    // Empty databases take the supplied opening board. Loading never resumes motion.
    void Open(std::filesystem::path const& file, Simulation& sim,
              std::filesystem::path const& original = {}, bool readOnly = false);
    void Save(Simulation& sim);
    bool Failed() const { return failed; }

private:
    std::unique_ptr<MDB_env,decltype(&mdb_env_close)> env{nullptr,mdb_env_close};
    mdb_size_t revision{};
    uint32_t serial{};
    bool failed{}, safety{};
    Mode mode{};
    int steps{-1};
    uint32_t seed{};

    void Remember(Simulation const& sim);
    void Fail(int code);
};

} // namespace snake
