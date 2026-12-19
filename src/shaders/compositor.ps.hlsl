Texture2D<float4> Scene : register(t0);
SamplerState SceneSampler : register(s0);
cbuffer OutputConfig : register(b0) {
    float paperScale;
    float hdrEnabled;
    float2 padding;
};
float4 main(float4 position : SV_POSITION, float2 uv : TEXCOORD) : SV_TARGET {
    float3 color = Scene.Sample(SceneSampler, uv).rgb;
    if (hdrEnabled > 0.5) {
        float3 low = color / 12.92;
        float3 high = pow(max((color + 0.055) / 1.055, 0.0), 2.4);
        color = lerp(low, high, step(0.04045, color)) * paperScale;
    }
    return float4(color, 1.0);
}
