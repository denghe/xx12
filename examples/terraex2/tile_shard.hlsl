// Local GPU-instanced polygon fracture shard shader for examples/terraex2/.
// Renders exact area-conserving convex Voronoi fracture plans pre-uploaded to GPU memory.
// At age == 0, every shard locks tightly inside the exact [0, 1]^2 unit tile (sum(area) == 1.0).
// Analytic exponential drag animates each piece smoothly outward with zero per-shard CPU updates.
// Samples the exact same 128x128 Nearest rockDetailAtlas variant/orientation as rock_detail.hlsl.

cbuffer TileShardCB : register(b0) {
    float2 invWin;         // 2.0 / winW, 2.0 / winH
    uint atlasStride;      // 131 = 128 + 2*1 + 1
    float shardWidthTile;  // approx shard width in unit-tile space: 1.0 / sqrt(shardCount)
    float frontRatio;      // 0.0..1.0 fraction of shards drawn in front of ship
    uint passIsFront;      // 0 = behind ship, 1 = occluding ship
    float linearDrag;      // linear flight damping coefficient (1/s), 0 = no damping
    float angularDrag;     // rotational damping coefficient (1/s), 0 = no damping
};

struct ShardMeta {
    float2 centerPos;  // exact area-weighted centroid inside intact tile [0..1]^2
    float2 impulseDir; // outward unit vector from the plan's impact focus
    float  radialDist; // distance from impact focus (tile units)
    float  rotSeed;    // deterministic spin factor (-1..1)
    float  shade;      // subtle directional tone shift (0.86..1.05)
    float  lifeMul;    // staggered organic fade multiplier (0.76..1.12)
};

Texture2D<float4> detailAtlas : register(t0);
StructuredBuffer<ShardMeta> shardMetas : register(t1);

struct VSIn {
    // Slot 0: static pre-uploaded fracture plan geometry
    float2 localOff  : POSITION;   // offset from shard centroid in unit-tile space
    float2 localUv   : TEXCOORD0;  // original UV [0..1]^2 inside intact tile
    float2 edgeInfo  : TEXCOORD1;  // x = distToEdge (tile units), y = isCrackEdge (0..1)
    uint   shardIdx  : TEXCOORD2;  // index into shardMetas

    // Slot 1: per-tile instance data (1 instance = 1 shattered tile!)
    float2 tilePos   : TEXCOORD3;  // screen px of intact tile's top-left corner
    float2 impactDir : TEXCOORD4;  // normalized drill push direction
    float4 params    : TEXCOORD5;  // x = tilePx, y = ageTicks, z = invMaxLife, w = burstScale
    float4 color     : COLOR0;     // rgb = exact base tile color, a = heat (seam glow)
    uint2  cell      : TEXCOORD6;  // broken tile world coord for Hash2D grain/orientation
    float2 extra     : TEXCOORD7;  // x = seedPhase, y = shard opacity (0..1)
};

struct VSOut {
    float4 pos     : SV_POSITION;
    float2 localUv : TEXCOORD0;
    float4 color   : COLOR0;       // rgb = base color * shade, a = opacity
    float4 fx      : TEXCOORD1;    // x = distToEdge, y = isCrackEdge, z = heat, w = dissolve
    nointerpolation uint2 cell : TEXCOORD2;
};

uint Hash2D(uint x, uint y) {
    uint h = x * 0x9E3779B9u ^ y * 0x85EBCA6Bu;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

VSOut TileShardVS(VSIn v) {
    VSOut o;

    // Deterministic uniform [0, 1) layer value per shard (identical for all vertices of one shard).
    uint lh = Hash2D(v.shardIdx ^ (v.cell.x * 0x9E3779B9u), v.cell.y * 0x85EBCA6Bu);
    float shardLayer = float(lh & 0xFFFFu) * (1.0 / 65536.0);
    bool isFrontShard = (shardLayer < frontRatio);
    if ((passIsFront != 0u) != isFrontShard) {
        o.pos = float4(2.0, 2.0, 0.0, 1.0);
        o.localUv = v.localUv;
        o.color = float4(0.0, 0.0, 0.0, 0.0);
        o.fx = float4(0.0, 0.0, 0.0, 0.0);
        o.cell = v.cell;
        return o;
    }

    ShardMeta m = shardMetas[v.shardIdx];

    float tilePx = v.params.x;
    float ageTicks = v.params.y;
    float invMaxLife = v.params.z;
    float burstScale = v.params.w;

    float ageNorm = ageTicks * invMaxLife;
    float pAge = saturate(ageNorm / max(0.25, m.lifeMul));

    // Cull expired shards to degenerate clipped vertex.
    if (pAge >= 1.0 || tilePx < 1.0) {
        o.pos = float4(2.0, 2.0, 0.0, 1.0);
        o.localUv = v.localUv;
        o.color = float4(0.0, 0.0, 0.0, 0.0);
        o.fx = float4(0.0, 0.0, 0.0, 0.0);
        o.cell = v.cell;
        return o;
    }

    // Fade gently in second half; eroded pixel dissolve in final 42%.
    float alpha = saturate(v.extra.y);
    if (pAge > 0.50) {
        float ft = (pAge - 0.50) * 2.0;
        alpha *= 1.0 - ft * ft * (3.0 - 2.0 * ft);
    }
    float dissolve = (pAge > 0.58) ? saturate((pAge - 0.58) / 0.42) : 0.0;
    // Shrink strictly <= 1.0 only near final dissolve so shard mass NEVER exceeds 1 tile.
    float shrink = (pAge > 0.68) ? (1.0 - 0.22 * ((pAge - 0.68) / 0.32)) : 1.0;

    // Deterministic per-tile + per-shard variation without extra CPU state.
    float rnd = frac(sin((m.centerPos.x * 127.1 + m.centerPos.y * 311.7 + v.extra.x * 74.7)) * 43758.5453);
    float rnd2 = frac(sin((m.centerPos.x * 269.5 + m.centerPos.y * 183.3 + v.extra.x * 39.1)) * 43758.5453);

    // Analytic exponential drag; defaults match 120 Hz damping (d=0.974 linear, d=0.986 angular).
    float tSec = max(0.0, ageTicks) * (1.0 / 120.0);
    float kLin = max(0.0, linearDrag);
    float kRot = max(0.0, angularDrag);
    float posDrag = (kLin > 1e-5) ? ((1.0 - exp(-kLin * tSec)) / kLin) : tSec;
    float rotDrag = (kRot > 1e-5) ? ((1.0 - exp(-kRot * tSec)) / kRot) : tSec;

    // Initial velocity in tile units / sec; locked at tSec = 0 so intact tile cracks open cleanly.
    float burstMag = (1.6 + 2.4 * rnd + m.radialDist * 1.1) * burstScale;
    float2 jitter = float2(rnd - 0.5, rnd2 - 0.5) * (0.9 * burstScale);
    float2 v0 = m.impulseDir * burstMag - v.impactDir * ((0.35 + 0.75 * rnd2) * burstScale) + jitter;
    float w0 = m.rotSeed * (2.6 + 3.8 * burstScale);

    float2 worldTileOffset = m.centerPos + v0 * posDrag;
    float rot = w0 * rotDrag;
    float cs = cos(rot);
    float sn = sin(rot);
    float2 lo = v.localOff * shrink;
    float2 rotOff = float2(lo.x * cs - lo.y * sn, lo.x * sn + lo.y * cs);

    float2 screenPos = v.tilePos + (worldTileOffset + rotOff) * tilePx;
    o.pos = float4(screenPos.x * invWin.x - 1.0, 1.0 - screenPos.y * invWin.y, 0.0, 1.0);
    o.localUv = v.localUv;
    o.color = float4(min(v.color.rgb * m.shade, 1.0), alpha);
    o.fx = float4(v.edgeInfo.x, v.edgeInfo.y, v.color.a, dissolve);
    o.cell = v.cell;
    return o;
}

float4 TileShardPS(VSOut i) : SV_TARGET {
    float alpha = i.color.a;
    if (alpha <= 0.004) discard;

    float distEdge = i.fx.x;
    float pxWidth = max(fwidth(distEdge), 0.00035);

    // Exact same parity-partitioned variant + 8-way dihedral transform as rock_detail.hlsl.
    uint h = Hash2D(i.cell.x, i.cell.y);
    uint quadGroup = ((i.cell.x & 1u) | ((i.cell.y & 1u) << 1u)) << 2u;
    uint variant = quadGroup | (h & 3u);
    uint xform = (h >> 4) & 7u;

    int2 t = clamp(int2(clamp(i.localUv, 0.0, 0.999999) * 128.0), int2(0, 0), int2(127, 127));
    if (xform & 4u) t.x = 127 - t.x;
    uint rot = xform & 3u;
    if (rot == 1u) {
        t = int2(127 - t.y, t.x);
    } else if (rot == 2u) {
        t = int2(127 - t.x, 127 - t.y);
    } else if (rot == 3u) {
        t = int2(t.y, 127 - t.x);
    }

    uint col = variant & 3u;
    uint row = variant >> 2u;
    int2 atlasPx = int2(col * atlasStride + 1u + uint(t.x), row * atlasStride + 1u + uint(t.y));
    float4 det = detailAtlas.Load(int3(atlasPx, 0));

    float3 modRgb = det.rgb / 0.72;
    float tileTone = 0.98 + float((h >> 8) & 15u) * (0.04 / 15.0);
    modRgb *= tileTone;

    float3 rgb = i.color.rgb * modRgb;

    // Subtle crystalline mineral fleck glint from detailAtlas.a (matching rock_detail.hlsl).
    float lum = dot(i.color.rgb, float3(0.299, 0.587, 0.114));
    float glint = max(0.0, det.a - 0.5) * 2.0 * smoothstep(0.18, 0.75, lum);
    rgb = min(rgb + float3(0.16, 0.20, 0.26) * glint, 1.0);

    // Crisp hairline fracture groove so both 10-piece slabs and 500-piece micro-shards stay textured.
    float isCrack = i.fx.y;
    float heat = i.fx.z;
    float dissolve = i.fx.w;

    // Scale fracture groove thickness & darkness by projected shard pixel size so:
    // - 10-piece slabs show crisp interlocking cracks
    // - 500-piece micro-shards keep vibrant exact tile color instead of turning dark soot
    float tilePxApprox = 1.0 / max(0.0005, length(float2(ddx(i.localUv.x), ddy(i.localUv.x))));
    float shardPx = shardWidthTile * tilePxApprox;
    float grooveVis = smoothstep(1.3, 5.5, shardPx);

    float edgePx = distEdge / pxWidth;
    float darkHalfW = lerp(0.35, 1.05, isCrack) * lerp(0.45, 1.0, grooveVis);
    float darkBand = 1.0 - smoothstep(darkHalfW * 0.45, darkHalfW * 1.15, edgePx);
    float lipBand = isCrack * (1.0 - smoothstep(darkHalfW * 0.95, darkHalfW * 2.4, edgePx)) * (1.0 - darkBand);

    float3 grooveCol = float3(0.028, 0.038, 0.062);
    rgb = lerp(rgb, grooveCol, darkBand * lerp(0.18, 0.85, grooveVis));
    rgb = min(rgb + float3(0.18, 0.23, 0.31) * lipBand * lerp(0.20, 0.62, grooveVis), 1.0);

    // Brief amber-gold crackling seam glow right as polygons split apart.
    if (heat > 0.01 && isCrack > 0.05) {
        float haloBand = 1.0 - smoothstep(0.4, 2.8, edgePx);
        float coreBand = 1.0 - smoothstep(0.0, 1.15, edgePx);
        float seamPower = heat * isCrack * lerp(0.32, 1.0, grooveVis);
        float3 arcColor = float3(0.95, 0.48, 0.14) * haloBand * 0.75 + float3(1.0, 0.90, 0.62) * coreBand * 0.95;
        rgb = min(rgb + arcColor * seamPower, 1.0);
    }

    // Eroded dusty pixel dissolve during the final 42% of lifetime (fine 1x1 rock texels).
    if (dissolve > 0.01) {
        float n = float(Hash2D(uint(t.x) + i.cell.x * 13u, uint(t.y) + i.cell.y * 29u) & 255u) / 255.0;
        float edgeBias = smoothstep(0.0, 0.20, distEdge);
        float mask = smoothstep(dissolve * 1.08 - 0.14, dissolve * 1.08 + 0.06, n * 0.74 + edgeBias * 0.30);
        alpha *= mask;
        if (alpha <= 0.004) discard;
        rgb = lerp(rgb, float3(0.32, 0.38, 0.48), dissolve * 0.45);
    }

    return float4(rgb * alpha, alpha);
}
