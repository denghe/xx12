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
    void RefreshCell(int x, int y);
    void Mark(int x, int y);
};

} // namespace terraex
