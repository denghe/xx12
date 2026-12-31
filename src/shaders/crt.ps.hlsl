cbuffer Crt : register(b1) {
    float2 uResolution;
    float2 _pad;
};

Texture2D gm_BaseTexture : register(t0);
SamplerState gm_BaseSampler : register(s0);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float4 main(I i) : SV_TARGET {
    float2 uv = i.uv;
    float4 color = gm_BaseTexture.Sample(gm_BaseSampler, uv);
    uv = uv * 2.0 - 1.0;
    float row = uv.y * uResolution.y;
    color.g *= sin(row) * 0.2 + 1.0;
    float rb = cos(row) * 0.2 + 1.0;
    color.r *= rb;
    color.b *= rb;
    return color;
}
