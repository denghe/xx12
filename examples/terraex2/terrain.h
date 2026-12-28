#pragma once
#include "xx_prims.h"
#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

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
    static constexpr int MapShift = 17;
    static constexpr int MapSize = 1 << MapShift;         // 131,072 x 131,072 points
    static constexpr int ChunkShift = 7;
    static constexpr int ChunkSize = 1 << ChunkShift;     // 128 x 128 points per chunk
    static constexpr int BaseChunks = MapSize / ChunkSize; // 1024 chunks per axis at LOD 0
    static constexpr int MaxLod = MapShift - ChunkShift;  // 10 (LOD 10 = 1 root chunk covers entire 131k map)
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

    uint64_t frameIndex{};
    uint32_t worldSeed{0x5A17C0DEu};

    void Reset(uint32_t seed = 0x5A17C0DEu);
    void BeginFrame() { ++frameIndex; }

    static constexpr int ChunksPerAxis(int lod) { return BaseChunks >> lod; }
    static constexpr int CellSize(int lod) { return 1 << lod; }
    static constexpr int ChunkWorldSize(int lod) { return ChunkSize << lod; }
    static xx::XY HomePos() { return {65536.f + 35200.f, 65536.f - 4800.f}; }

    Chunk const* GetChunk(int lod, int cx, int cy);
    Chunk const* FindChunk(int lod, int cx, int cy) const;

    // Carves a capsule stroke in world point coordinates.
    // Returns number of modified chunks.
    int EraseStroke(double x0, double y0, double x1, double y1, double radius);

    // Periodic LRU trim for unmodified procedural chunks.
    void TrimCache();

    size_t CachedChunkCount() const { return chunks.size(); }
    size_t ModifiedChunkCount() const { return modifiedCount; }

private:
    std::unordered_map<uint64_t, Chunk> chunks;
    std::vector<CarveCapsule> giantCarves;
    size_t modifiedCount{};
    size_t unmodifiedCount{};

    Chunk& EnsureChunk(int lod, int cx, int cy);
    void GenerateChunk(Chunk& out, int lod, int cx, int cy) const;
    void PropagateUp(int cx0, int cy0);
    bool CarveChunkBits(Chunk& chunk, int lod, int cx, int cy, CarveCapsule const& cap);
    void UpdateChunkKind(Chunk& chunk);
};

} // namespace terraex2
