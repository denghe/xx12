#pragma once
#include "ship.h"
#include "xx_camera.h"
#include "xx_gamebase.h"

namespace terraex {

// Zoom is integral. Snap the shared origin once so every chunk samples at the
// same pixel phase, while the ship and its camera keep subpixel precision.
struct TileGrid {
    xx::XY origin;
    float scale;
    explicit TileGrid(xx::Camera const& camera)
        : origin((camera.ToScreenPos({}) + .5f).Floor()), scale(camera.scale) {}
    xx::XY ToScreenPos(xx::XY p) const { return origin + p * scale; }
    xx::XY ToLogicPos(xx::XY p) const { return (p - origin) / scale; }
    xx::XYi CellAt(xx::XY p) const { return ToLogicPos(p).Floor(); }
};

struct View {
    struct Glow { xx::XY pos; float radius; xx::RGBA8 color; float intensity; };
    struct Ring { xx::XY pos; float radius, inner; xx::RGBA8 color; };
    using Batch = std::vector<xx::Shader_QuadData>;
    xx::Texture sky, cave, rock, craft, gem;
    xx::Texture overview;
    std::vector<xx::RGBA8> overviewPixels;
    std::array<xx::RGBA8, 512> rockLookup{}, caveLookup{};
    uint64_t overviewSignature = ~0ull;
    bool lodMode{};
    Batch motes, gems, lines;
    std::vector<Glow> lights;
    std::vector<Ring> hullRings;
    xx::Shader_QuadData miner{};
    xx::XY skyScale{}, skyOffset{}, gridOrigin{};
    float gridScale{};

    void Init();
    void Prepare(Terrain const& world, Ship const& ship, Ship::Pose pose,
                 xx::Camera const& camera, bool grid, bool raw, Overlay overlay);
    void Draw();

private:
    // Matches rock.hlsl. The atlas and world grid are shared by every visible zone.
    xx::DX12Pipeline rockPipeline;
    struct RockView {
        xx::XY screenScale;
        float zoneSize;
        uint32_t edgePixels = TileAtlas::edgePixels;
        uint32_t atlasStep = TileAtlas::tile / TileAtlas::edgePixels;
    } rockView{};
    struct RockInstance {
        xx::XY center;
        xx::UV atlas, world;
        xx::RGBA8 tint;
    };
    static_assert(sizeof(RockInstance) == 20);
    static_assert(TileAtlas::tile % TileAtlas::edgePixels == 0);
    static_assert(Terrain::maskSide * TileAtlas::edgePixels <= 65536);

    struct ChunkView {
        uint64_t signature{};
        bool shaking{};
        Batch background, minerals;
        std::vector<RockInstance> surfaces;
        std::vector<Ring> rings;
    };
    std::array<ChunkView, Terrain::cols * Terrain::cols> chunks;
    std::vector<int> visible;
    struct TerrainFrame {
        xx::XY from{}, window{}, nearbyCenter{};
        float scale{};
        bool grid{}, raw{};
        Overlay overlay{};
        xx::XYi hovered{};
        bool operator==(TerrainFrame const&) const = default;
    } frame;
    void PrepareTerrain(Terrain const& world, Ship const& ship, xx::Camera const& camera,
                        xx::XY nearbyCenter, bool grid, bool raw, Overlay overlay);
    void PrepareShip(Ship const& ship, Ship::Pose pose, xx::Camera const& camera);
    void EnsureOverview(Terrain const& world, bool raw);
    void DrawTerrain(std::span<int const> ids);
};

} // namespace terraex
