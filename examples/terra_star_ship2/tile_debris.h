#pragma once
#include "settings.h"
#include "universe.h"
#include "xx_camera.h"
#include "xx_shader_spine.h"

namespace terra_star {

struct TileDebris {
    FractureSettings settings;
    void Tick(BrokenTiles const& broken);
    void Prepare(xx::Camera const& camera, double fraction);
    void Draw(xx::Texture& atlas) const;

    struct Piece {
        std::vector<std::array<xx::XY,3>> triangles; // local tile coordinates / atlas UVs
        xx::XY pivot, velocity;
        float spin, lifetime;
    };
    struct Burst {
        xx::XY origin, uv;
        xx::RGBA8 accent;
        std::vector<Piece> pieces;
        float age{}, lifeLimit{.45f};
        int ticks{};
    };
    struct Flash { xx::XY center; float radius; xx::RGBA8 tint; };
    static constexpr size_t maxBursts = 64;
    std::vector<Burst> bursts;
    std::vector<Flash> flashes;
    std::vector<xx::Shader_SpineData> shadows, faces, facets;
};

} // namespace terra_star
