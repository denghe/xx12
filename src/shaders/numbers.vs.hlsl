cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
}

struct I {
    float2 corner : POSITION;
    float4 posScale : POSSCALE;
    float4 color : COLOR;
    uint4 numbers : NUMBERS;
};

struct O {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
    nointerpolation uint4 numbers : TEXCOORD1;
};

O main(I i) {
    O o;
    float len = float(i.numbers.w >> 24);
    float2 sz = float2(9 * len, 13);
    o.position = float4((i.posScale.xy + sz * i.corner * i.posScale.zw) * uCxy + float2(-1, 1), 0, 1);
    o.color = i.color;
    o.uv = float2(9 * len * i.corner.x, 13 * i.corner.y);
    o.numbers = i.numbers;
    return o;
}
