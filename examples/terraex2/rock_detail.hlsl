// Local rock tile detail shader for examples/terraex2/.
// Combines per-chunk terrain lighting/weathering mask (t0, 128x128 RGBA8, Nearest)
// with a shared 4x4 atlas of 128x128 pixel-art rock surface tiles (t1, stride 131 with 1px extrude + 1px pad).

cbuffer RockDetailCB : register(b0) {
    float4 rect;       // xy = screen top-left px, zw = screen width/height px
    float2 invWin;     // 2.0 / winW, 2.0 / winH
    float tilePx;      // screen pixels per single cell
    float detailFade;  // 0..1 smooth fade-in based on tilePx (no far-zoom aliasing)
    uint2 cellBase;    // low bits of chunk world cell origin (precision-safe at 1e9 coords)
    uint chunkSize;    // 128
    uint atlasStride;  // 131 = 128 + 2*1 + 1
};

Texture2D<float4> chunkTex : register(t0);
Texture2D<float4> detailAtlas : register(t1);

struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VSOut RockDetailVS(uint vid : SV_VertexID) {
    float2 corner = float2(vid & 1u, (vid >> 1u) & 1u);
    float2 screenPx = rect.xy + corner * rect.zw;
    VSOut o;
    o.pos = float4(screenPx.x * invWin.x - 1.0, 1.0 - screenPx.y * invWin.y, 0.0, 1.0);
    o.uv = corner;
    return o;
}

uint Hash2D(uint x, uint y) {
    uint h = x * 0x9E3779B9u ^ y * 0x85EBCA6Bu;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

float4 RockDetailPS(VSOut i) : SV_TARGET {
    float2 chunkF = clamp(i.uv, 0.0, 0.999999) * float(chunkSize);
    uint2 localCell = min(uint2(chunkF), uint2(chunkSize - 1u, chunkSize - 1u));
    float4 base = chunkTex.Load(int3(localCell, 0));
    if (base.a <= 0.001) discard;

    if (detailFade <= 0.001) {
        return base;
    }

    // World-cell hash stays exact at arbitrary 10^9 map positions using low integer bits.
    uint wx = cellBase.x + localCell.x;
    uint wy = cellBase.y + localCell.y;
    uint h = Hash2D(wx, wy);
    // Partition 16 variants by (wx&1, wy&1) so no adjacent (or diagonal) tiles can ever repeat/mirror.
    uint quadGroup = ((wx & 1u) | ((wy & 1u) << 1u)) << 2u;
    uint variant = quadGroup | (h & 3u);
    uint xform = (h >> 4) & 7u;      // 8 dihedral symmetries (4 rotations x flip)

    // Exact texel coordinate inside the 128x128 tile (Nearest sampling via Load).
    float2 f = frac(chunkF);
    int2 t = clamp(int2(f * 128.0), int2(0, 0), int2(127, 127));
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

    // det.rgb is centered around 0.72 (~neutral = 184/255) to allow darker cracks and brighter ridges.
    float3 modRgb = det.rgb / 0.72;
    // Gentle per-tile variation so neighboring rock tiles merge organically without a checkerboard.
    float tileTone = 0.98 + float((h >> 8) & 15u) * (0.04 / 15.0);
    modRgb *= tileTone;

    float3 rgb = base.rgb * lerp(float3(1.0, 1.0, 1.0), modRgb, detailFade);

    // Subtle mineral specular glint stored in det.a (stronger on brighter lit rims).
    float lum = dot(base.rgb, float3(0.299, 0.587, 0.114));
    float glint = max(0.0, det.a - 0.5) * 2.0 * detailFade * smoothstep(0.18, 0.75, lum);
    rgb += float3(0.16, 0.20, 0.26) * glint;

    return float4(min(rgb, base.a.xxx), base.a);
}
