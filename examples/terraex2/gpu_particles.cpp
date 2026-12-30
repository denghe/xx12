#include "gpu_particles.h"
#include "xx_gamebase.h"
#include <algorithm>
#include <cmath>

#include "gpu_particles_spawn_cs.h"
#include "gpu_particles_clear_pool_cs.h"
#include "gpu_particles_clear_counters_cs.h"
#include "gpu_particles_step_fog_cs.h"
#include "gpu_particles_step_solid_cs.h"
#include "gpu_particles_finalize_args_cs.h"
#include "gpu_particles_solid_vs.h"
#include "gpu_particles_solid_ps.h"
#include "gpu_particles_fog_quad_vs.h"
#include "gpu_particles_fog_quad_ps.h"
#include "gpu_particles_comp_tex_vs.h"
#include "gpu_particles_comp_tex_ps.h"

namespace terraex2 {

namespace {

constexpr uint32_t kFogSpriteBytes = 32u;
constexpr uint32_t kParticleInstBytes = 48u;

} // namespace

void GpuParticleSystem::Init(xx::Texture const* vfxAtlasTex) {
    vfxAtlas = vfxAtlasTex;

    linearClampSampler = {};
    linearClampSampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    linearClampSampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    linearClampSampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    linearClampSampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    linearClampSampler.MaxLOD = D3D12_FLOAT32_MAX;

    // Initialize Compute shaders
    csSpawn.Init(gpu_particles_spawn_cs);
    csClearPool.Init(gpu_particles_clear_pool_cs);
    csClearCounters.Init(gpu_particles_clear_counters_cs);
    csStepFog.Init(gpu_particles_step_fog_cs);
    csStepSolid.Init(gpu_particles_step_solid_cs);
    csFinalizeArgs.Init(gpu_particles_finalize_args_cs);

    // Initialize Graphics pipelines
    solidPipe.Init(
        gpu_particles_solid_vs, gpu_particles_solid_ps,
        {
            xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
            xx::DX12Binding::SRV(0, D3D12_SHADER_VISIBILITY_VERTEX),
            xx::DX12Binding::Texture(1, D3D12_SHADER_VISIBILITY_PIXEL),
            xx::DX12Binding::Sampler(1, D3D12_SHADER_VISIBILITY_PIXEL),
        });

    fogQuadPipe.Init(
        gpu_particles_fog_quad_vs, gpu_particles_fog_quad_ps,
        {
            xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
            xx::DX12Binding::SRV(0, D3D12_SHADER_VISIBILITY_VERTEX),
            xx::DX12Binding::Texture(1, D3D12_SHADER_VISIBILITY_PIXEL),
            xx::DX12Binding::Sampler(1, D3D12_SHADER_VISIBILITY_PIXEL),
        });

    compTexPipe.Init(
        gpu_particles_comp_tex_vs, gpu_particles_comp_tex_ps,
        {
            xx::DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
            xx::DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
        });


    // Allocate persistent particle buffers
    fogPool.Init(kPoolSize * sizeof(GpuParticleData), true);
    solidPool.Init(kPoolSize * sizeof(GpuParticleData), true);
    spawnScratch.Init(kMaxPendingUpload * sizeof(GpuParticleData), false);

    fogBackSprites.Init(kPoolSize * kFogSpriteBytes, true);
    fogFrontSprites.Init(kPoolSize * kFogSpriteBytes, true);
    exhaustInsts.Init(kPoolSize * kParticleInstBytes, true);
    solidInsts.Init(kPoolSize * kParticleInstBytes, true);

    countersBuf.Init(32u, true);
    drawArgsBuf.Init(96u, true);
    dispatchBackArgs.Init(16u, true);
    dispatchFrontArgs.Init(16u, true);


    cpuScratch.reserve(1024);
    initialized = true;
    Reset();
    ClearPoolsGpu();
}

void GpuParticleSystem::Reset() {
    hasAnchor = false;
    anchorX = anchorY = 0.0;
    fogRingHead = solidRingHead = 0u;
    fogBirthSeq = solidBirthSeq = 1u;
    stats = {};
    frameReady = false;
}

void GpuParticleSystem::ClearPoolsGpu() {
    if (!initialized) return;
    constexpr uint32_t groups = kPoolSize / 64u;
    csClearPool.Dispatch(groups, 1u, {}, {fogPool});
    csClearPool.Dispatch(groups, 1u, {}, {solidPool});
    csClearCounters.Dispatch(1u, 1u, {}, {countersBuf});
}

void GpuParticleSystem::EnsureTargets(uint32_t winW, uint32_t winH) {
    winW = std::max(1u, winW);
    winH = std::max(1u, winH);
    uint32_t newFogW = std::max(1u, (winW + 3u) / 4u);
    uint32_t newFogH = std::max(1u, (winH + 3u) / 4u);
    curWinW = winW;
    curWinH = winH;
    if (newFogW == fogW && newFogH == fogH && fogBackRt) return;

    fogW = newFogW;
    fogH = newFogH;
    fogBackRt.Init(fogW, fogH, DXGI_FORMAT_R8G8B8A8_UNORM, true, 1, {0, 0, 0, 0});
    fogFrontRt.Init(fogW, fogH, DXGI_FORMAT_R8G8B8A8_UNORM, true, 1, {0, 0, 0, 0});
}

void GpuParticleSystem::PrepareFrame(FrameInput& input) {
    frameReady = false;
    if (!initialized || !vfxAtlas) return;

    EnsureTargets(input.winW, input.winH);
    lastFrameMode = input.mode;
    curHdrFxGain = std::clamp(input.hdrFxGain, 1.f, 4.f);

    if (input.clearPending) {
        Reset();
        ClearPoolsGpu();
    }

    // Update floating origin anchor to preserve full float32 precision across the 2^30 world.
    float anchorShiftX = 0.f;
    float anchorShiftY = 0.f;
    if (!hasAnchor) {
        anchorX = std::floor(input.camX);
        anchorY = std::floor(input.camY);
        hasAnchor = true;
    } else if (std::abs(input.camX - anchorX) > 4096.0 || std::abs(input.camY - anchorY) > 4096.0) {
        double newAX = std::floor(input.camX);
        double newAY = std::floor(input.camY);
        anchorShiftX = float(anchorX - newAX);
        anchorShiftY = float(anchorY - newAY);
        anchorX = newAX;
        anchorY = newAY;
    }

    // Upload & spawn pending particles into GPU ring pools.
    auto uploadBatch = [&](std::vector<Ship::PendingGpuParticle>& src,
                           xx::DX12Buffer& dstPool,
                           uint32_t& ringHead,
                           uint32_t& birthSeq) {
        if (src.empty()) return;
        uint32_t count = uint32_t(std::min<size_t>(src.size(), kMaxPendingUpload));
        cpuScratch.resize(count);
        for (uint32_t i = 0; i < count; ++i) {
            auto const& p = src[i];
            GpuParticleData g{};
            // Pre-subtract anchorShift so StepFogCS/StepSolidCS adding anchorShift lands at exact (pos - newAnchor).
            g.px = float(p.position.x - anchorX) - anchorShiftX;
            g.py = float(p.position.y - anchorY) - anchorShiftY;
            g.vx = p.vx;
            g.vy = p.vy;
            g.rotation = p.rotation;
            g.rotSpeed = p.rotSpeed;
            g.size = p.size;
            g.sizeScale = p.sizeScale;
            g.life = p.life;
            g.maxLife = p.maxLife;
            g.kindVar = uint32_t(p.kind) | (uint32_t(p.variant) << 8u);
            g.birthSeq = 0u;
            cpuScratch[i] = g;
        }
        spawnScratch.Upload(cpuScratch.data(), count * uint32_t(sizeof(GpuParticleData)));
        SpawnCB scb{ringHead, count, birthSeq, kPoolMask};
        csSpawn.Dispatch((count + 63u) / 64u, 1u, {spawnScratch}, {dstPool}, &scb, sizeof(scb));
        ringHead = (ringHead + count) & kPoolMask;
        birthSeq = (birthSeq + count) & 0x3FFFFFFFu;
        if (birthSeq == 0u) birthSeq = 1u;
        src.clear();
    };

    uploadBatch(input.spawnFog, fogPool, fogRingHead, fogBirthSeq);
    uploadBatch(input.spawnSolid, solidPool, solidRingHead, solidBirthSeq);

    // Clear per-frame atomic counters.
    csClearCounters.Dispatch(1u, 1u, {}, {countersBuf});

    SimCB simCb{};
    simCb.camRelX = float(input.camX - anchorX);
    simCb.camRelY = float(input.camY - anchorY);
    simCb.anchorShiftX = anchorShiftX;
    simCb.anchorShiftY = anchorShiftY;
    simCb.screenW = float(curWinW);
    simCb.screenH = float(curWinH);
    simCb.fogW = float(fogW);
    simCb.fogH = float(fogH);
    simCb.scale = float(input.scale);
    simCb.fogGrowMul = input.fogGrowMul;
    simCb.fogAlpha = input.fogAlpha;
    simCb.fogFrontAlpha = input.fogFrontAlpha;
    simCb.simSteps = std::min(input.simSteps, 8u);
    simCb.allowEmit = input.allowEmit ? 1u : 0u;
    simCb.timeScale = std::clamp(input.timeScale, float(Ship::MinFracturePlaySpeed), float(Ship::MaxFracturePlaySpeed));
    simCb.displayScale = std::max(0.1f, input.displayScale);

    constexpr uint32_t poolGroups = kPoolSize / 64u;

    // Step fog pool & emit visible FogSprites.
    simCb.ringHead = fogRingHead;
    simCb.reverseOrder = 0u;
    csStepFog.Dispatch(poolGroups, 1u, {}, {fogPool, fogBackSprites, fogFrontSprites, countersBuf}, &simCb, sizeof(simCb));

    // Step solid pool & emit visible ParticleInstances.
    simCb.ringHead = solidRingHead;
    simCb.reverseOrder = 0u;
    csStepSolid.Dispatch(poolGroups, 1u, {}, {solidPool, exhaustInsts, solidInsts, countersBuf}, &simCb, sizeof(simCb));

    // Build GPU indirect draw & dispatch arguments.
    csFinalizeArgs.Dispatch(1u, 1u, {}, {countersBuf, drawArgsBuf, dispatchBackArgs, dispatchFrontArgs});

    // Non-blocking stats readback (zero GPU stalls).
    if (readbackInFlight) {
        uint32_t c[8]{};
        if (countersReadback.TryRead(c, sizeof(c))) {
            stats.drawnBackFog  = c[0];
            stats.drawnFrontFog = c[1];
            stats.drawnExhaust  = c[2];
            stats.drawnSolid    = c[3];
            stats.aliveFog      = c[4];
            stats.aliveSolid    = c[5];
            readbackInFlight = false;
        }
    }
    if (!readbackInFlight) {
        countersReadback.Copy(countersBuf, 32u, 0u);
        readbackInFlight = true;
    }

    // Generate the quarter-res fog layers according to active mode.
    if (input.mode == Ship::ParticleMode::GpuQuarterRt) {
        // Combo A: Hardware ROP alpha-blended indirect draw into 1/4-res offscreen RTs.
        auto& game = *xx::GameBase::instance;
        auto prevRt = xx::DX12GetRenderTarget();
        D3D12_RECT prevScissorRect{};
        D3D12_VIEWPORT prevViewport{};
        bool prevScissor = xx::DX12GetScissor(prevScissorRect, prevViewport);

        xx::DX12SetScissorEnabled(false);
        xx::DX12SetDepth(false, false);
        xx::DX12SetRasterizer(D3D12_CULL_MODE_NONE);
        xx::DX12SetBlend(game.blendDefault);

        DrawCB dcb{2.0f / float(fogW), 2.0f / float(fogH), 0.f, 0.f};
        fogQuadPipe.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        fogQuadPipe.SetConstants(0, &dcb, sizeof(dcb), true, false);

        constexpr float kClearZero[4]{0.f, 0.f, 0.f, 0.f};

        // Back fog RT (must bind texture AFTER DX12BindRenderTarget since BindRenderTarget clears SRV bindings)
        xx::DX12BindRenderTarget(fogBackRt);
        xx::DX12Viewport(int(fogW), int(fogH));
        xx::DX12ClearTarget(fogBackRt, kClearZero);
        xx::DX12BindTexture(1, *vfxAtlas);
        fogQuadPipe.SetBuffer(0, fogBackSprites);
        fogQuadPipe.DrawIndirect(drawArgsBuf, 1u, 0u);

        // Front fog RT
        xx::DX12BindRenderTarget(fogFrontRt);
        xx::DX12Viewport(int(fogW), int(fogH));
        xx::DX12ClearTarget(fogFrontRt, kClearZero);
        xx::DX12BindTexture(1, *vfxAtlas);
        fogQuadPipe.SetBuffer(0, fogFrontSprites);
        fogQuadPipe.DrawIndirect(drawArgsBuf, 1u, 16u);

        // Restore main render target & viewport
        xx::DX12BindRenderTarget(prevRt);
        xx::DX12Viewport(prevViewport);
        if (prevScissor) {
            xx::DX12SetScissorEnabled(true);
            xx::DX12SetScissorRect(prevScissorRect.left, prevScissorRect.top,
                                   prevScissorRect.right - prevScissorRect.left,
                                   prevScissorRect.bottom - prevScissorRect.top);
        }
    }

    frameReady = true;
}

void GpuParticleSystem::DrawSolidLayer(bool exhaustLayer) {
    if (!frameReady || !vfxAtlas) return;
    auto& game = *xx::GameBase::instance;
    xx::DX12SetDepth(false, false);
    xx::DX12SetRasterizer(D3D12_CULL_MODE_NONE);
    xx::DX12SetBlend(game.blendDefault);
    xx::DX12BindTexture(1, *vfxAtlas);

    DrawCB dcb{2.0f / float(curWinW), 2.0f / float(curWinH), curHdrFxGain, 0.f};
    solidPipe.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    solidPipe.SetConstants(0, &dcb, sizeof(dcb), true, false);
    solidPipe.SetBuffer(0, exhaustLayer ? exhaustInsts : solidInsts);
    solidPipe.DrawIndirect(drawArgsBuf, 1u, exhaustLayer ? 32u : 48u);
    ++game.drawCall;
}

void GpuParticleSystem::DrawFogLayer(bool frontLayer) {
    if (!frameReady) return;
    auto& game = *xx::GameBase::instance;
    xx::DX12SetDepth(false, false);
    xx::DX12SetRasterizer(D3D12_CULL_MODE_NONE);
    xx::DX12SetBlend(game.blendDefault);

    if (lastFrameMode == Ship::ParticleMode::GpuQuarterRt) {
        xx::DX12BindTexture(0, frontLayer ? fogFrontRt : fogBackRt, linearClampSampler);
        compTexPipe.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        compTexPipe.DrawIndirect(drawArgsBuf, 1u, frontLayer ? 80u : 64u);
        ++game.drawCall;
    }
}

} // namespace terraex2
