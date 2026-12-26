#pragma once
#include "universe.h"
#include "xx_camera.h"
#include "xx_shader_spine.h"

namespace terra_star {

struct TileDebris {
    void Tick(BrokenTiles const& broken);
    void Prepare(xx::Camera const& camera, double fraction);
    void Draw(xx::Texture& atlas) const;

    struct Shard {
        std::array<xx::XY,3> corners; // local tile coordinates, also used for the atlas UVs
        xx::XY pivot, velocity;
        float spin, lifetime;
    };
    struct Burst {
        xx::XY origin, uv;
        xx::RGBA8 accent;
        std::array<Shard,8> shards;
        int ticks{};
    };
    struct Flash { xx::XY center; float radius; xx::RGBA8 tint; };
    static constexpr size_t maxBursts = 64;
    std::vector<Burst> bursts;
    std::vector<Flash> flashes;
    std::vector<xx::Shader_SpineData> shadows, faces, facets;
};

} // namespace terra_star
