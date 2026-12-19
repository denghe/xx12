cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
}

struct I {
    float2 pos : POSITION;
    float4 color : COLOR;
};

struct O {
    float4 position : SV_POSITION;
    float4 color : COLOR0;
};

O main(I i) {
    O o;
    o.position = float4(i.pos * uCxy + float2(-1, 1), 0, 1);
    o.color = i.color;
    return o;
}
