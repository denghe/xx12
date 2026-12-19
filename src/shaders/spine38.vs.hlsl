cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
}

Texture2D tex0 : register(t0);

struct I {
    float4 posUv : POSITION;
    float4 color : COLOR;
};

struct O {
    float4 position : SV_POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};

O main(I i) {
    O o;
    o.position = float4(i.posUv.xy * uCxy + float2(-1, 1), 0, 1);
    uint w, h;
    tex0.GetDimensions(w, h);
    o.uv = i.posUv.zw / float2(w, h);
    o.color = i.color;
    return o;
}
