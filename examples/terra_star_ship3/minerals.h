#pragma once
#include "../terra/materials.h"

namespace terra_star {

constexpr bool HasTreasure(terra::Cell cell) {
    auto pattern = terra::materials[cell].pattern;
    return pattern == terra::Pattern::Metal || pattern == terra::Pattern::Gem ||
           pattern == terra::Pattern::Crystal || pattern == terra::Pattern::Geode;
}

namespace minerals {
// A ground frame spans multiple cells. The coordinates are world-relative,
// independent of chunk boundaries, exposed edges and the treasure pose.
constexpr int size = 256, span = 4, frameSize = span*size, columns = 4, levels = 6;
constexpr int extrude = 32, padding = 64, stride = frameSize + 2*extrude + padding;
constexpr int width = stride * columns, height = width;
static_assert((stride >> (levels-1)) % 4 == 0 && (extrude >> (levels-1)) >= 1);
constexpr auto groundSlots = [] {
    std::array<uint32_t,terra::materialCount> result{};
    result[terra::Cave] = 15;
    result[terra::Surface] = 0;
    result[terra::Dirt] = 1;
    for (int i=terra::firstRock; i<terra::firstMetal; ++i) result[i] = 2 + i-terra::firstRock;
    for (int i=0; i<terra::materialCount; ++i) {
        if (HasTreasure(terra::Cell(i))) result[i] = terra::materials[i].pattern == terra::Pattern::Metal ? 14 : 15;
    }
    return result;
}();
// Advance one cell horizontally each time the texture wraps vertically.
constexpr int X(uint16_t sprite, int x, int y) {
    return groundSlots[sprite/terra::atlasCols]%columns*stride + extrude + (x+y/span)%span*size;
}
constexpr int Y(uint16_t sprite, int y) { return groundSlots[sprite/terra::atlasCols]/columns*stride + extrude + y%span*size; }

// One high-resolution frame per save ID. The same pose is used on the rock
// and on the first frame of flight, independent of the exposed-edge bits.
namespace jewel {
constexpr int size = 256, levels = 5, columns = 8;
constexpr int extrude = 16, padding = 32, stride = size + 2*extrude + padding;
constexpr int width = columns*stride, height = (terra::materialCount+columns-1)/columns*stride;
static_assert(extrude >> (levels-1) >= 1 && stride % (1 << (levels-1)) == 0);
constexpr uint16_t X(uint16_t sprite) { return (sprite / terra::atlasCols % columns)*stride + extrude; }
constexpr uint16_t Y(uint16_t sprite) { return (sprite / terra::atlasCols / columns)*stride + extrude; }
struct Pose { float angle, scale; };
constexpr Pose poses[]{{0,1}, {.29f,.94f}, {-.36f,.98f}, {.57f,.91f},
                       {-.63f,.96f}, {.14f,1.02f}, {-.17f,.90f}, {.43f,1}};
static_assert(std::size(poses) == terra::variants);
} // namespace jewel

constexpr std::array<uint32_t, 15> header{0x32535354, 4, width, height, size, span, levels, extrude, padding,
    jewel::width, jewel::height, jewel::size, jewel::levels, jewel::extrude, jewel::padding};
} // namespace minerals
} // namespace terra_star
