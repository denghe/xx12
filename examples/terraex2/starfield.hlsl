// Local mesh-based starfield shader for examples/terraex2/.
// One instanced quad per star; fragment shader reconstructs the exact bilinear
// footprint of the original baked point/cross/halo texels, so no fullscreen
// near/far star pass is needed. Parallax and tiling match the old sky layers.

cbuffer StarCB : register(b0) {
    float2 invWin;       // 2.0 / winW, 2.0 / winH
    float2 offset;       // wrapped tile offset (skyOffFar / skyOffNear)
    float  tilePx;       // screen pixels per 1024-texel tile
    float  texelPx;      // screen pixels per texel
    float  invStarCount; // 1.0 / starCount (integer-division-free instance mapping)
    float  invCols;      // 1.0 / cols
    int2   tileMin;      // first visible tile coordinate (x, y)
    uint   cols;         // visible tile columns
    uint   starCount;    // stars in the instance buffer
};

struct StarInstance {
    float4 posKind;    // xy = texel center coordinate [0..1024), z = kind (0 far / 1 medium / 2 hero), w = param
    float4 color;      // rgb = star color (normalized), a unused
};

StructuredBuffer<StarInstance> Stars : register(t0);

struct VSOut {
    float4 pos       : SV_POSITION;
    float2 local     : TEXCOORD0;  // texel offset from star center
    float4 color     : COLOR0;
    nointerpolation float2 kindParam : TEXCOORD1;
};

VSOut StarfieldVS(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    uint tileIdx = uint(floor(float(iid) * invStarCount + 2e-5));
    uint starIdx = iid - tileIdx * starCount;
    uint tyRel = uint(floor(float(tileIdx) * invCols + 2e-5));
    uint txRel = tileIdx - tyRel * cols;
    int tx = tileMin.x + int(txRel);
    int ty = tileMin.y + int(tyRel);

    StarInstance s = Stars[starIdx];
    float kind = s.posKind.z;
    float param = s.posKind.w;
    float halfTexels = (kind < 0.5) ? 1.0 : (kind < 1.5) ? 2.0 : round(param) + 1.0;

    float2 centerPx = s.posKind.xy * texelPx + (float2(float(tx), float(ty)) - offset) * tilePx;
    float2 corner = float2(vid & 1u, (vid >> 1u) & 1u) * 2.0 - 1.0;
    float2 local = corner * halfTexels;
    float2 screenPx = centerPx + local * texelPx;

    VSOut o;
    o.pos = float4(screenPx.x * invWin.x - 1.0, 1.0 - screenPx.y * invWin.y, 0.0, 1.0);
    o.local = local;
    o.color = s.color;
    o.kindParam = float2(kind, param);
    return o;
}

float StarSplat(float2 l, float2 p) {
    float2 d = abs(l - p);
    return max(0.0, 1.0 - d.x) * max(0.0, 1.0 - d.y);
}

float4 StarfieldPS(VSOut i) : SV_TARGET {
    float kind = i.kindParam.x;
    float param = i.kindParam.y;
    float2 l = i.local;

    if (kind < 0.5) {
        // Far micro-star: single additive texel point.
        float w = StarSplat(l, float2(0.0, 0.0));
        return float4(i.color.rgb * w, 0.0);
    }

    if (kind < 1.5) {
        // Near medium star: center texel + four 0.26-intensity neighbours.
        float intensity = param;
        float a = StarSplat(l, float2(0.0, 0.0));
        a += (StarSplat(l, float2(1.0, 0.0)) + StarSplat(l, float2(-1.0, 0.0)) +
              StarSplat(l, float2(0.0, 1.0)) + StarSplat(l, float2(0.0, -1.0))) * 0.26;
        a *= intensity;
        return float4(i.color.rgb * a, a);
    }

    // Near hero star: white core + 5x5 coloured halo + 4-point diffraction arms.
    float armLen = round(param);
    float a = StarSplat(l, float2(0.0, 0.0));
    float3 rgb = float3(a, a, a);
    [unroll] for (int dy = -2; dy <= 2; ++dy) {
        [unroll] for (int dx = -2; dx <= 2; ++dx) {
            if (dx == 0 && dy == 0) continue;
            float dist = sqrt(float(dx * dx + dy * dy));
            float glow = max(0.0, 1.0 - dist / 2.6);
            glow = glow * glow * 0.42;
            if (glow > 0.0) {
                float w = StarSplat(l, float2(float(dx), float(dy))) * glow;
                rgb += i.color.rgb * w;
                a += w;
            }
        }
    }
    for (int s = 1; s <= 6; ++s) {
        if (float(s) > armLen) break;
        float falloff = pow(1.0 - float(s) / (armLen + 1.0), 1.8) * 0.65;
        float w = StarSplat(l, float2(float(s), 0.0)) + StarSplat(l, float2(-float(s), 0.0)) +
                  StarSplat(l, float2(0.0, float(s))) + StarSplat(l, float2(0.0, -float(s)));
        w *= falloff;
        rgb += i.color.rgb * w;
        a += w;
    }
    return float4(rgb, a);
}
