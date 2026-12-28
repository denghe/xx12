cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
};

struct QuadSimpleExtra {
    float2 anchor;
    float colorMult;
    uint addColor;
};

StructuredBuffer<uint2> metaBuf : register(t0, space0);
StructuredBuffer<QuadSimpleExtra> extraBuf : register(t1, space0);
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
    nointerpolation float4 color : COLOR0;
    nointerpolation uint2 texAdd : TEXCOORD1;
};

O main(I i) {
    O o;
    uint2 m = metaBuf[i.instanceId];
    uint srv = m.x & 0xFFFFFu;
    uint extraIdx = m.y & 0xFFFFFFu;
    uint anchorMode = (m.y >> 24) & 0x3u;

    float2 anchor = (anchorMode == 1u) ? float2(0.0, 0.0) : float2(0.5, 0.5);
    float colorMult = 1.0;
    uint addColor = 0u;

    if (extraIdx != 0u) {
        QuadSimpleExtra ex = extraBuf[max(extraIdx, 1u) - 1u];
        if (anchorMode == 2u) {
            anchor = ex.anchor;
        }
        colorMult = ex.colorMult;
        addColor = ex.addColor;
    }

    uint w, h;
    textures[NonUniformResourceIndex(srv)].GetDimensions(w, h);
    float2 invSize = 1.0 / float2(w, h);

    float2 wh = i.posScale.zw * float2(i.rect.zw);
    float s, c;
    sincos(i.radians, s, c);
    float2 off = (i.corner - anchor) * wh;
    float2 p = i.posScale.xy + float2(
        off.x * c - off.y * s,
        off.x * s + off.y * c);

    o.position = float4(p * uCxy + float2(-1, 1), 0, 1);
    o.uv = (float2(i.rect.xy) + i.corner * float2(i.rect.zw)) * invSize;
    o.color = float4(i.color.rgb * colorMult, i.color.a);
    o.texAdd = uint2(m.x, addColor);
    return o;
}
