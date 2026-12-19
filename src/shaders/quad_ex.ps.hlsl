Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float cp : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
    nointerpolation float4 rect : TEXCOORD2;
};

float4 main(I i) : SV_TARGET {
    float2 uv = i.rect.xy + frac(i.uv) * i.rect.zw;
    float4 c = i.color * tex0.Sample(samp0, uv);
    return float4((c.rgb + .00001) * i.cp, c.a);
}
