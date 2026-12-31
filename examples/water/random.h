#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace water {
// Godot RandomPCG: seeding steps once on either side of adding the seed.
// randf uses a second draw for the significand, not a division by UINT_MAX.
struct Random {
    uint64_t state = 0;
    explicit Random(uint64_t seed) {
        next();
        state += seed;
        next();
    }
    uint32_t next() {
        auto old = state;
        state = old * 6364136223846793005ull + 2885390081777926815ull;
        return std::rotr(uint32_t(((old >> 18) ^ old) >> 27), int(old >> 59));
    }
    float unit() {
        auto n = next();
        if (!n) return 0;
        return std::ldexp(float(next() | 0x80000001u), -32 - std::countl_zero(n));
    }
    float range(float a, float b) { return a + (b - a) * unit(); }
};
} // namespace water
