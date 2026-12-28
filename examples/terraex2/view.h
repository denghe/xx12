#pragma once
#include "terrain.h"
#include "xx_gamebase.h"
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace terraex2 {

struct View {
    static constexpr int PoolSize = 640; // 640 x (128x128 RGBA8 = 64KB) = 40 MB max VRAM (lazy-allocated)

    void Init(xx::RGBA8 bgColor);
    void Reset();
    void Prepare(Terrain& world, double camX, double camY, double scale, xx::XY window);
    void Draw();

    int activeLod{};
    int visibleChunks{};
    int visibleMixed{};
    int visibleDeepFull{};
    int bakedThisFrame{};

private:
    struct TextureSlot {
        xx::Texture tex;
        uint64_t key{~0ULL};
        uint64_t signature{};
        uint64_t lastUsedFrame{};
    };

    struct DrawItem {
        xx::Texture* tex{};
        xx::UVRect rect{};
        xx::XY pos{};
        xx::XY scale{};
        xx::RGBA8 color{};
    };

    xx::RGBA8 clearColor{};
    std::vector<TextureSlot> pool;
    std::unordered_map<uint64_t, int> keyToSlot;
    std::vector<DrawItem> drawList;
    std::array<xx::RGBA8, Terrain::ChunkSize * Terrain::ChunkSize> scratchPixels{};
    uint64_t frameCounter{};

    int AcquireSlot(uint64_t key);
    void BakeChunk(TextureSlot& slot, Terrain const& world, int lod, int cx, int cy,
                   Terrain::Chunk const* grid[3][3]);
};

} // namespace terraex2
