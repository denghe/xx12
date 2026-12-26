#pragma once
#include "../terra/materials.h"
#include "progress.h"
#include <memory>
#include <vector>

namespace terra_star {

using terra::Cell;
constexpr Cell vacuum = terra::Sky;

struct DigCircle {
    static constexpr int maxRadius = 2560;
    int x, y, radius; // Center cell; radius zero digs just this cell.
};

// One simulation step. A swept brush can erase millions of cells; only
// keep a bounded sample of the original atlas tiles for the visual effect.
struct BrokenTiles {
    struct Tile { int x, y; uint16_t sprite; };
    std::array<Tile, 32> tiles;
    int count{};
};

// The catalogue describes the original positions. Cells store the actual
// remaining terrain, including the exposed floor of a giant planet.
struct Body {
    int x, y, radius, type;
    uint32_t seed;
    static constexpr char const* names[]{"冰晶星", "熔岩星", "紫晶星", "翡翠星", "金砂星", "银辉星"};
    bool HasGround() const { return radius >= 1500; }
    Cell Interior() const { return HasGround() ? terra::Cave : vacuum; }
};

struct Universe {
    static constexpr int width = 65536, side = 256, cols = width / side, count = cols * cols;
    static constexpr int tile = 16;
    static_assert(width % side == 0);
    using Cells = std::array<Cell, side * side>;
    using Health = std::array<uint16_t, side * side>;
    struct ChunkData {
        Cells cells;
        Health health;
    };
    struct Chunk {
        std::unique_ptr<Cells> cells;
        std::unique_ptr<Health> health; // absent until the first nonlethal hit
        uint32_t occupied{}; // includes exposed ground, excludes vacuum
        uint64_t revision{}, savedRevision{};
        bool renderDirty{true}, overviewDirty{true};
    };

    // The saved universe uses the full grid. A temporary test room fits in
    // the first chunk and has its own collision and brush bounds.
    struct Size { int x, y; };
    Size size{width,width};
    Universe() = default;
    explicit Universe(Size room);
    bool IsRoom() const { return size.x != width; }
    void FillRoom(Cell material);

    uint64_t seed{};
    std::vector<Body> bodies;
    std::vector<int> giants;
    std::vector<Chunk> chunks = std::vector<Chunk>(count);

    static constexpr int Id(int x, int y) { return y / side * cols + x / side; }
    static constexpr int Index(int x, int y) { return y % side * side + x % side; }
    static constexpr uint16_t MaxHealth(Cell cell) {
        if (terra::Empty(cell)) return 0;
        if (cell < terra::firstRock) return 10;
        if (cell < terra::firstMetal) return 20;
        if (cell < terra::firstGem) return 30;
        if (cell < terra::firstCrystal) return 40;
        return 50;
    }
    Cell Get(int x, int y) const {
        auto& cells = chunks[Id(x, y)].cells;
        return cells ? (*cells)[Index(x, y)] : vacuum;
    }
    uint16_t GetHealth(int x, int y) const {
        auto& chunk = chunks[Id(x, y)];
        return chunk.health ? (*chunk.health)[Index(x, y)] : MaxHealth(Get(x, y));
    }
    bool Damage(int x, int y, uint16_t amount, BrokenTiles* broken = nullptr);
    void Generate(uint64_t worldSeed, LoadProgress& progress);
    void IndexGiants();
    Body const* GiantAt(int x, int y) const;
    void Dig(DigCircle brush, DigCircle const* previous = nullptr, BrokenTiles* broken = nullptr);
    uint16_t TileIndex(int x, int y) const;
private:
    std::vector<int> giantsByX;
    void DigRow(int y, int x0, int x1, BrokenTiles* broken);
};

} // namespace terra_star
