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
    float4 tilingOffset : TILE;
};

struct O {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float cp : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
    nointerpolation float4 rect : TEXCOORD2;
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
    o.position = float4(p * uCxy, 0, 1);
    o.uv = (float2(i.corner.x * i.rect.z, i.rect.w - i.corner.y * i.rect.w) + i.tilingOffset.zw) * i.tilingOffset.xy / float2(i.rect.zw);
    uint w, h;
    tex0.GetDimensions(w, h);
    o.rect = float4(i.rect) / float2(w, h).xyxy;
    o.cp = i.scaleRotation.w;
    o.color = i.color;
    return o;
}
