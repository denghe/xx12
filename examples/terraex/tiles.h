#pragma once
#include "xx_prims.h"
#include <array>

namespace terraex {

// Coordinates are in cells, +Y down. Bits name solid neighbours, never exposed faces.
enum Neighbour : uint8_t { Up = 1, Right = 2, Down = 4, Left = 8 };
enum class Material : uint8_t { Space, Cave, Rock, Iron, Gold, Crystal, Bedrock };
constexpr uint8_t MaxHealth(Material m) {
    constexpr uint8_t hp[]{0, 0, 4, 7, 9, 12, 255};
    return hp[int(m)];
}

struct Tile {
    Material type{};
    uint8_t hp{}, light{};
    uint8_t mask : 4 {};     // solid rock
    uint8_t backdrop : 4 {}; // asteroid including excavated cells
    bool Solid() const { return type >= Material::Rock; }
};
static_assert(sizeof(Tile) == 4);

constexpr float Dot(xx::XY a, xx::XY b) { return a.x*b.x + a.y*b.y; }

struct Contact {
    xx::XY point{}, normal{};
    float depth{};
};

// One convex outline per mask. The same edges drive the rasterizer and physics.
struct Shape {
    struct Edge {
        xx::XY start, delta, normal;
        float inverseLengthSquared;
        bool exposed;
    };
    std::array<Edge,8> edges{};
    int count{};
    bool Contains(xx::XY p) const;
    bool Intersect(xx::XY center, float radius, Contact& hit) const;
};

extern std::array<Shape,16> const shapes;

struct TileAtlas {
    static constexpr int tile = 8, extrude = 1, stride = tile+2*extrude, width = 4*stride;
    using Pixels = std::array<xx::RGBA8,width*width>;
    Pixels rock{}, ore{}, cave{};
    static constexpr xx::UVRect Rect(int mask) {
        return {uint16_t(mask%4*stride+extrude), uint16_t(mask/4*stride+extrude), tile, tile};
    }
    TileAtlas();
};

} // namespace terraex
