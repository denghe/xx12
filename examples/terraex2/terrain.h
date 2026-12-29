#pragma once
#include "xx_prims.h"
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace enki { class TaskScheduler; }

namespace terraex2 {

struct ChunkKey {
    uint8_t lod{};
    int32_t cx{};
    int32_t cy{};
    uint64_t Pack() const {
        return (uint64_t(lod) << 48) | ((uint64_t(uint32_t(cy)) & 0xFFFFFFu) << 24) | (uint64_t(uint32_t(cx)) & 0xFFFFFFu);
    }
};

struct Terrain {
    static constexpr int MapShift = 30;
    static constexpr int64_t MapSize = int64_t(1) << MapShift; // 1,073,741,824 x 1,073,741,824 points (10.7亿 x 10.7亿)
    static constexpr int ChunkShift = 7;
    static constexpr int ChunkSize = 1 << ChunkShift;          // 128 x 128 points per chunk
    static constexpr int BaseChunks = 1 << (MapShift - ChunkShift); // 8,388,608 chunks/axis at LOD 0 (< 2^24 ChunkKey cap)
    static constexpr int MaxLod = MapShift - ChunkShift;       // 23 (LOD 23 = 1 root chunk covers entire 1.07B map)
    static constexpr int FallbackLod = MaxLod - 3;             // 20 (LOD 20..23 pre-warmed at startup: 85 chunks total)
    static constexpr size_t MaxUnmodifiedChunks = 4096;

    enum class Kind : uint8_t { Empty, Full, Mixed };

    struct Chunk {
        Kind kind{Kind::Empty};
        bool modified{};
        uint64_t revision{1};
        uint64_t lastUsedFrame{};
        // 128 rows x 2 uint64_t words (lo = x 0..63, hi = x 64..127); only allocated when kind == Mixed.
        std::unique_ptr<std::array<uint64_t, ChunkSize * 2>> bits;
    };

    struct CarveCapsule {
        double ax, ay, bx, by, radius, radius2;
        double minX, minY, maxX, maxY;
    };

    struct Contact {
        double normalX{}, normalY{};
        double depth{};
        double pointX{}, pointY{};
    };

    struct CarveCircle {
        double x{}, y{}, radius{};
    };

    uint64_t frameIndex{};
    uint32_t worldSeed{0x5A17C0DEu};
    double homeX{double(MapSize) * 0.5 + 260000000.0};
    double homeY{double(MapSize) * 0.5 - 42000000.0};

    Terrain();
    ~Terrain();
    Terrain(Terrain const&) = delete;
    Terrain& operator=(Terrain const&) = delete;

    void Reset(uint32_t seed = 0x5A17C0DEu);
    void BeginFrame() { ++frameIndex; }

    static constexpr int ChunksPerAxis(int lod) { return BaseChunks >> lod; }
    static constexpr int64_t CellSize(int lod) { return int64_t(1) << lod; }
    static constexpr int64_t ChunkWorldSize(int lod) { return int64_t(ChunkSize) << lod; }

    Chunk const* GetChunk(int lod, int cx, int cy);
    Chunk const* FindChunk(int lod, int cx, int cy) const;
    Chunk const* TouchChunk(int lod, int cx, int cy);

    // Generates a batch of missing chunks in parallel across worker threads.
    int GenerateBatch(std::vector<ChunkKey> const& keys);

    // Fast LOD-adaptive bitmask physics queries (O(1) with respect to ship scale).
    bool FindDeepestContact(double cx, double cy, double radius, int lod, Contact& out);
    double SweepCutterDistance(double cx, double cy, double radius, double dirX, double dirY, double maxStep, int lod);
    uint64_t CountSolidInCircle(double cx, double cy, double radius, int lod);

    // Collects solid cells whose AABB overlaps a circle at the given LOD (for progressive drill damage).
    // For ship LODs, optionally collect coarse air tiles that still contain fine rock separately.
    void CollectSolidCells(double cx, double cy, double radius, int lod, std::vector<std::pair<int64_t, int64_t>>& out,
                           size_t limit, std::vector<std::pair<int64_t, int64_t>>* remnants = nullptr);
    // Returns true if the cached chunk at (lod, tx, ty) is currently solid.
    bool IsSolidAt(int lod, int64_t tx, int64_t ty) const;
    // Clears a list of LOD 0 cells and batches LOD propagation. Returns number of cleared cells.
    uint64_t ClearCells(std::span<std::pair<int64_t, int64_t> const> cells);
    // Clears exact tile squares at the given LOD (zero spill into neighboring tiles) and batches LOD propagation.
    uint64_t ClearTiles(int lod, std::span<std::pair<int64_t, int64_t> const> tiles);

    // Tier 1 batched LOD 0 circle carving + merged PropagateUpBatch. Returns number of cleared cells.
    uint64_t CarveCircles(std::span<CarveCircle const> circles);

    // Replace a small area with a deterministic one-tile drilling fixture.
    void SetupShakeTestTile(double tileCenterX, double tileCenterY);

    // Carves a capsule stroke in world point coordinates.
    // Returns number of modified chunks.
    int EraseStroke(double x0, double y0, double x1, double y1, double radius);

    // Periodic LRU trim for unmodified procedural chunks (preserves LOD >= FallbackLod).
    void TrimCache();

    size_t CachedChunkCount() const { return chunks.size(); }
    size_t ModifiedChunkCount() const { return modifiedCount; }

private:
    std::unique_ptr<enki::TaskScheduler> scheduler;
    std::unordered_map<uint64_t, Chunk> chunks;
    std::vector<CarveCapsule> giantCarves;
    size_t modifiedCount{};
    size_t unmodifiedCount{};

    Chunk& EnsureChunk(int lod, int cx, int cy);
    void GenerateChunk(Chunk& out, int lod, int cx, int cy) const;
    bool SampleSolidRaw(double wx, double wy) const;
    void PropagateUp(int cx0, int cy0);
    void PropagateUpBatch(std::vector<std::pair<int, int>>& dirty);
    bool CarveChunkBits(Chunk& chunk, int lod, int cx, int cy, CarveCapsule const& cap);
    uint64_t CarveChunkCircle(Chunk& chunk, int lod, int cx, int cy, CarveCircle const& circle);
    void UpdateChunkKind(Chunk& chunk);
};

} // namespace terraex2
