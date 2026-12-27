// TerraEx only. The atlas channels and world pixel grid belong to TileAtlas.
// Moving these inputs into xx::Shader_Quad slowed ordinary sprites too (see README.md).
cbuffer RockView : register(b0) {
    float2 screenScale;
    float zoneSize;
    uint edgePixels;
    uint atlasStep;
};
Texture2D rock : register(t0);

struct RockPixel {
    float4 position : SV_POSITION;
    float2 local : TEXCOORD0;
    nointerpolation uint4 origins : TEXCOORD1; // atlas texel xy, world pixel zw
    nointerpolation float4 tint : COLOR0;
};

RockPixel vs(float2 center : POSITION, uint4 origins : ORIGINS, float4 tint : COLOR0,
             uint id : SV_VertexID) {
    RockPixel o;
    o.local = float2(id >> 1, id & 1);
    float2 p = center + (o.local - 0.5) * zoneSize;
    o.position = float4(p * screenScale + float2(-1, 1), 0, 1);
    o.origins = origins;
    o.tint = tint;
    return o;
}

float Hash21(float2 p) {
    uint2 q = uint2(max(floor(p), 0.0));
    uint h = q.x * 374761393u ^ q.y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777215.0;
}

float VNoise(float2 p) {
    float2 c = floor(p);
    float2 f = p - c;
    f = f * f * (3.0 - 2.0 * f);
    float a = Hash21(c);
    float b = Hash21(c + float2(1.0, 0.0));
    float d = Hash21(c + float2(0.0, 1.0));
    float e = Hash21(c + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
}

float4 ps(RockPixel i) : SV_TARGET {
    // G is the stepped contour, B encodes the offset to the exposed lip.
    uint2 local = uint2(clamp(floor(i.local * edgePixels), 0.0, float(edgePixels) - 1.0));
    float2 contour = rock.Load(int3(i.origins.xy + local * atlasStep, 0)).gb;
    float depth = contour.x;
    if (depth == 0.0) return 0.0;
    uint2 pixel = i.origins.zw + local;
    float3 body = float3(0.156, 0.17, 0.19);
    float grain = 0.82 + 0.18 * Hash21(pixel >> 3) + 0.18 * VNoise(pixel * 0.08);
    // Offset alternate rows and columns of the sparse square stipple.
    uint2 cell = pixel >> 2;
    uint2 spot = 1u + (cell.yx & 1u) * uint2(2u, 1u);
    if (all((pixel & 3u) == spot)) {
        float fleck = Hash21(cell + 41u);
        grain += fleck < 0.08 ? -0.24 : 0.54 + 0.42 * fleck;
    }
    float3 base = body * grain;
    if (depth < 1.0) {
        // All pixels behind one exposed lip share its chip. Vary the
        // spacing in patches, and keep the dark tips inside the bevel.
        uint packed = uint(contour.y * 255.0 + 0.5);
        float2 edge = float2(pixel) + float2(packed & 15u, packed >> 4) - 8.0;
        float wear = VNoise(edge * 0.16 + 31.0);
        float density = lerp(0.07, 0.36, smoothstep(0.24, 0.78, wear));
        float split = saturate(1.0 - Hash21(edge + 79.0) / density);
        if (split > 0.0 && depth < 0.01) return 0.0;

        float face = VNoise((pixel + 0.5) * 0.32 + 11.0);
        float facet = smoothstep(0.28, 0.72, face);
        float lip = 1.0 - depth;
        float relief = lip * (0.40 + 0.60 * lip) * (0.52 + 0.48 * facet);
        float band = floor(relief * 8.0 + 0.5) / 8.0;
        float3 bevel = lerp(body, float3(0.94, 1.0, 1.10), band);
        if (split > 0.0) {
            float cut = 0.62 * split * split;
            bevel *= lerp(0.06, 1.0, smoothstep(cut, cut + 0.18, depth));
        }
        base = lerp(bevel, base, smoothstep(0.74, 1.0, depth));
    }
    return float4(i.tint.rgb * base * i.tint.a, i.tint.a);
}
