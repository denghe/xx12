// TerraEx2 GPU Compute Particle System & Dual Fog Rendering Pipelines
// - Combo A: Compute Simulation + 1/4-Res Offscreen Fog RT (Hardware ROP Alpha Blend)
// Kept strictly inside examples/terraex2/ per AGENTS.md.

struct GpuParticle {
    float2 pos;        // world cells relative to floating origin anchor
    float2 vel;        // world cells / second
    float  rotation;   // radians
    float  rotSpeed;   // radians / tick (120 Hz)
    float  size;       // world cells
    float  sizeScale;  // world reference at spawn: tile side or ship half-width
    float  life;       // remaining ticks
    float  maxLife;    // initial ticks
    uint   kindVar;    // bits 0..7 = Kind, bits 8..15 = variant
    uint   birthSeq;   // monotonic spawn sequence (for Front-to-Back sorting)
};

struct FogSprite {
    float2 fogPos;     // center in fog-buffer pixel coordinates
    float  halfSize;   // half-extent in fog-buffer pixels
    float  invHalfSize;// 1.0 / halfSize
    float  cosRot;     // cos(rotation)
    float  sinRot;     // sin(rotation)
    uint   color;      // packed premultiplied RGBA8
    uint   meta;       // bits 0..1 = spriteId (0..1 Dust, 2..3 SandCloud), bits 2..31 = birthSeq
};

struct ParticleInstance {
    float2 screenPos;  // full-res screen pixels (top-left origin)
    float2 halfSize;   // full-res half width/height in pixels
    float2 uvMin;      // normalized atlas UV min
    float2 uvSize;     // normalized atlas UV extent (0 => solid white quad)
    float  cosRot;     // cos(rotation)
    float  sinRot;     // sin(rotation)
    uint   color;      // packed premultiplied RGBA8
    uint   flags;      // bit 0: emissive VFX (receives HDR gain when HDR output is active)
};

static const uint kPoolSize = 65536u;
static const uint kPoolMask = 65535u;
static const uint kAgeBands = 16u;
static const float kDt = 1.0f / 120.0f;

// Particle::Kind enum values matching ship.h
static const uint kKindDebris  = 0u;
static const uint kKindDust    = 1u;
static const uint kKindSandFog = 2u;
static const uint kKindGrit    = 3u;
static const uint kKindExhaust = 4u;
static const uint kKindSpark   = 5u;
static const uint kKindEmber   = 6u;
static const uint kKindShard   = 7u;

uint PackRGBA8(float4 c) {
    uint4 q = uint4(clamp(c * 255.0f + 0.5f, 0.0f, 255.0f));
    return q.r | (q.g << 8u) | (q.b << 16u) | (q.a << 24u);
}

float4 UnpackRGBA8(uint p) {
    return float4(
        float(p & 0xFFu),
        float((p >> 8u) & 0xFFu),
        float((p >> 16u) & 0xFFu),
        float((p >> 24u) & 0xFFu)
    ) * (1.0f / 255.0f);
}

uint PremultiplyPack(float3 rgb255, float alpha) {
    float a = saturate(alpha);
    float3 p = clamp(rgb255 * a + 0.5f, 0.0f, 255.0f);
    uint r = uint(p.r);
    uint g = uint(p.g);
    uint b = uint(p.b);
    uint au = uint(clamp(a * 255.0f + 0.5f, 0.0f, 255.0f));
    return r | (g << 8u) | (b << 16u) | (au << 24u);
}

// ============================================================================
// 1. SpawnParticlesCS: copies uploaded spawns into ring buffer pool
// ============================================================================
#ifdef CS_SPAWN
cbuffer SpawnCB : register(b0) {
    uint ringHead;
    uint spawnCount;
    uint baseBirthSeq;
    uint poolMask;
};
StructuredBuffer<GpuParticle>   SpawnIn : register(t0);
RWStructuredBuffer<GpuParticle> PoolOut : register(u0);

[numthreads(64, 1, 1)]
void SpawnParticlesCS(uint3 dtid : SV_DispatchThreadID) {
    uint i = dtid.x;
    if (i >= spawnCount) return;
    GpuParticle p = SpawnIn[i];
    p.birthSeq = (baseBirthSeq + i) & 0x3FFFFFFFu;
    uint slot = (ringHead + i) & poolMask;
    PoolOut[slot] = p;
}
#endif

// ============================================================================
// 2. ClearPoolCS: zeroes life of all particles in a pool (reset / style switch)
// ============================================================================
#ifdef CS_CLEAR_POOL
RWStructuredBuffer<GpuParticle> PoolOut : register(u0);

[numthreads(64, 1, 1)]
void ClearPoolCS(uint3 dtid : SV_DispatchThreadID) {
    uint i = dtid.x;
    if (i >= kPoolSize) return;
    PoolOut[i].life = 0.0f;
}
#endif

// ============================================================================
// 3. ClearCountersCS: resets per-frame atomic counters (8 uints)
// ============================================================================
#ifdef CS_CLEAR_COUNTERS
RWByteAddressBuffer Counters : register(u0);

[numthreads(1, 1, 1)]
void ClearCountersCS() {
    Counters.Store4(0, uint4(0, 0, 0, 0));
    Counters.Store4(16, uint4(0, 0, 0, 0));
}
#endif

// ============================================================================
// 4. StepFogCS: simulates 65536 fog/dust particles & emits visible FogSprites
// ============================================================================
#ifdef CS_STEP_FOG
cbuffer SimCB : register(b0) {
    float2 camRel;       // camera position relative to floating origin anchor (world cells)
    float2 anchorShift;  // shift applied to particle.pos when floating origin moves
    float2 screenSize;   // full-res viewport size (pixels)
    float2 fogSize;      // 1/4-res fog buffer size (pixels)
    float  scale;        // world cells -> screen pixels
    float  fogGrowMul;   // ActiveVfxParams().fogScale
    float  fogAlpha;     // ActiveVfxParams().fogAlpha
    float  fogFrontAlpha;// ActiveVfxParams().fogFrontAlpha
    uint   simSteps;     // 120Hz ticks to simulate this frame (0..8)
    uint   ringHead;     // current ring write cursor (oldest slot)
    uint   reverseOrder; // 0 = oldest->newest (Combo A), 1 = newest->oldest (Combo B)
    uint   allowEmit;    // 0 when zoomed out beyond ship beacon threshold
    float  timeScale;    // global particle & fracture playback speed (0.01 .. 2.00)
    float  displayScale; // design pixels -> physical pixels
    float2 _simPad;
};

RWStructuredBuffer<GpuParticle> FogPool     : register(u0);
RWStructuredBuffer<FogSprite>   BackOut     : register(u1);
RWStructuredBuffer<FogSprite>   FrontOut    : register(u2);
RWByteAddressBuffer             Counters    : register(u3);

[numthreads(64, 1, 1)]
void StepFogCS(uint3 dtid : SV_DispatchThreadID) {
    uint tid = dtid.x;
    if (tid >= kPoolSize) return;
    uint slot = reverseOrder ? ((ringHead - 1u - tid) & kPoolMask) : ((ringHead + tid) & kPoolMask);

    GpuParticle p = FogPool[slot];
    if (p.life <= 0.0f) return;

    p.pos += anchorShift;

    uint kind = p.kindVar & 0xFFu;
    uint variant = (p.kindVar >> 8u) & 0xFFu;

    if (simSteps > 0u) {
        float dtScale = clamp(timeScale, 0.01f, 2.0f);
        float normRef = (kind == kKindSandFog) ? 180.0f : 55.0f;
        float lifeNorm = max(1.0f, p.maxLife / normRef);
        float invMaxLife = 1.0f / max(1.0f, p.maxLife);
        float swirlSign = (variant & 1u) ? -1.0f : 1.0f;
        float swirlK = ((kind == kKindSandFog) ? (0.018f * swirlSign) : (0.045f * swirlSign)) * dtScale;
        float growBase = ((kind == kKindSandFog) ? 0.044f : 0.0085f) * p.sizeScale * fogGrowMul / lifeNorm * dtScale;
        float drag = pow((kind == kKindSandFog) ? 0.976f : 0.968f, dtScale);
        float dt = kDt * dtScale;
        float rotStep = p.rotSpeed * dtScale;

        [loop]
        for (uint step = 0u; step < simSteps; ++step) {
            float2 swirl = float2(-p.vel.y, p.vel.x);
            p.vel = (p.vel + swirl * swirlK) * drag;
            float age = saturate(1.0f - p.life * invMaxLife);
            // Smooth asymptotic growth: matches exact 1.0x volume at default life, prevents runaway wall growth at 2.5x life.
            p.size += growBase * (1.28f * (1.0f - age * 0.44f));
            p.pos += p.vel * dt;
            p.rotation += rotStep;
            p.life -= dtScale;
            if (p.life <= 0.0f) break;
        }
    }

    FogPool[slot] = p;
    if (p.life <= 0.0f) return;

    uint dummy;
    Counters.InterlockedAdd(16u, 1u, dummy); // aliveFogCount
    if (!allowEmit) return;

    float2 screenPos = (p.pos - camRel) * scale + screenSize * 0.5f;
    float t = saturate(p.life / max(1.0f, p.maxLife));

    float pSizePx = 0.0f;
    float alpha = 0.0f;
    float3 tint255 = float3(255.0f, 255.0f, 255.0f);
    uint spriteId = 0u;
    bool isFront = false;

    if (kind == kKindDust) {
        pSizePx = p.size * scale * (1.20f - 0.25f * t);
        if (pSizePx < 1.2f * displayScale || fogAlpha <= 0.004f) return;
        tint255 = (variant & 4u) ? float3(86.0f, 84.0f, 92.0f)
                : (variant & 2u) ? float3(216.0f, 174.0f, 128.0f)
                                 : float3(148.0f, 174.0f, 206.0f);
        float maxA = fogAlpha * ((variant & 2u) ? 0.76f : (variant & 4u) ? 0.80f : 0.82f);
        alpha = min(1.0f, t * 1.8f) * saturate(maxA);
        spriteId = (variant & 1u); // 0 or 1
        isFront = false;
    } else {
        pSizePx = p.size * scale;
        if (pSizePx < 2.0f * displayScale) return;
        isFront = (variant & 8u) != 0u;
        float baseA = isFront ? fogFrontAlpha : fogAlpha;
        if (baseA <= 0.004f) return;
        float age = 1.0f - t;
        float env = min(1.0f, age * 6.0f) * min(1.0f, t * 2.1f);
        uint pal = (variant >> 1u) & 3u;
        tint255 = (pal == 0u) ? float3(176.0f, 150.0f, 120.0f)
                : (pal == 1u) ? float3(214.0f, 174.0f, 124.0f)
                : (pal == 2u) ? float3(236.0f, 202.0f, 150.0f)
                              : float3(74.0f, 78.0f, 88.0f);
        alpha = env * saturate(baseA);
        spriteId = 2u + (variant & 1u); // 2 or 3
    }

    if (alpha <= 0.003f) return;

    float halfPx = pSizePx * 0.5f;
    // Tight rotated bounding radius = halfPx * sqrt(2)
    float boundPx = halfPx * 1.42f;
    if (screenPos.x < -boundPx || screenPos.x > screenSize.x + boundPx ||
        screenPos.y < -boundPx || screenPos.y > screenSize.y + boundPx) {
        return;
    }

    float2 toFog = fogSize / max(screenSize, float2(1.0f, 1.0f));
    float2 fogPos = screenPos * toFog;
    float halfFog = max(0.5f, halfPx * toFog.x);

    float s, c;
    sincos(p.rotation, s, c);

    FogSprite sp;
    sp.fogPos = fogPos;
    sp.halfSize = halfFog;
    sp.invHalfSize = 1.0f / halfFog;
    sp.cosRot = c;
    sp.sinRot = s;
    sp.color = PremultiplyPack(tint255, alpha);
    uint ageBand = min(kAgeBands - 1u, uint(saturate(1.0f - t) * float(kAgeBands)));
    sp.meta = (spriteId & 3u) | ((ageBand & 15u) << 2u) | ((p.birthSeq & 0x03FFFFFFu) << 6u);

    uint outIdx;
    if (isFront) {
        Counters.InterlockedAdd(4u, 1u, outIdx);
        if (outIdx < kPoolSize) FrontOut[outIdx] = sp;
    } else {
        Counters.InterlockedAdd(0u, 1u, outIdx);
        if (outIdx < kPoolSize) BackOut[outIdx] = sp;
    }
}
#endif

// ============================================================================
// 5. StepSolidCS: simulates 65536 solid/spark/debris/grit/shard/ember/exhaust
// ============================================================================
#ifdef CS_STEP_SOLID
cbuffer SimCB : register(b0) {
    float2 camRel;
    float2 anchorShift;
    float2 screenSize;
    float2 fogSize;
    float  scale;
    float  fogGrowMul;
    float  fogAlpha;
    float  fogFrontAlpha;
    uint   simSteps;
    uint   ringHead;
    uint   reverseOrder;
    uint   allowEmit;
    float  timeScale;
    float  displayScale;
    float2 _simPad;
};

RWStructuredBuffer<GpuParticle>      SolidPool  : register(u0);
RWStructuredBuffer<ParticleInstance> ExhaustOut : register(u1);
RWStructuredBuffer<ParticleInstance> FrontOut   : register(u2);
RWByteAddressBuffer                  Counters   : register(u3);

// Atlas is 256 x 128
static const float2 kInvAtlas = float2(1.0f / 256.0f, 1.0f / 128.0f);

[numthreads(64, 1, 1)]
void StepSolidCS(uint3 dtid : SV_DispatchThreadID) {
    uint tid = dtid.x;
    if (tid >= kPoolSize) return;
    uint slot = (ringHead + tid) & kPoolMask;

    GpuParticle p = SolidPool[slot];
    if (p.life <= 0.0f) return;

    p.pos += anchorShift;

    uint kind = p.kindVar & 0xFFu;
    uint variant = (p.kindVar >> 8u) & 0xFFu;

    if (simSteps > 0u) {
        float dtScale = clamp(timeScale, 0.01f, 2.0f);
        float dt = kDt * dtScale;
        float rotStep = p.rotSpeed * dtScale;
        float gritDrag = pow(0.975f, dtScale);
        float sparkDrag = pow(0.955f, dtScale);
        float debrisDrag = pow(0.980f, dtScale);
        float shardDrag = pow(0.976f, dtScale);
        float emberDrag = pow(0.972f, dtScale);
        float exhaustDrag = pow(0.982f, dtScale);
        float gritGrow = 0.009f * p.sizeScale * dtScale;
        float emberSwirl = ((variant & 1u) ? 0.06f : -0.06f) * dtScale;

        [loop]
        for (uint step = 0u; step < simSteps; ++step) {
            if (kind == kKindGrit) {
                p.size += gritGrow;
                p.vel *= gritDrag;
            } else if (kind == kKindSpark) {
                p.vel *= sparkDrag;
                p.rotation = atan2(p.vel.y, p.vel.x);
            } else if (kind == kKindDebris) {
                p.vel *= debrisDrag;
            } else if (kind == kKindShard) {
                p.vel *= shardDrag;
            } else if (kind == kKindEmber) {
                float2 swirl = float2(-p.vel.y, p.vel.x);
                p.vel = (p.vel + swirl * emberSwirl) * emberDrag;
            } else { // Exhaust
                p.vel *= exhaustDrag;
            }
            p.pos += p.vel * dt;
            p.rotation += rotStep;
            p.life -= dtScale;
            if (p.life <= 0.0f) break;
        }
    }

    SolidPool[slot] = p;
    if (p.life <= 0.0f) return;

    uint dummy;
    Counters.InterlockedAdd(20u, 1u, dummy); // aliveSolidCount
    if (!allowEmit) return;

    float2 screenPos = (p.pos - camRel) * scale + screenSize * 0.5f;
    float cullMargin = 128.0f * displayScale;
    if (screenPos.x < -cullMargin || screenPos.x > screenSize.x + cullMargin ||
        screenPos.y < -cullMargin || screenPos.y > screenSize.y + cullMargin) {
        return;
    }

    float t = saturate(p.life / max(1.0f, p.maxLife));
    float fade = min(1.0f, t * 2.4f);

    ParticleInstance inst;
    inst.screenPos = screenPos;
    inst.flags = 0u;
    float s, c;
    sincos(p.rotation, s, c);
    inst.cosRot = c;
    inst.sinRot = s;

    bool toExhaust = false;

    if (kind == kKindGrit) {
        float pSize = p.size * scale * (0.55f + 0.45f * fade);
        if (pSize < 2.0f * displayScale) return;
        float3 tint = (variant & 2u) ? float3(224.0f, 192.0f, 152.0f)
                    : (variant & 4u) ? float3(172.0f, 232.0f, 255.0f)
                                     : float3(166.0f, 186.0f, 212.0f);
        inst.halfSize = float2(pSize, pSize) * 0.5f;
        inst.uvMin = float2(128.0f + float(variant & 1u) * 64.0f, 64.0f) * kInvAtlas;
        inst.uvSize = float2(64.0f, 64.0f) * kInvAtlas;
        inst.color = PremultiplyPack(tint, fade * 0.92f);
    } else if (kind == kKindDebris) {
        float pSize = p.size * scale * (0.45f + 0.55f * fade);
        if (pSize < 1.2f * displayScale) return;
        bool moltenRock = (variant & 4u) != 0u;
        float hot = moltenRock ? max(0.0f, (t - 0.35f) * 1.6f) : max(0.0f, (t - 0.72f) * 3.5f);
        float3 tint = clamp(float3(
            (moltenRock ? 245.0f : 232.0f) + 18.0f * hot,
            (moltenRock ? 186.0f : 235.0f) - 24.0f * hot,
            (moltenRock ? 140.0f : 248.0f) - 72.0f * hot
        ), 0.0f, 255.0f);
        inst.halfSize = float2(pSize, pSize) * 0.5f;
        inst.uvMin = float2(float(variant & 3u) * 32.0f, 32.0f) * kInvAtlas;
        inst.uvSize = float2(32.0f, 32.0f) * kInvAtlas;
        inst.color = PremultiplyPack(tint, fade);
        if (moltenRock) inst.flags = 1u;
    } else if (kind == kKindShard) {
        float pSize = p.size * scale * (0.40f + 0.60f * fade);
        if (pSize < 1.0f * displayScale) return;
        float3 base = (variant == 0u) ? float3(128.0f, 240.0f, 255.0f) : float3(255.0f, 192.0f, 92.0f);
        inst.halfSize = float2(pSize, pSize) * 0.5f;
        inst.uvMin = float2(float(variant & 1u) * 32.0f, 64.0f) * kInvAtlas;
        inst.uvSize = float2(32.0f, 32.0f) * kInvAtlas;
        inst.color = PackRGBA8(float4(base * (fade / 255.0f), (165.0f / 255.0f) * fade));
        inst.flags = 1u;
    } else if (kind == kKindSpark) {
        float spd = length(p.vel);
        float rawLenPx = (p.size * 0.75f + spd * 0.032f) * scale;
        float lifeScale = 0.35f + 0.65f * t;
        float lenPx = min(rawLenPx, 44.0f * displayScale) * lifeScale;
        if (lenPx < 1.0f * displayScale) return;
        float widPx = max(0.8f * displayScale, p.size * 0.24f * scale * (0.45f + 0.55f * t));
        float3 base;
        if (variant == 1u) {
            base = (t > 0.55f) ? float3(235.0f, 252.0f, 255.0f) : float3(92.0f, 220.0f, 255.0f);
        } else if (t > 0.68f) {
            base = float3(255.0f, 250.0f, 212.0f);
        } else if (t > 0.35f) {
            base = float3(255.0f, 196.0f, 68.0f);
        } else {
            base = float3(255.0f, 96.0f, 26.0f);
        }
        inst.halfSize = float2(lenPx, widPx) * 0.5f;
        inst.uvMin = float2(0.0f, 96.0f) * kInvAtlas;
        inst.uvSize = float2(64.0f, 32.0f) * kInvAtlas;
        inst.color = PackRGBA8(float4(base * (fade / 255.0f), (42.0f / 255.0f) * fade));
        inst.flags = 1u;
    } else if (kind == kKindEmber) {
        float pSize = p.size * scale * 2.1f * fade;
        if (pSize < 1.0f * displayScale) return;
        bool cyanEmber = (variant & 2u) != 0u;
        float3 base = cyanEmber
            ? ((t > 0.5f) ? float3(216.0f, 250.0f, 255.0f) : float3(86.0f, 214.0f, 255.0f))
            : ((t > 0.5f) ? float3(255.0f, 224.0f, 118.0f) : float3(255.0f, 114.0f, 34.0f));
        inst.halfSize = float2(pSize, pSize) * 0.5f;
        inst.uvMin = float2(96.0f, 0.0f) * kInvAtlas;
        inst.uvSize = float2(32.0f, 32.0f) * kInvAtlas;
        inst.color = PackRGBA8(float4(base * (fade / 255.0f), (56.0f / 255.0f) * fade));
        inst.flags = 1u;
    } else { // Exhaust
        float exFade = min(1.0f, p.life * 0.06f);
        float pSize = p.size * scale * exFade;
        if (pSize < 0.4f * displayScale) return;
        float normSize = p.size / max(1e-4f, p.sizeScale);
        int bucket = int(p.rotation * 1.9f) % 5;
        if (bucket < 0) bucket += 5;
        float3 col;
        if (normSize > 0.125f) {
            col = (bucket == 0) ? float3(190.0f, 246.0f, 255.0f) : float3(242.0f, 255.0f, 255.0f);
        } else {
            col = (bucket == 0) ? float3(73.0f, 173.0f, 255.0f)
                : (bucket == 1) ? float3(127.0f, 220.0f, 255.0f)
                                : float3(208.0f, 248.0f, 255.0f);
        }
        inst.halfSize = float2(pSize * 1.15f, pSize * 1.15f) * 0.5f;
        inst.uvMin = float2(0.0f, 0.0f);
        inst.uvSize = float2(0.0f, 0.0f); // solid quad
        inst.color = PremultiplyPack(col, exFade);
        inst.flags = 1u;
        toExhaust = true;
        if (normSize > 0.105f) {
            ParticleInstance glow;
            glow.screenPos = screenPos;
            glow.halfSize = float2(pSize * 2.4f, pSize * 2.4f);
            glow.uvMin = float2(96.0f, 0.0f) * kInvAtlas;
            glow.uvSize = float2(32.0f, 32.0f) * kInvAtlas;
            glow.cosRot = c;
            glow.sinRot = s;
            glow.color = PackRGBA8(float4(float3(60.0f, 175.0f, 255.0f) * (0.45f * exFade / 255.0f), (18.0f / 255.0f) * exFade));
            glow.flags = 1u;
            uint glowIdx;
            Counters.InterlockedAdd(8u, 1u, glowIdx);
            if (glowIdx < kPoolSize) ExhaustOut[glowIdx] = glow;
        }
    }

    uint outIdx;
    if (toExhaust) {
        Counters.InterlockedAdd(8u, 1u, outIdx);
        if (outIdx < kPoolSize) ExhaustOut[outIdx] = inst;
    } else {
        Counters.InterlockedAdd(12u, 1u, outIdx);
        if (outIdx < kPoolSize) FrontOut[outIdx] = inst;
    }
}
#endif

// ============================================================================
// 6. FinalizeArgsCS: builds DrawIndirect & DispatchIndirect arguments
// ============================================================================
#ifdef CS_FINALIZE_ARGS
RWByteAddressBuffer Counters          : register(u0);
RWByteAddressBuffer DrawArgs          : register(u1);
RWByteAddressBuffer DispatchBackArgs  : register(u2);
RWByteAddressBuffer DispatchFrontArgs : register(u3);

[numthreads(1, 1, 1)]
void FinalizeArgsCS() {
    uint4 c = Counters.Load4(0);
    uint backFog  = min(c.x, kPoolSize);
    uint frontFog = min(c.y, kPoolSize);
    uint exhaust  = min(c.z, kPoolSize);
    uint solid    = min(c.w, kPoolSize);

    // Clamp counters in-place so BinFogCS sees exact capped counts.
    Counters.Store4(0, uint4(backFog, frontFog, exhaust, solid));

    // D3D12_DRAW_ARGUMENTS: { VertexCountPerInstance, InstanceCount, StartVertexLocation, StartInstanceLocation }
    DrawArgs.Store4(0u,  uint4(6u, backFog,  0u, 0u));
    DrawArgs.Store4(16u, uint4(6u, frontFog, 0u, 0u));
    DrawArgs.Store4(32u, uint4(6u, exhaust,  0u, 0u));
    DrawArgs.Store4(48u, uint4(6u, solid,    0u, 0u));
    // Fullscreen fog composite: skip when the layer has no visible sprites this frame.
    DrawArgs.Store4(64u, uint4(3u, min(backFog, 1u),  0u, 0u));
    DrawArgs.Store4(80u, uint4(3u, min(frontFog, 1u), 0u, 0u));

    // D3D12_DISPATCH_ARGUMENTS: { ThreadGroupCountX, ThreadGroupCountY, ThreadGroupCountZ }
    DispatchBackArgs.Store3(0u,  uint3((backFog  + 63u) / 64u, 1u, 1u));
    DispatchFrontArgs.Store3(0u, uint3((frontFog + 63u) / 64u, 1u, 1u));
}
#endif

// ============================================================================
// 8. Graphics Shaders: Solid/Spark Indirect Draw, Combo A Fog Quad, Composites
// ============================================================================
static const float2 kQuadCorners[6] = {
    float2(-1.0f, -1.0f), float2( 1.0f, -1.0f), float2(-1.0f,  1.0f),
    float2( 1.0f, -1.0f), float2( 1.0f,  1.0f), float2(-1.0f,  1.0f)
};
static const float2 kQuadUVs[6] = {
    float2(0.0f, 0.0f), float2(1.0f, 0.0f), float2(0.0f, 1.0f),
    float2(1.0f, 0.0f), float2(1.0f, 1.0f), float2(0.0f, 1.0f)
};

#ifdef GFX_SOLID
cbuffer DrawCB : register(b0) {
    float2 invHalfTarget; // { 2.0 / width, 2.0 / height }
    float  hdrGain;       // HDR emissive RGB gain (1.0 in SDR)
    float  pad;
};
StructuredBuffer<ParticleInstance> Instances : register(t0);
Texture2D AtlasTex : register(t1);
SamplerState AtlasSamp : register(s1);

struct SolidPSIn {
    float4 pos   : SV_POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
    nointerpolation uint solidFlag : TEXCOORD1;
};

SolidPSIn SolidParticleVS(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    ParticleInstance inst = Instances[iid];
    float2 corner = kQuadCorners[vid];
    float2 off = corner * inst.halfSize;
    float2 p = inst.screenPos + float2(
        off.x * inst.cosRot - off.y * inst.sinRot,
        off.x * inst.sinRot + off.y * inst.cosRot
    );
    SolidPSIn o;
    o.pos = float4(p.x * invHalfTarget.x - 1.0f, 1.0f - p.y * invHalfTarget.y, 0.0f, 1.0f);
    o.uv = inst.uvMin + kQuadUVs[vid] * inst.uvSize;
    o.color = UnpackRGBA8(inst.color);
    if (inst.flags & 1u) o.color.rgb *= hdrGain;
    o.solidFlag = (inst.uvSize.x == 0.0f) ? 1u : 0u;
    return o;
}

float4 SolidParticlePS(SolidPSIn i) : SV_TARGET {
    if (i.solidFlag != 0u) return i.color;
    return AtlasTex.Sample(AtlasSamp, i.uv) * i.color;
}
#endif

#ifdef GFX_FOG_QUAD
cbuffer DrawCB : register(b0) {
    float2 invHalfTarget; // { 2.0 / fogW, 2.0 / fogH }
    float2 pad;
};
StructuredBuffer<FogSprite> Sprites : register(t0);
Texture2D AtlasTex : register(t1);
SamplerState AtlasSamp : register(s1);

static const float2 kFogUvMin[4] = {
    float2(64.0f / 256.0f,  64.0f / 128.0f), // Dust 0
    float2(96.0f / 256.0f,  64.0f / 128.0f), // Dust 1
    float2(128.0f / 256.0f,  0.0f / 128.0f), // SandCloud 0
    float2(192.0f / 256.0f,  0.0f / 128.0f)  // SandCloud 1
};
static const float2 kFogUvSize[4] = {
    float2(32.0f / 256.0f, 32.0f / 128.0f),
    float2(32.0f / 256.0f, 32.0f / 128.0f),
    float2(64.0f / 256.0f, 64.0f / 128.0f),
    float2(64.0f / 256.0f, 64.0f / 128.0f)
};

struct FogPSIn {
    float4 pos   : SV_POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
};

FogPSIn FogQuadVS(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    FogSprite sp = Sprites[iid];
    float2 off = kQuadCorners[vid] * sp.halfSize;
    float2 p = sp.fogPos + float2(
        off.x * sp.cosRot - off.y * sp.sinRot,
        off.x * sp.sinRot + off.y * sp.cosRot
    );
    uint spriteId = sp.meta & 3u;
    FogPSIn o;
    o.pos = float4(p.x * invHalfTarget.x - 1.0f, 1.0f - p.y * invHalfTarget.y, 0.0f, 1.0f);
    o.uv = kFogUvMin[spriteId] + kQuadUVs[vid] * kFogUvSize[spriteId];
    o.color = UnpackRGBA8(sp.color);
    return o;
}

float4 FogQuadPS(FogPSIn i) : SV_TARGET {
    return AtlasTex.Sample(AtlasSamp, i.uv) * i.color;
}
#endif

#ifdef GFX_COMPOSITE_TEX
Texture2D FogRt : register(t0);
SamplerState FogSamp : register(s0);

struct FullVSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

FullVSOut FullscreenVS(uint vid : SV_VertexID) {
    FullVSOut o;
    o.uv = float2((vid << 1u) & 2u, vid & 2u);
    o.pos = float4(o.uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    return o;
}

float4 CompositeTexPS(FullVSOut i) : SV_TARGET {
    return FogRt.Sample(FogSamp, i.uv);
}
#endif

