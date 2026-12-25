#pragma once
#include "xx_dx12.h"
#include "xx_camera.h"
#include "materials.h"

namespace terra {

struct Area {
    int x0, y0, x1, y1; // half-open, in world cells
    static Area Brush(int x, int y, int radius);
};

struct Terrain {
    static constexpr int width = 38400, height = 16000, tile = 16;
    static constexpr int side = 256, cols = (width + side - 1) / side, rows = (height + side - 1) / side;
    static constexpr xx::XY size{ width * tile, height * tile };
    using Cells = std::array<Cell, side * side>;
    struct Chunk {
        Cells cells;
        uint64_t revision{}, savedRevision{};
        bool renderDirty{true}, overviewDirty{true};
    };

    uint64_t seed{};
    xx::XY start{};
    std::vector<Chunk> chunks;
    bool overviewDirty{true};

    static constexpr int Id(int x, int y) { return y / side * cols + x / side; }
    static constexpr int Index(int x, int y) { return y % side * side + x % side; }
    Cell Get(int x, int y) const { return chunks[Id(x, y)].cells[Index(x, y)]; }
    void Generate();
    void Dig(Area area);
    uint16_t TileIndex(int x, int y) const;
};

struct TerrainView {
    static constexpr int overviewStep = 16;
    struct Visible {
        int id;
        xx::XY pos;
    };
    std::vector<Visible> visible;
    std::unordered_map<int, xx::TiledTexture> maps;
    std::vector<uint16_t> tiles;
    std::vector<xx::RGBA8> overviewPixels;
    xx::Texture sky, atlas, overview;
    std::array<xx::RGBA8, materialCount> overviewColors{};
    xx::XY origin{}, skyScale{}, skyTiling{};
    float scale{}, atlasScale{}, mipLevel{};

    void LoadAssets();
    void Update(Terrain& world, xx::Camera const& camera);
    void BuildOverview(Terrain& world);
    void Draw();
};

} // namespace terra
