#pragma once
#include "settings.h"
#include "universe.h"
#include "xx_camera.h"
#include "xx_shader_spine.h"

namespace terra_star {

struct TreasureFlight {
    struct Pickup { BrokenTiles::Tile tile; int age, duration; float bend; };
    struct Sprite {
        xx::UVRect uv;
        xx::XY center;
        float scale, angle, glowRadius;
        xx::RGBA8 glow;
    };
    static constexpr size_t maxPickups = 512;
    std::vector<Pickup> pickups;
    std::vector<Sprite> sprites;
    void Tick(BrokenTiles const& broken);
    void Prepare(xx::Camera const& camera, double fraction, xx::XYd shipPosition);
    void Draw(xx::Texture& atlas) const;
};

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
