// Radial ring distortion pass. uResolution = surface size in pixels; uPosition is in
// normalized 0..1 screen space; uAmount / uSpread / uWidth shape the expanding ring.
// Samples the source at uv displaced radially around uPosition inside the ring.
// When idle (amount, spread or width is zero) the pass is a straight copy.
cbuffer Params : register(b1) {
    float2 uResolution;
    float2 uPosition;
    float uAmount;
    float uSpread;
    float uWidth;
    float _pad;
};

Texture2D gm_BaseTexture : register(t0);
SamplerState gm_BaseSampler : register(s0);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float4 main(I i) : SV_TARGET {
    float2 uv = i.uv;
    // While idle (amount/spread/width at zero) or at the end of a pulse (width == 0),
    // Skip normalize()/smoothstep() then so the pass is a straight copy.
    if (uAmount <= 0.0 || uSpread <= 0.0 || uWidth <= 0.0) {
        return gm_BaseTexture.Sample(gm_BaseSampler, uv);
    }
    float2 pos = uPosition;
    float aspect = uResolution.x / uResolution.y;
    uv.x *= aspect;
    pos.x *= aspect;
    float dist = length(uv - pos);
    float outer_map = 1.0 - smoothstep(uSpread - uWidth, uSpread, dist);
    float inner_map = smoothstep(uSpread - uWidth * 2.0, uSpread - uWidth, dist);
    float map = outer_map * inner_map;
    float2 dir = uv - pos;
    float len = length(dir);
    float2 displacement = (len > 1e-6 ? dir / len : float2(0.0, 0.0)) * uAmount * map;
    return gm_BaseTexture.Sample(gm_BaseSampler, i.uv - displacement);
}
