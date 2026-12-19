Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
    nointerpolation uint4 numbers : TEXCOORD1;
};

float4 main(I i) : SV_TARGET {
    uint nchar = uint(i.uv.x / 9);
    uint row = nchar >> 2;
    uint col = nchar - (row << 2);
    uint n = (i.numbers[row] >> (col << 3)) & 255;
    float2 uv = float2(10 * n + i.uv.x - nchar * 9, i.uv.y) / float2(120, 13);
    return i.color * tex0.Sample(samp0, uv);
}
