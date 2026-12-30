#pragma once
#include "fracture_plans.h"
#include "gpu_particles.h"
#include "ship.h"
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
    static constexpr int MinLightRange = 4;
    static constexpr int MaxLightRange = 64;

    void Init(xx::RGBA8 bgColor);
    void Reset();
    void SetLighting(bool enabled, int range);
    void SetWeathering(bool enabled);
    void SetSkyLayers(bool nebulaEnabled, bool farEnabled, bool nearEnabled, bool legacy);
    void Prepare(Terrain& world, double camX, double camY, double scale, xx::XY window);
    void PrepareShip(Terrain& world, Ship& ship, Ship::Pose pose, double camX, double camY, double scale, xx::XY window,
                     bool showOverlay, Ship::ParticleMode particleMode, uint32_t simSteps);
    void Draw();

    void EnsureFracturePlans(int shardCount);
    FracturePlanSet const& GetFracturePlans() const { return fracturePlans; }

    GpuParticleSystem::Stats const& GpuStats() const { return gpuParticles.GetStats(); }

    bool lightingEnabled{true};
    bool weatheringEnabled{true};
    bool skyNebulaEnabled{true};
    bool skyFarEnabled{true};
    bool skyNearEnabled{true};
    bool skyLegacy{false};
    int lightRange{20};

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
        xx::Texture tex;     // Shaded texture used when viewing LOD == FallbackLod
        xx::Texture flatTex; // Rim-free smooth Linear silhouette used when streaming finer LODs (no bright block flash)
        uint64_t signature{};
        uint64_t flatSignature{};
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

    struct DetailDrawItem {
        xx::Texture* tex{};
        float sx0{}, sy0{}, sw{}, sh{};
        uint32_t cellBaseX{}, cellBaseY{};
        float tilePx{};
    };

    struct VisibleCell {
        int cx, cy;
        float sx0, sy0, sw, sh;
        float dist2;
    };

    struct GlowItem {
        xx::XY pos{};
        float radius{};
        xx::RGBA8 color{};
        float intensity{};
    };

    struct RingItem {
        xx::XY pos{};
        float radius{}, inner{};
        xx::RGBA8 color{};
    };

    struct TileShardInstance {
        float tilePosX{}, tilePosY{};
        float impactDx{}, impactDy{};
        float tilePx{}, ageTicks{}, invMaxLife{}, burstScale{};
        float r{}, g{}, b{}, heat{};
        uint32_t cellX{}, cellY{};
        float seedPhase{}, opacity{};
    };
    static_assert(sizeof(TileShardInstance) == 64);

    xx::RGBA8 clearColor{};
    xx::Texture skyNebula; // reserved: split nebula layer currently hidden
    xx::Texture skyFar;  // legacy baked nebula + far micro-stars
    xx::Texture skyNear; // legacy baked near stars
    xx::DX12Buffer skyStarBuf;
    uint32_t skyStarCount{};
    xx::DX12Pipeline skyStarPipe;
    xx::Texture craftTex;
    xx::Texture vfxAtlas;
    xx::Texture rockDetailAtlas;
    xx::Texture crackAtlas;
    xx::DX12Pipeline rockDetailPipe;
    xx::DX12Pipeline tileShardPipe;
    FracturePlanSet fracturePlans;
    xx::DX12Buffer fracturePlanVertBuf;
    xx::DX12Buffer fractureShardMetaBuf;
    std::array<std::vector<TileShardInstance>, Ship::FracturePlanCount> tileShardBuckets;
    float fractureFrontRatio{float(Ship::DefaultFractureFrontRatio)};
    float fractureShardDrag{float(Ship::DefaultFractureShardDrag)};
    std::unordered_map<TileKey, xx::RGBA8, TileKeyHash> damagedTileColors;
    GpuParticleSystem gpuParticles;
    GpuParticleSystem::FrameInput gpuFrame{};
    bool gpuFrameActive{};
    bool fxHdrActive{}; // HDR swapchain active this frame: boost emissive VFX above paper white.
    Ship::ParticleMode particleMode{Ship::ParticleMode::GpuQuarterRt};
    xx::Shader_QuadData shipQuad{};
    bool hasShipQuad{};
    std::vector<xx::Shader_QuadData> crackBack;     // 128x128 Nearest damaged tile cracks + molten heat (crackAtlas)
    std::vector<xx::Shader_QuadData> vfxBack;       // swirling dust & back sandstorm clouds (vfxAtlas)
    std::vector<xx::Shader_QuadData> vfxFront;    // non-emissive front quads: faceted rock boulders, grit sprays (vfxAtlas)
    std::vector<xx::Shader_QuadData> vfxEmissive; // HDR-only split of emissive front quads (impact stars, molten debris, shards, sparks, embers)
    std::vector<xx::Shader_QuadData> vfxHaze;     // foreground billowing sandstorm veil (vfxAtlas)
    std::vector<xx::Shader_QuadData> shipMotes; // engine plume + exhaust motes (whiteTex)
    std::vector<GlowItem> shipLights;
    std::vector<RingItem> shipRings;
    std::vector<xx::Shader_QuadData> overlayQuads; // debug collision tile AABBs & center dots (whiteTex)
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
    std::vector<DetailDrawItem> detailDrawList;
    std::array<xx::RGBA8, Terrain::ChunkSize * Terrain::ChunkSize> scratchPixels{};
    std::array<uint8_t, (Terrain::ChunkSize + 2 * MaxLightRange) * (Terrain::ChunkSize + 2 * MaxLightRange)> distBuf{};
    std::array<float, MaxLightRange * 3 + 1> lightLut{}; // Attenuation by 3-4 chamfer distance to air
    uint64_t frameCounter{};

    void RebuildLightLut();
    xx::RGBA8 DeepCoreColor() const;
    uint64_t StyleSignature() const;
    int AcquireSlot(uint64_t key);
    void EnsureFallback(Terrain& world, bool bakeShaded);
    void EmitFallback(int lod, int cx, int cy, float sx0, float sy0, float sw, float sh);
    void BakePixels(xx::Texture& tex, Terrain::Chunk const* grid[3][3], int lod, int cx, int cy);
    void BakeFlatPixels(xx::Texture& tex, Terrain::Chunk const* center);
    void DrawSkyStars(bool nearLayer, xx::GameBase& game);
};

} // namespace terraex2
