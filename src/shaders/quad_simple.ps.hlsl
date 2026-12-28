Texture2D textures[] : register(t0, space1);
SamplerState samplers[] : register(s0, space1);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float4 color : COLOR0;
    nointerpolation uint2 texAdd : TEXCOORD1;
};

float3 UnpackRGB8(uint p) {
    return float3(
        float(p & 0xFFu),
        float((p >> 8) & 0xFFu),
        float((p >> 16) & 0xFFu)) * (1.0 / 255.0);
}

float4 main(I i) : SV_TARGET {
    uint srv = i.texAdd.x & 0xFFFFFu;
    uint sampIdx = (i.texAdd.x >> 20) & 0xFFu;
    Texture2D tex = textures[NonUniformResourceIndex(srv)];
    SamplerState samp = samplers[NonUniformResourceIndex(sampIdx)];
    float4 c = i.color * tex.Sample(samp, i.uv);
    float3 addRgb = UnpackRGB8(i.texAdd.y);
    return float4(c.rgb + addRgb * c.a, c.a);
}
