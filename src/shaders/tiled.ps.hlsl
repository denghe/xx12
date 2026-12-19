Texture2D samples : register(t0);
SamplerState sampleSamp : register(s0);
Texture2D<uint2> mapData : register(t1);
SamplerState mapSamp : register(s1);

struct I {
    float4 position : SV_POSITION;
    float2 outUv : TEXCOORD0;
    nointerpolation float4 tileSizeOutSize : TEXCOORD1;
    nointerpolation float2 invTextureSize : TEXCOORD2;
};

float4 main(I i) : SV_TARGET {
    float2 tile = i.tileSizeOutSize.xy;
    float2 size = i.tileSizeOutSize.zw;
    int2 index = int2(i.outUv / tile);
    index.y = int(size.y / tile.y) - 1 - index.y;
    uint2 d = mapData.Load(int3(index, 0));
    float mul = float(d.y) / 255;
    float2 tuv = i.outUv - float2(index) * tile;
    float2 uv = float2(
        tuv.x * .999999 + d.x * tile.x,
        (tile.y - (tuv.y - tile.y * floor(tuv.y / tile.y))) * .999999
    );
    float4 c = samples.Sample(sampleSamp, uv * i.invTextureSize);
    return c * mul;
}
