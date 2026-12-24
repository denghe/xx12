cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
}

Texture2D samples : register(t0);

struct I {
    float2 corner : POSITION;
    float4 posScale : POSSCALE;
    float4 tileMap : TILEMAP;
    float mip : TILEMIP;
};

struct O {
    float4 position : SV_POSITION;
    float2 outUv : TEXCOORD0;
    nointerpolation float4 tileSizeOutSize : TEXCOORD1;
    nointerpolation float2 invTextureSize : TEXCOORD2;
    nointerpolation float2 mipInset : TEXCOORD3;
};

O main(I i) {
    O o;
    float2 tile = i.tileMap.xy;
    float2 map = i.tileMap.zw;
    float2 size = map * tile;
    float2 uv = size * i.corner;
    float2 off = -size * .5;
    o.position = float4((i.posScale.xy + uv + off) * i.posScale.zw * uCxy + float2(-1, 1), 0, 1);
    o.outUv = uv;
    o.tileSizeOutSize = float4(tile, size);
    uint w, h;
    samples.GetDimensions(w, h);
    o.invTextureSize = 1.0 / float2(w, h);
    o.mipInset = float2(i.mip, 0.5 * exp2(i.mip));
    return o;
}
