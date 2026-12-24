#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>

namespace terra {

struct Pixel { int r, g, b; };
using Block = std::array<uint64_t, 2>;

// Scene RGB units: 255 = paper white. Convert to positive half-float bit
// patterns, the space in which BC6H interpolates. Nonzero inputs are normal.
inline int HalfBits(int c) {
    if (c <= 0) return 0;
    auto bits = std::bit_cast<uint32_t>(c / 255.f);
    return int((bits - (112u << 23) + 4096) >> 13);
}

// BC6H UF16 mode 11: two explicit RGB endpoints (10 bits per channel)
// and 63 selector bits. For interior codes the decoded half is 31*q + 15.
inline Block EncodeBlock(Pixel const* src, int pitch) {
    Pixel texels[16];
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) {
        auto p = src[y*pitch+x];
        texels[y*4+x] = {HalfBits(p.r), HalfBits(p.g), HalfBits(p.b)};
    }
    auto farthest = [&](Pixel from) {
        int best = -1;
        Pixel found{};
        for (auto p : texels) {
            int r = p.r - from.r, g = p.g - from.g, b = p.b - from.b;
            int d = r*r + g*g + b*b;
            if (d > best) { best = d; found = p; }
        }
        return found;
    };
    auto a = farthest(texels[0]), b = farthest(a);
    int r = b.r - a.r, g = b.g - a.g, bl = b.b - a.b;
    float scale = 15.f / std::max(1, r*r + g*g + bl*bl);
    uint64_t selectors{};
    for (int i = 0; i < 16; ++i) {
        auto p = texels[i];
        int dot = (p.r - a.r)*r + (p.g - a.g)*g + (p.b - a.b)*bl;
        selectors |= uint64_t(std::clamp(int(dot * scale + .5f), 0, 15)) << (4 * i);
    }
    // The anchor texel omits its most significant bit.
    if (selectors & 8) { std::swap(a, b); selectors = ~selectors; }
    auto pack = [](Pixel p) {
        return uint64_t(p.r / 31) | (uint64_t(p.g / 31) << 10) | (uint64_t(p.b / 31) << 20);
    };
    auto end = pack(b);
    return {3ull | (pack(a) << 5) | (end << 35),
            (end >> 29) | ((selectors & 7) << 1) | (selectors & ~15ull)};
}

} // namespace terra
