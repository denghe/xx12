cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
};

struct TexInfo {
    uint srv;
    uint samp;
};
StructuredBuffer<TexInfo> texIndices : register(t0, space0);
Texture2D textures[] : register(t0, space1);

struct I {
    float2 corner : POSITION;
    float4 posAnchor : POSANCHOR;
    float4 scaleRotation : SCALE;
    float4 color : COLOR0;
    float4 addColor : COLOR1;
    uint4 rect : RECT;
    uint instanceId : SV_InstanceID;
};

struct O {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float colorMult : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
    nointerpolation float4 addColor : COLOR1;
    nointerpolation uint2 texInfo : TEXCOORD2;
};

O main(I i) {
    O o;
    float2 wh = float2(i.scaleRotation.xy) * float2(i.rect.zw);
    float s, c;
    sincos(i.scaleRotation.z, s, c);
    float2 off = (i.corner - i.posAnchor.zw) * wh;
    float2 p = i.posAnchor.xy + float2(
        off.x * c - off.y * s,
        off.x * s + off.y * c);
    o.position = float4(p * uCxy + float2(-1, 1), 0, 1);
    o.color = i.color;
    o.addColor = i.addColor;
    o.colorMult = i.scaleRotation.w;
    TexInfo ti = texIndices[i.instanceId];
    o.texInfo = uint2(ti.srv, ti.samp);
    uint w, h;
    textures[NonUniformResourceIndex(ti.srv)].GetDimensions(w, h);
    o.uv = float2(i.rect.x + i.corner.x * i.rect.z, i.rect.y + i.corner.y * i.rect.w) / float2(w, h);
    return o;
}
