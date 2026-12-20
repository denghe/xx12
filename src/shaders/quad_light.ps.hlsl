Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);
Texture2D tex1 : register(t1);
SamplerState samp1 : register(s1);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float colorMult : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
};

float4 main(I i) : SV_TARGET {
    float4 c = i.color * tex0.Sample(samp0, i.uv);
    float4 l = tex1.Sample(samp1, i.uv);
    return float4(c.rgb * i.colorMult * l.rgb, c.a);
}
