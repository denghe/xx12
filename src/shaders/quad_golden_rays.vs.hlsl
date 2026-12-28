cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
};

struct I {
    float2 corner : POSITION;
    float4 posDiamRot : POSRAD;
    float3 flickerMult : FLICKER;
    float4 params : PARAMS;
    float4 rayColor : COLOR0;
    float4 centerColor : COLOR1;
};

struct O {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float3 flickerMult : TEXCOORD1;
    nointerpolation float4 params : TEXCOORD2;
    nointerpolation float4 rayColor : COLOR0;
    nointerpolation float4 centerColor : COLOR1;
};

O main(I i) {
    O o;
    float d = i.posDiamRot.z;
    float s, c;
    sincos(i.posDiamRot.w, s, c);
    float2 off = (i.corner - float2(0.5, 0.5)) * float2(d, d);
    float2 p = i.posDiamRot.xy + float2(
        off.x * c - off.y * s,
        off.x * s + off.y * c);

    o.position = float4(p * uCxy + float2(-1, 1), 0, 1);
    o.uv = i.corner;
    o.flickerMult = i.flickerMult;
    o.params = i.params;
    o.rayColor = i.rayColor;
    o.centerColor = i.centerColor;
    return o;
}
