cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
};

struct QuadExtra {
    float2 anchor;
    float colorMult;
    uint addColor;
    uint4 param;
};

StructuredBuffer<uint2> metaBuf : register(t0, space0);
StructuredBuffer<QuadExtra> extraBuf : register(t1, space0);
Texture2D textures[] : register(t0, space1);

struct I {
    float2 corner : POSITION;
    float4 posScale : POSSCALE;
    uint4 rect : RECT;
    float4 color : COLOR0;
    float radians : ROT;
    uint instanceId : SV_InstanceID;
};

struct O {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float colorMult : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
    nointerpolation uint addColor : TEXCOORD2;
    nointerpolation uint2 texInfo : TEXCOORD3;
    nointerpolation uint2 modeExtra : TEXCOORD4;
    nointerpolation uint2 packedRect : TEXCOORD5;
    float2 local : TEXCOORD6;
    nointerpolation float4 exParam : TEXCOORD7;
    nointerpolation float2 exExtra : TEXCOORD8;
};

O main(I i) {
    O o;
    uint2 m = metaBuf[i.instanceId];
    uint srv = m.x & 0xFFFFFu;
    uint samp = (m.x >> 20) & 0xFFu;
    uint mode = (m.x >> 28) & 0xFu;
    uint extraIdx = m.y & 0xFFFFFFu;
    uint anchorMode = (m.y >> 24) & 0x3u;

    float2 anchor = (anchorMode == 1u) ? float2(0.0, 0.0) : float2(0.5, 0.5);
    float colorMult = 1.0;
    uint addColor = 0u;
    float2 uv;
    float4 exParam = 0.0;
    float2 exExtra = 0.0;

    float2 invSize = 0.0;
    if (mode < 4u || mode == 9u) {
        uint w, h;
        textures[NonUniformResourceIndex(srv)].GetDimensions(w, h);
        invSize = 1.0 / float2(w, h);
    }

    if (extraIdx != 0u) {
        QuadExtra ex = extraBuf[max(extraIdx, 1u) - 1u];
        if (anchorMode == 2u) {
            anchor = ex.anchor;
        }
        colorMult = ex.colorMult;
        addColor = ex.addColor;
        exParam = float4(asfloat(ex.param.x), asfloat(ex.param.y), asfloat(ex.param.z), asfloat(ex.param.w));
        exExtra = ex.anchor;
        if (mode == 3u) {
            float2 tiling = asfloat(ex.param.xy);
            float2 offset = asfloat(ex.param.zw);
            uv = i.corner * tiling + offset;
        } else if (mode >= 4u && mode != 9u) {
            uv = i.corner;
        } else {
            uv = (float2(i.rect.xy) + i.corner * float2(i.rect.zw)) * invSize;
        }
    } else {
        uv = (mode >= 4u && mode != 9u) ? i.corner : (float2(i.rect.xy) + i.corner * float2(i.rect.zw)) * invSize;
    }

    float2 wh = i.posScale.zw * float2(i.rect.zw);
    float s, c;
    sincos(i.radians, s, c);
    float2 off = (i.corner - anchor) * wh;
    float2 p = i.posScale.xy + float2(
        off.x * c - off.y * s,
        off.x * s + off.y * c);

    o.position = float4(p * uCxy + float2(-1, 1), 0, 1);
    o.uv = uv;
    o.colorMult = colorMult;
    o.color = i.color;
    o.addColor = addColor;
    o.texInfo = uint2(srv, samp);
    o.modeExtra = uint2(mode, extraIdx);
    o.packedRect = uint2(i.rect.x | (i.rect.y << 16), i.rect.z | (i.rect.w << 16));
    o.local = i.corner;
    o.exParam = exParam;
    o.exExtra = exExtra;
    return o;
}
