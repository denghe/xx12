#pragma once
#include "../terra/materials.h"

namespace terra_star {

constexpr bool HasTreasure(terra::Cell cell) {
    auto pattern = terra::materials[cell].pattern;
    return pattern == terra::Pattern::Metal || pattern == terra::Pattern::Gem ||
           pattern == terra::Pattern::Crystal || pattern == terra::Pattern::Geode;
}

// TileIndex still includes the edge mask for the terrain shader. The baker
// only needs one copy of each underlying material/variant for all 16 masks.
namespace minerals {
constexpr int size = terra::tilePixels, levels = 4;
constexpr int extrude = 8, padding = 16, stride = size + 2*extrude + padding;
constexpr int width = stride * terra::variants, height = stride * terra::materialCount;
static_assert((stride >> (levels-1)) % 4 == 0 && (extrude >> (levels-1)) >= 1);
constexpr std::array<uint32_t, 8> header{0x32535354, 1, width, height, size, levels, extrude, padding};
constexpr uint16_t X(uint16_t sprite) { return (sprite % terra::variants)*stride + extrude; }
constexpr uint16_t Y(uint16_t sprite) { return (sprite / terra::atlasCols)*stride + extrude; }
} // namespace minerals
} // namespace terra_star
