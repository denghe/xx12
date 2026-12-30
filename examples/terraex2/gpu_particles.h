#pragma once
#include "ship.h"
#include "xx_dx12.h"
#include <cstdint>
#include <vector>

namespace terraex2 {

class GpuParticleSystem {
public:
    static constexpr uint32_t kPoolSize = 65536u;
    static constexpr uint32_t kPoolMask = kPoolSize - 1u;
    static constexpr uint32_t kMaxPendingUpload = 8192u;

    struct Stats {
        uint32_t drawnBackFog{};
        uint32_t drawnFrontFog{};
        uint32_t drawnExhaust{};
        uint32_t drawnSolid{};
        uint32_t aliveFog{};
        uint32_t aliveSolid{};
    };

    struct FrameInput {
        Ship::ParticleMode mode{Ship::ParticleMode::GpuQuarterRt};
        double camX{}, camY{}, scale{};
        uint32_t winW{}, winH{};
        uint32_t simSteps{};
        float timeScale{1.f};
        float displayScale{1.f}; // GameBase::scale: design pixels -> physical pixels
        float fogGrowMul{1.f};
        float fogAlpha{0.34f};
        float fogFrontAlpha{0.18f};
        float hdrFxGain{1.f}; // HDR emissive particle RGB gain; 1 in SDR.
        bool allowEmit{true};
        bool clearPending{};
        std::vector<Ship::PendingGpuParticle> spawnFog;
        std::vector<Ship::PendingGpuParticle> spawnSolid;
    };

    void Init(xx::Texture const* vfxAtlasTex);
    void Reset();

    // Executes GPU upload, compute simulation, and fog layer generation (Combo A 1/4-RT or Combo B Tile Early-Out).
    void PrepareFrame(FrameInput& input);

    // Draws full-res GPU solid particles onto the active render target.
    // exhaustLayer = true: engine exhaust motes (behind ship); false: boulders, grit, shards, sparks, embers (in front of ship).
    void DrawSolidLayer(bool exhaustLayer);

    // Composites the pre-rendered/pre-composited quarter-res fog layer onto the active render target with bilinear upsampling.
    void DrawFogLayer(bool frontLayer);

    Stats const& GetStats() const { return stats; }

private:
    struct GpuParticleData {
        float px, py;
        float vx, vy;
        float rotation, rotSpeed;
        float size, sizeScale;
        float life, maxLife;
        uint32_t kindVar;
        uint32_t birthSeq;
    };
    static_assert(sizeof(GpuParticleData) == 48);

    struct SpawnCB {
        uint32_t ringHead;
        uint32_t spawnCount;
        uint32_t baseBirthSeq;
        uint32_t poolMask;
    };

    struct SimCB {
        float camRelX, camRelY;
        float anchorShiftX, anchorShiftY;
        float screenW, screenH;
        float fogW, fogH;
        float scale;
        float fogGrowMul;
        float fogAlpha;
        float fogFrontAlpha;
        uint32_t simSteps;
        uint32_t ringHead;
        uint32_t reverseOrder;
        uint32_t allowEmit;
        float timeScale;
        float displayScale;
        float pad1, pad2;
    };
    static_assert(sizeof(SimCB) == 80);

    struct DrawCB {
        float invHalfW, invHalfH;
        float pad0, pad1;
    };

    void EnsureTargets(uint32_t winW, uint32_t winH);
    void ClearPoolsGpu();

    bool initialized{};
    xx::Texture const* vfxAtlas{};
    D3D12_SAMPLER_DESC linearClampSampler{};

    // Compute pipelines
    xx::DX12Compute csSpawn;
    xx::DX12Compute csClearPool;
    xx::DX12Compute csClearCounters;
    xx::DX12Compute csStepFog;
    xx::DX12Compute csStepSolid;
    xx::DX12Compute csFinalizeArgs;

    // Graphics pipelines
    xx::DX12Pipeline solidPipe;
    xx::DX12Pipeline fogQuadPipe;
    xx::DX12Pipeline compTexPipe;

    // Persistent particle buffers
    xx::DX12Buffer fogPool;
    xx::DX12Buffer solidPool;
    xx::DX12Buffer spawnScratch;
    xx::DX12Buffer fogBackSprites;
    xx::DX12Buffer fogFrontSprites;
    xx::DX12Buffer exhaustInsts;
    xx::DX12Buffer solidInsts;
    xx::DX12Buffer countersBuf;
    xx::DX12Buffer drawArgsBuf;
    xx::DX12Buffer dispatchBackArgs;
    xx::DX12Buffer dispatchFrontArgs;

    // Async stats readback
    xx::DX12BufferReadback countersReadback;
    bool readbackInFlight{};
    Stats stats{};

    // Viewport-sized targets (1/4 resolution)
    uint32_t curWinW{}, curWinH{};
    uint32_t fogW{}, fogH{};
    Ship::ParticleMode lastFrameMode{Ship::ParticleMode::GpuQuarterRt};
    float curHdrFxGain{1.f};
    bool frameReady{};

    // Combo A: 1/4-res hardware render targets
    xx::DX12Texture fogBackRt;
    xx::DX12Texture fogFrontRt;

    // Floating origin & ring cursors
    double anchorX{}, anchorY{};
    bool hasAnchor{};
    uint32_t fogRingHead{};
    uint32_t solidRingHead{};
    uint32_t fogBirthSeq{1u};
    uint32_t solidBirthSeq{1u};

    std::vector<GpuParticleData> cpuScratch;
};

} // namespace terraex2
