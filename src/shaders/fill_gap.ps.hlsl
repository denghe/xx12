// Full-target texture pass: clamps UV sampling around uGap with a one-pixel inset,
// repeating edge texels so a shaken frame still covers the whole surface.
// uResolution = surface size in pixels; uGap = (shakeX / width, shakeY / height).
cbuffer Params : register(b1) {
    float2 uResolution;
    float2 uGap;
};

Texture2D gm_BaseTexture : register(t0);
SamplerState gm_BaseSampler : register(s0);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float4 main(I i) : SV_TARGET {
    float2 uv = i.uv;
    float2 pixel = 1.0 / uResolution;
    if (uGap.x < 0.0) uv.x = clamp(uv.x, abs(uGap.x) + pixel.x, 1.0);
    else uv.x = clamp(uv.x, 0.0, 1.0 - uGap.x - pixel.x * sign(uGap.x));
    if (uGap.y < 0.0) uv.y = clamp(uv.y, abs(uGap.y) + pixel.y, 1.0);
    else uv.y = clamp(uv.y, 0.0, 1.0 - uGap.y - pixel.y * sign(uGap.y));
    return gm_BaseTexture.Sample(gm_BaseSampler, uv);
}
