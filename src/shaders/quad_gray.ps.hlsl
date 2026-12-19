Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float cp : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
};

float4 main(I i) : SV_TARGET {
    float4 c = i.color * tex0.Sample(samp0, i.uv);
    float gray = dot(float3(.299, .587, .114), c.rgb);
    return float4(gray.xxx * i.cp, c.a);
}
