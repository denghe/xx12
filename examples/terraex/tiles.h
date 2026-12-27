#pragma once
#include "xx_prims.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace terraex {

// Coordinates are in cells, +Y down. Bits name solid neighbours, never exposed faces.
enum Neighbour : uint8_t { Up = 1, Right = 2, Down = 4, Left = 8 };
enum class Material : uint8_t { Space, Cave, Rock, Iron, Gold, Crystal };
constexpr uint8_t MaxHealth(Material m) {
    constexpr uint8_t hp[]{0, 0, 4, 7, 9, 12};
    return hp[int(m)];
}

// Fixed nine-grid collision circles. Keypad order, top to bottom: 789 / 456 / 123.
constexpr float CircleRadius = 1.f / 6;
constexpr uint16_t AllCircles = 0x1FF; // bits 0..8 are zones 1..9

constexpr uint8_t DamageZoneAt(xx::XY p) {
    int x = std::clamp(int(p.x * 3.f), 0, 2);
    int row = std::clamp(int(p.y * 3.f), 0, 2);
    return uint8_t((2 - row) * 3 + x + 1);
}

constexpr xx::XY ZoneCenter(int zone) {
    return {((zone - 1) % 3 + .5f) / 3, (2.5f - (zone - 1) / 3) / 3};
}

constexpr uint16_t CircleBit(int zone) { return uint16_t(1u << (zone - 1)); }

constexpr float Dot(xx::XY a, xx::XY b) { return a.x * b.x + a.y * b.y; }

struct Circle {
    xx::XY center{};
    float radius{};
};

struct Contact {
    xx::XY point{}, normal{};
    float depth{};
    uint8_t zone{}; // keypad zone of the contacted circle
};

struct Tile {
    Material type{};
    uint8_t light{};
    uint8_t mask : 4 {};      // solid neighbours
    uint8_t backdrop : 4 {};  // asteroid including excavated cells
    uint16_t circles{};       // remaining keypad circles, bit = zone - 1
    uint16_t ground{};        // asteroid body sites (circles are a subset; Cave keeps ground)
    std::array<uint8_t, 9> damage{};
    bool Solid() const { return type >= Material::Rock && circles; }
    bool HasCircle(int zone) const { return (circles & CircleBit(zone)) != 0; }
    bool HasGround(int zone) const { return (ground & CircleBit(zone)) != 0; }
    int Health(int zone) const { return HasCircle(zone) ? int(MaxHealth(type)) - damage[zone - 1] : 0; }
};

constexpr bool ContainsCircle(int zone, xx::XY local) {
    auto c = ZoneCenter(zone);
    auto dx = local.x - c.x;
    auto dy = local.y - c.y;
    return dx * dx + dy * dy <= CircleRadius * CircleRadius + 1e-6f;
}

constexpr int HitZone(Tile const& tile, xx::XY local) {
    if (!tile.Solid()) return 0;
    for (int zone = 1; zone <= 9; ++zone)
        if (tile.HasCircle(zone) && ContainsCircle(zone, local)) return zone;
    return 0;
}

// 9-bit pattern of the 3x3 lattice window around a zone inside one tile only.
// Bit k = (dy+1)*3 + (dx+1), dx = column offset, dy = row offset (both -1..1).
constexpr uint16_t LocalZoneState(uint16_t circles, int col, int row) {
    uint16_t state = 0;
    int bit = 0;
    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx, ++bit) {
        int c = col + dx, r = row + dy;
        if (unsigned(c) < 3 && unsigned(r) < 3) {
            int zone = (2 - r) * 3 + c + 1;
            if (circles & CircleBit(zone)) state |= uint16_t(1u << bit);
        }
    }
    return state;
}

// Damage() result flags: bit 0 = a circle broke, bit 1 = the last circle cleared the tile.
constexpr int DamageBroke = 1, DamageCleared = 2;

enum class Overlay { Off, Nearby, All };

// Each tile is drawn as 9 zone sub-quads (3x3, 1/3 cell each). Every zone picks
// one of 512 frames from its 3x3 lattice-neighbourhood bits (own site plus the
// eight nearest lattice sites, including those in adjacent tiles). Frame
// composition is exact: adjacent sub-quads sample the same global closed field.
struct TileAtlas {
    static constexpr int tile = 32, extrude = 1, stride = tile + 2 * extrude;
    static constexpr int edgePixels = 8; // stepped rock pixels per zone axis
    static constexpr int cols = 32, rowsPerVariant = 16, variants = 1;
    static constexpr int rows = rowsPerVariant * variants;
    static constexpr int width = cols * stride, height = rows * stride;
    // Both layers are 512-frame zone atlases with the same geometry: rock uses
    // the circle lattice, cave uses the ground lattice (tile type != Space).
    // Rock R/A retain the full-resolution depth/coverage for the overview.
    // G stores the stepped contour: 0 outside, 1 on the lip, 255 in the body.
    // B packs the offset to the exposed lip (low/high nibble: x/y biased by 8).
    std::vector<xx::RGBA8> rock, cave;
    // Per-state average colour/alpha, used by the zoomed-out overview texture.
    std::array<xx::RGBA8, 512> rockLookup{}, caveLookup{};
    static constexpr xx::UVRect Rect(int state, int variant = 0) {
        int frame = (variant % variants) * 512 + state;
        return {uint16_t(frame % cols * stride + extrude), uint16_t(frame / cols * stride + extrude), tile, tile};
    }
    TileAtlas();
};

} // namespace terraex
