Texture2D atlas : register(t0);
SamplerState atlasSampler : register(s0);
Texture2D<uint> mapData : register(t1);

struct I {
    float4 position : SV_POSITION;
    float2 outUv : TEXCOORD0;
    nointerpolation float4 tileSizeOutSize : TEXCOORD1;
    nointerpolation float2 invTextureSize : TEXCOORD2;
    nointerpolation float2 mipInset : TEXCOORD3;
};

float4 main(I i) : SV_TARGET {
    float2 tile = i.tileSizeOutSize.xy;
    uint2 cell = uint2(i.outUv / tile);
    uint id = mapData.Load(int3(cell, 0));
    uint w, h;
    atlas.GetDimensions(w, h);
    uint2 grid = uint2(w, h) / max(uint2(tile), 1u);
    if (id >= grid.x * grid.y) return 0;
    uint2 origin = uint2(id % grid.x, id / grid.x);
    // Keep linear filtering inside this tile, including at chunk seams.
    float2 local = clamp(i.outUv - cell * tile, i.mipInset.y, tile - i.mipInset.y);
    return atlas.SampleLevel(atlasSampler, (origin * tile + local) * i.invTextureSize, i.mipInset.x);
}
