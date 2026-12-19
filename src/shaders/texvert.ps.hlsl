Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

float4 main(I i) : SV_TARGET {
    return i.color * tex0.Sample(samp0, i.uv);
}
