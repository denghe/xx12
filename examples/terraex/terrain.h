#pragma once
#include "tiles.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <vector>

namespace terraex {

struct Terrain {
    static constexpr int side = 32, cols = 8, width = side * cols;
    static constexpr xx::XYi landing{187, 120};
    struct Chunk {
        std::array<Tile, side * side> cells{};
        std::bitset<side * side> dirty;
        uint64_t revision{};
    };
    std::vector<Chunk> chunks = std::vector<Chunk>(cols * cols);
    static constexpr bool Inside(int x, int y) { return unsigned(x) < width && unsigned(y) < width; }
    static constexpr int Id(int x, int y) { return y / side * cols + x / side; }
    static constexpr int Index(int x, int y) { return y % side * side + x % side; }
    Tile const& Get(int x, int y) const { return chunks[Id(x, y)].cells[Index(x, y)]; }
    Tile& Get(int x, int y) { return chunks[Id(x, y)].cells[Index(x, y)]; }
    bool Solid(int x, int y) const { return Inside(x, y) && Get(x, y).Solid(); }
    void Generate();
    void Set(int x, int y, Material type);
    int Damage(int x, int y, int amount, int zone); // flags: DamageBroke / DamageCleared
    int Refresh(); // finish one batch before the next geometric query
    uint8_t Mask(int x, int y) const;

    // Lattice-resolution light mask stored as signed exposure*255 at every
    // 1/3-cell zone site (N = width*3 per axis). Using actual circle occupancy
    // makes thin cracks light both sides symmetrically even when a tile retains
    // some circles. LightMask(x,y) samples the tile centre for tile-level uses.
    std::vector<int16_t> lightMask;
    static constexpr int maskSide = width * 3;
    uint8_t LightMask(int x, int y) const {
        if (lightMask.empty() || !Inside(x, y)) return 0;
        if (!chunks[Id(x, y)].cells[Index(x, y)].Solid()) return 0;
        size_t idx = size_t(y * 3 + 1) * maskSide + (x * 3 + 1);
        return uint8_t(std::clamp(int(lightMask[idx]), 0, 255));
    }
    float LightMaskSite(int sx, int sy) const {
        if (lightMask.empty() || unsigned(sx) >= unsigned(maskSide) || unsigned(sy) >= unsigned(maskSide)) return 0.f;
        return std::clamp(float(lightMask[size_t(sy) * maskSide + sx]) / 255.f, 0.f, 1.f);
    }
    // Signed distance from the rock boundary in cells (clamped at 0 outside).
    float LightDepthSite(int sx, int sy) const {
        if (lightMask.empty() || unsigned(sx) >= unsigned(maskSide) || unsigned(sy) >= unsigned(maskSide)) return 0.f;
        float exposure = float(lightMask[size_t(sy) * maskSide + sx]) / 255.f;
        return std::max(0.f, (1.f - exposure) * 7.f);
    }
    // Bilinear sample at a logical cell coordinate; zone sites sit at
    // x = (sx + .5) / 3. The signed field continues into empty sites (exposure
    // > 1, clamped after sampling), giving full brightness at the rock
    // boundary and a linear 7-cell falloff to pure black.
    float LightMaskSample(float px, float py) const {
        if (lightMask.empty()) return 0.f;
        float fx = px * 3.f - .5f, fy = py * 3.f - .5f;
        int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
        float tx = fx - x0, ty = fy - y0;
        auto at = [&](int x, int y) {
            x = std::clamp(x, 0, maskSide - 1);
            y = std::clamp(y, 0, maskSide - 1);
            return float(lightMask[size_t(y) * maskSide + x]);
        };
        float a = at(x0, y0) * (1.f - tx) + at(x0 + 1, y0) * tx;
        float b = at(x0, y0 + 1) * (1.f - tx) + at(x0 + 1, y0 + 1) * tx;
        return std::clamp((a * (1.f - ty) + b * ty) / 255.f, 0.f, 1.f);
    }

    // A 3x3 lattice site sits at the centre of one keypad zone. Sites continue
    // across tile boundaries, so each zone's 3x3 window spans neighbouring tiles.
    bool SitePresent(int sx, int sy) const {
        int tx = sx / 3, col = sx % 3;
        if (col < 0) { col += 3; --tx; }
        int ty = sy / 3, row = sy % 3;
        if (row < 0) { row += 3; --ty; }
        if (!Inside(tx, ty)) return false;
        int zone = (2 - row) * 3 + col + 1;
        return Get(tx, ty).HasCircle(zone);
    }
    uint16_t ZoneState(int sx, int sy) const {
        uint16_t state = 0;
        int bit = 0;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx, ++bit)
            if (SitePresent(sx + dx, sy + dy)) state |= uint16_t(1u << bit);
        return state;
    }
    // The cave/backdrop layer uses the same lattice, but a site is present when
    // its tile is any non-Space material (asteroid ground).
    bool GroundPresent(int sx, int sy) const {
        int tx = sx / 3, col = sx % 3;
        if (col < 0) { col += 3; --tx; }
        int ty = sy / 3, row = sy % 3;
        if (row < 0) { row += 3; --ty; }
        if (!Inside(tx, ty)) return false;
        int zone = (2 - row) * 3 + col + 1;
        return (Get(tx, ty).ground & CircleBit(zone)) != 0;
    }
    uint16_t GroundZoneState(int sx, int sy) const {
        uint16_t state = 0;
        int bit = 0;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx, ++bit)
            if (GroundPresent(sx + dx, sy + dy)) state |= uint16_t(1u << bit);
        return state;
    }

    // Each remaining circle is its own collision body. A circle visits a candidate once.
    template<class F> void Contacts(xx::XY center, float radius, F&& visit) const {
        int x0 = std::max(0, int(std::floor(center.x - radius)) - 1);
        int y0 = std::max(0, int(std::floor(center.y - radius)) - 1);
        int x1 = std::min(width - 1, int(std::floor(center.x + radius)));
        int y1 = std::min(width - 1, int(std::floor(center.y + radius)));
        float limit = radius + CircleRadius;
        float limit2 = limit * limit;
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            auto& tile = Get(x, y);
            if (!tile.Solid()) continue;
            auto base = xx::XY{x, y};
            for (int zone = 1; zone <= 9; ++zone) {
                if (!tile.HasCircle(zone)) continue;
                auto c = base + ZoneCenter(zone);
                auto d = center - c;
                float squared = d.x * d.x + d.y * d.y;
                if (squared >= limit2) continue;
                float distance = std::sqrt(squared);
                Contact hit;
                hit.normal = distance > 1e-6f ? d / distance : xx::XY{0, -1};
                hit.point = c + hit.normal * CircleRadius;
                hit.depth = limit - distance;
                hit.zone = uint8_t(zone);
                visit(x, y, hit);
            }
        }
    }

private:
    std::vector<xx::XYi> pending;
    void UpdateLightMask();
    void RefreshCell(int x, int y);
    void Mark(int x, int y);
};

} // namespace terraex
