#pragma once

#include <stdexcept>

namespace cake {
struct SceneAssets;

namespace tests {
inline void Require(bool ok, char const* what) {
    if (!ok) {
        throw std::runtime_error(what);
    }
}

void TestInput();
void TestSimulation(SceneAssets const& assets);
} // namespace tests
} // namespace cake
