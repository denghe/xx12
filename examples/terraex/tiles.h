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
enum class Material : uint8_t { Space, Cave, Rock, Iron, Gold, Crystal, Bedrock };
constexpr uint8_t MaxHealth(Material m) {
    constexpr uint8_t hp[]{0, 0, 4, 7, 9, 12, 255};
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
    std::array<uint8_t, 9> damage{};
    bool Solid() const { return type >= Material::Rock && circles; }
    bool HasCircle(int zone) const { return (circles & CircleBit(zone)) != 0; }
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

// Damage() result flags: bit 0 = a circle broke, bit 1 = the last circle cleared the tile.
constexpr int DamageBroke = 1, DamageCleared = 2;

enum class Overlay { Off, Nearby, All };

// 512 = all nine-circle combinations, keypad bit = zone - 1. Frames are 48px with
// a one-texel extruded border; 32 columns by 16 rows are addressed by mask directly.
struct TileAtlas {
    static constexpr int tile = 48, extrude = 1, stride = tile + 2 * extrude;
    static constexpr int cols = 32, rows = 16;
    static constexpr int width = cols * stride, height = rows * stride;
    static constexpr int caveCols = 4, caveRows = 4;
    static constexpr int caveWidth = caveCols * stride, caveHeight = caveRows * stride;
    std::vector<xx::RGBA8> rock, ore, cave;
    static constexpr xx::UVRect Rect(int mask) {
        return {uint16_t(mask % cols * stride + extrude), uint16_t(mask / cols * stride + extrude), tile, tile};
    }
    static constexpr xx::UVRect CaveRect(int mask) {
        return {uint16_t(mask % caveCols * stride + extrude), uint16_t(mask / caveCols * stride + extrude), tile, tile};
    }
    TileAtlas();
};

} // namespace terraex
