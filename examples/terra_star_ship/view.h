#pragma once
#include "universe.h"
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
    struct Visible { int id; xx::XY pos; };
    struct Page {
        std::vector<xx::RGBA8> pixels;
        xx::Texture texture;
        bool upload{};
    };
    std::array<Page, pages * pages> overview;
    std::unordered_map<int, xx::TiledTexture> maps;
    std::vector<Visible> visible;
    std::vector<uint16_t> tiles;
    xx::Texture atlas, stars, noise;
    std::array<xx::RGBA8, terra::materialCount> overviewColors{};
    xx::DX12Pipeline boundary, exhaust;
    struct SkyParams {
        xx::XY start, end; // projected world bounds, in pixels
        xx::XY offset, invTextureSize;
        float cellsPerPixel, width, depth, time;
    } sky{};
    static_assert(sizeof(SkyParams) == 48);
    xx::XY skyScale{};
    float tileScale{}, mipLevel{}, overviewScale{};
    bool showOverview{}, showBoundary{}, showRoom{};

    void LoadAssets();
    void Reset();
    void BuildOverview(Universe& world, LoadProgress& progress);
    void Update(Universe& world, xx::Camera const& camera);
    void PrepareBackdrop(xx::XY window);
    void DrawBackdrop();
    void DrawExhaust(ExhaustParams const& params);
    void Draw(Ship const& ship);
private:
    void RefreshPage(Universe& world, int px, int py);
};

} // namespace terra_star
