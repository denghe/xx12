#pragma once
#include "minerals.h"
#include "progress.h"
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace terra_star {

using terra::Cell;
constexpr Cell vacuum = terra::Sky;

class PlanetLibrary;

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
    std::array<Tile, 128> treasures;
    int treasureCount{};
};

// The catalogue describes the original positions. Cells store the actual
// remaining terrain, including the exposed floor of a giant planet.
struct WorldFillParams {
    float density = 1.f;   // 0..2: scales scatter counts, rings and debris streams
    float size = 1.f;      // 0.5..2: scales body radii and layout spacing
    bool homeSystem = true;
    std::array<float, 5> tierRatio{1.f, 1.f, 1.f, 1.f, 1.f}; // 0..1 per planet tier
};

struct Body {
    int x, y, radius, type;
    // In baked worlds this records the PlanetLibrary asset id used at
    // generation time. Procedural seeds remain accepted for hand-built test bodies.
    uint32_t seed;
    static constexpr char const* names[]{"冰晶星", "熔岩星", "紫晶星", "翡翠星", "金砂星", "银辉星"};
    bool HasGround() const { return radius >= 1500; }
    Cell Interior() const { return HasGround() ? terra::Cave : vacuum; }
};

struct Universe {
    static constexpr int width = 65536, side = 256, cols = width / side, count = cols * cols;
    static constexpr int tile = 16;
    // Distance field, two cells of smoothing and one shared texel per edge.
    static constexpr int lightRadius = 10;
    static constexpr int lightBorder = lightRadius + 2 + 1;
    static_assert(width % side == 0);
    // Fog of war: one bit per fogBlock x fogBlock cells, packed 8 blocks per
    // byte along X. That byte layout is uploaded directly as an R8 texture
    // (fogPackedWidth x fogSide), so revealing blocks needs no CPU expansion.
    // Chunk boundaries are multiples of fogBlock, so a fog block never
    // straddles two chunks.
    static constexpr int fogBlock = 4;
    static constexpr int fogSide = width / fogBlock;
    static constexpr int fogPackedWidth = fogSide / 8;
    static constexpr size_t fogBytes = size_t(fogPackedWidth) * fogSide;
    static_assert(side % (8 * fogBlock) == 0); // each packed byte belongs to one chunk
    using Cells = std::array<Cell, side * side>;
    using Health = std::array<uint16_t, side * side>;
    // Chunk cell storage. Loaded worlds borrow all cells from one contiguous
    // arena (no per-chunk heap allocation or page-zeroing during load), while
    // runtime-generated chunks own an individual allocation.
    struct CellsPtr {
        Cells* ptr{};
        bool owned{};
        CellsPtr() noexcept = default;
        CellsPtr(std::nullptr_t) noexcept {}
        CellsPtr(CellsPtr&& o) noexcept : ptr(std::exchange(o.ptr, nullptr)), owned(std::exchange(o.owned, false)) {}
        CellsPtr& operator=(CellsPtr&& o) noexcept {
            if (this != &o) { reset(); ptr = std::exchange(o.ptr, nullptr); owned = std::exchange(o.owned, false); }
            return *this;
        }
        CellsPtr(CellsPtr const&) = delete;
        CellsPtr& operator=(CellsPtr const&) = delete;
        CellsPtr& operator=(std::unique_ptr<Cells>&& p) noexcept { reset(); ptr = p.release(); owned = true; return *this; }
        CellsPtr& operator=(std::nullptr_t) noexcept { reset(); return *this; }
        ~CellsPtr() { reset(); }
        void reset() noexcept { if (owned) delete ptr; ptr = nullptr; owned = false; }
        Cells* get() const noexcept { return ptr; }
        Cells* operator->() const noexcept { return ptr; }
        Cells& operator*() const noexcept { return *ptr; }
        explicit operator bool() const noexcept { return ptr != nullptr; }
        friend bool operator==(CellsPtr const& p, std::nullptr_t) noexcept { return p.ptr == nullptr; }
        friend bool operator!=(CellsPtr const& p, std::nullptr_t) noexcept { return p.ptr != nullptr; }
        friend bool operator==(std::nullptr_t, CellsPtr const& p) noexcept { return p.ptr == nullptr; }
        friend bool operator!=(std::nullptr_t, CellsPtr const& p) noexcept { return p.ptr != nullptr; }
        static CellsPtr Borrow(Cells* p) noexcept { CellsPtr r; r.ptr = p; return r; }
    };
    using FogBits = std::vector<uint8_t>;
    struct ChunkData {
        Cells cells;
        Health health;
    };
    struct Chunk {
        CellsPtr cells;
        std::unique_ptr<Health> health; // absent until the first nonlethal hit
        uint32_t occupied{}; // includes exposed ground, excludes vacuum
        uint64_t revision{}, savedRevision{};
        bool renderDirty{true}, overviewDirty{true};
        bool generated{}; // cells may still be null when the generated chunk is all vacuum
        void EnsureHealth();
    };

    // The saved universe uses the full grid. A temporary test room fits in
    // the first chunk and has its own collision and brush bounds.
    struct Size { int x, y; };
    Size size{width,width};
    Universe();
    explicit Universe(Size room);
    bool IsRoom() const { return size.x != width; }
    void FillRoom(Cell material);
    void FillTreasureRoom();

    uint64_t seed{};
    std::vector<Body> bodies;
    std::vector<int> giants;
    // Contiguous backing storage for borrowed chunk cell arrays loaded from a save.
    std::unique_ptr<Cells[]> cellArena;
    std::vector<Chunk> chunks;
    struct Cargo {
        std::array<uint64_t, terra::materialCount> counts{};
        uint64_t total{}, savedTotal{};
    } cargo;
    // Packed fog bits. Fill() / storage load bake the full map, while these
    // bits begin hidden and are changed only by exploration.
    FogBits explored;
    void ResetFogCache();
    uint64_t exploredRevision{}, savedExploredRevision{};
    // Last saved ship position, heading and runtime scale (map-cell
    // coordinates). Valid after the ship spawns or a world with a stored ship
    // pose is loaded.
    struct ShipPose {
        double x{}, y{}, heading{};
        double scale{1.};
        bool valid{};
        uint64_t revision{}, savedRevision{};
    };
    ShipPose shipPose;
    // Last saved normal-view camera zoom (camera.logicScale). The whole-map
    // star chart does not overwrite it.
    struct ViewState {
        double zoom{};
        double minimapReduction{1000.0};
        bool valid{};
        uint64_t revision{}, savedRevision{};
    };
    ViewState viewState;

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
    // Blank map: no bodies, every chunk an empty generated vacuum chunk.
    void ResetEmpty(uint64_t worldSeed);
    // Parameterized layout + terrain generation (map editor auto-fill).
    void Fill(uint64_t worldSeed, std::shared_ptr<PlanetLibrary const> library = {},
              WorldFillParams const& params = {});
    bool IsExplored(int x, int y) const;
    bool IsExploredBlock(int bx, int by) const;
    // Reveal only blocks touching the vision circle. Return newly revealed
    // fog blocks; terrain is already baked.
    int RevealCircle(double cx, double cy, double radius);
    // Explicit viewport reveal (minimap navigation + held left button):
    // reveal fog blocks intersecting the cell rectangle. Returns newly
    // revealed blocks.
    int RevealRect(double x0, double y0, double x1, double y1);
    // Generate every chunk in the map up front (body-only chunks and vacuum
    // chunks alike), preserving already generated/edited chunks. Returns true
    // when at least one chunk was newly generated.
    bool GenerateAll();
    void IndexGiants();
    Body const* GiantAt(int x, int y) const;
    void Dig(DigCircle brush, DigCircle const* previous = nullptr, BrokenTiles* broken = nullptr);
    // Map editor brush: paint/erase a disk directly, maintaining chunk occupancy,
    // health, revisions and render/overview dirty flags.
    int PaintDisk(int cx, int cy, int radius, Cell material);
    // Same brush, but each target cell asks the callback for its new material
    // (used by the map editor's restore-to-saved brush).
    int PaintDiskCells(int cx, int cy, int radius, std::function<Cell(int, int)> const& materialAt,
                       std::function<uint16_t(int, int)> const& healthAt = {});
    void ClearLaunchArea();
    uint16_t TileIndex(int x, int y) const;
    std::shared_ptr<PlanetLibrary const> planetLibrary;
private:
    // One known fully revealed interval per row. Fog only grows between resets.
    struct FogSpan { int lo{}, end{}; };
    std::vector<FogSpan> fogSpans;
    bool allExplored{};
    int RevealSpan(int by, int lo, int end);
    int RevealAll();
    std::vector<int> giantsByX;
    void DigRow(int y, int x0, int x1, BrokenTiles* broken, bool collect = true);
};

} // namespace terra_star
