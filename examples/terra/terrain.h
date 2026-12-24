#pragma once
#include "xx_dx12.h"

namespace terra {

struct Terrain {
    static constexpr int width = 768, height = 320, tile = 16;
    static constexpr xx::XY size{ width * tile, height * tile };

    xx::Texture sky, atlas;
    xx::TiledTexture map;
    xx::XY start{};

    void Generate(uint64_t seed);
};

} // namespace terra
