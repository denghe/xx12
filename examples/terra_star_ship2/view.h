#pragma once
#include "universe.h"
#include "tile_fracture.h"
#include "xx_camera.h"
#include "xx_dx12.h"
#include <unordered_map>

namespace terra_star {

struct Ship;
struct ExhaustParams;

struct View {
    static constexpr int pageChunks = 8, pages = Universe::cols / pageChunks;
    static_assert(Universe::cols % pageChunks == 0);
    static constexpr int step = 8, pageSize = pageChunks * Universe::side / step;
    struct Visible {
        int id; xx::XY pos;
        xx::XY topLeft, size, mapSize, originCell;
    };
    struct CrackDraw { xx::XY center; float length, thickness, angle; xx::RGBA8 color; };
    struct ChunkMap {
        xx::TiledTexture map;
        xx::Texture light;
    };
    struct Page {
        std::vector<xx::RGBA8> pixels;
        xx::Texture texture;
        bool upload{};
    };
    std::array<Page, pages * pages> overview;
    std::unordered_map<int, ChunkMap> maps;
    FractureSettings fractureSettings;
    std::unordered_map<uint64_t, TileFracture> fractures;
    std::vector<Visible> visible;
    std::vector<CrackDraw> cracks;
    std::vector<uint16_t> tiles;
    std::vector<uint16_t> terrainDist, terrainCaveDist;
    std::vector<uint8_t> terrainLight;
    xx::Texture atlas, treasureAtlas, stars, noise, fogOverlay;
    uint64_t fogUploadedRevision = ~uint64_t{};
    std::vector<uint8_t> fogCurrentBits, fogPreviousBits;
    std::array<xx::RGBA8, terra::materialCount> overviewColors{};
    xx::DX12Pipeline boundary, exhaust, shipDetail, terrain;
    struct SkyParams {
        xx::XY start, end; // projected world bounds, in pixels
        xx::XY offset, invTextureSize;
        float cellsPerPixel, width, depth, time;
    } sky{};
    xx::XY skyScale{};
    float mipLevel{}, jewelMip{}, overviewScale{};
    float cellPixels{}, jaggedFade{};
    float fogFade{};
    bool showOverview{}, showBoundary{}, showRoom{};

    void LoadAssets();
    void Reset();
    void ResetFractures() { fractures.clear(); }
    void Update(Universe& world, xx::Camera const& camera);
    void PrepareBackdrop(xx::XY window);
    void DrawBackdrop();
    void DrawFog();
    void DrawExhaust(ExhaustParams const& params);
    void Draw(Ship const& ship);
private:
    void DrawTerrain(int layer);
    void RefreshPage(Universe& world, int px, int py);
    void UploadFog(Universe const& world, xx::Camera const& camera);
    void UpdateLightMap(xx::Texture& light, Universe const& world, int originX, int originY, int w, int h);
};

} // namespace terra_star
