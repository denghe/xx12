Texture2D textures[] : register(t0, space1);
SamplerState samplers[] : register(s0, space1);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float colorplus : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
    nointerpolation uint2 texInfo : TEXCOORD2;
};

float4 main(I i) : SV_TARGET {
    Texture2D tex = textures[NonUniformResourceIndex(i.texInfo.x)];
    SamplerState samp = samplers[NonUniformResourceIndex(i.texInfo.y)];
    float4 c = i.color * tex.Sample(samp, i.uv);
    return float4((c.rgb + 0.00001) * i.colorplus, c.a);
}
