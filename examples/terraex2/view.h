#pragma once
#include "terrain.h"
#include "xx_gamebase.h"
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace terraex2 {

struct View {
    static constexpr int PoolSize = 512; // 512 x (128x128 RGBA8 = 64KB) = 32 MB pre-allocated VRAM
    static constexpr int FallbackGrid = Terrain::ChunksPerAxis(Terrain::FallbackLod); // 8x8 = 64

    void Init(xx::RGBA8 bgColor);
    void Reset();
    void Prepare(Terrain& world, double camX, double camY, double scale, xx::XY window);
    void Draw();

    int activeLod{};
    int visibleChunks{};
    int visibleMixed{};
    int visibleDeepFull{};
    int visibleFallback{};
    int bakedThisFrame{};

private:
    struct TextureSlot {
        xx::Texture tex;
        uint64_t key{~0ULL};
        uint64_t signature{};
        uint64_t lastUsedFrame{};
    };

    struct FallbackSlot {
        xx::Texture tex;     // Rim-shaded texture used when viewing LOD == FallbackLod
        xx::Texture flatTex; // Rim-free smooth Linear silhouette used when streaming finer LODs (no bright block flash)
        uint64_t signature{};
        bool hasTex{};
        bool empty{true};
        bool deepFull{};
    };

    struct DrawItem {
        xx::Texture* tex{};
        xx::UVRect rect{};
        xx::XY pos{};
        xx::XY scale{};
        xx::RGBA8 color{};
    };

    struct VisibleCell {
        int cx, cy;
        float sx0, sy0, sw, sh;
        float dist2;
    };

    xx::RGBA8 clearColor{};
    xx::Texture skyFar;
    xx::Texture skyNear;
    xx::XY skyScale{1.f, 1.f};
    xx::XY skyTiling{1.f, 1.f};
    xx::XY skyNearTiling{1.f, 1.f};
    xx::XY skyOffFar{};
    xx::XY skyOffNear{};
    double starPanFarX{}, starPanFarY{};
    double starPanNearX{}, starPanNearY{};
    double prevCamX{}, prevCamY{}, prevScale{};
    bool hasPrevCam{};

    std::vector<TextureSlot> pool;
    std::array<FallbackSlot, FallbackGrid * FallbackGrid> fallbackSlots{};
    std::unordered_map<uint64_t, int> keyToSlot;
    std::vector<VisibleCell> visibleCells;
    std::vector<ChunkKey> missingBatch;
    std::vector<DrawItem> drawList;
    std::array<xx::RGBA8, Terrain::ChunkSize * Terrain::ChunkSize> scratchPixels{};
    uint64_t frameCounter{};

    int AcquireSlot(uint64_t key);
    void EnsureFallback(Terrain& world);
    void EmitFallback(int lod, int cx, int cy, float sx0, float sy0, float sw, float sh);
    void BakePixels(xx::Texture& tex, Terrain::Chunk const* grid[3][3]);
    void BakeFlatPixels(xx::Texture& tex, Terrain::Chunk const* center);
};

} // namespace terraex2
