cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
}

Texture2D tex0 : register(t0);

struct I {
    float2 corner : POSITION;
    float4 posAnchor : POSANCHOR;
    float4 scaleRotation : SCALE;
    float4 color : COLOR;
    uint4 rect : RECT;
};

struct O {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float colorMult : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
};

O main(I i) {
    O o;
    float2 wh = i.scaleRotation.xy * float2(i.rect.zw);
    float s, c;
    sincos(i.scaleRotation.z, s, c);
    float2 d = (i.corner - i.posAnchor.zw) * wh;
    float2 p = i.posAnchor.xy + float2(
        d.x * c - d.y * s,
        d.x * s + d.y * c);
    o.position = float4(p * uCxy + float2(-1, 1), 0, 1);
    uint w, h;
    tex0.GetDimensions(w, h);
    o.uv = float2(i.rect.x + i.corner.x * i.rect.z, i.rect.y + i.corner.y * i.rect.w) / float2(w, h);
    o.color = i.color;
    o.colorMult = i.scaleRotation.w;
    return o;
}
