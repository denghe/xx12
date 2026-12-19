cbuffer View : register(b0) {
    float2 uCxy;
    float2 _pad;
}

struct I {
    float2 corner : POSITION;
    float4 posSize : POSSIZE;
    float4 border : BORDER;
    float4 background : BACKGROUND;
    float4 foreground : FOREGROUND;
    float value : VALUE;
};

struct O {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float2 size : TEXCOORD1;
    nointerpolation float4 border : COLOR0;
    nointerpolation float4 background : COLOR1;
    nointerpolation float4 foreground : COLOR2;
    nointerpolation float value : TEXCOORD2;
};

O main(I i) {
    O o;
    o.position = float4((i.posSize.xy + i.posSize.zw * i.corner) * uCxy + float2(-1, 1), 0, 1);
    o.uv = i.posSize.zw * i.corner;
    o.size = i.posSize.zw;
    o.border = i.border;
    o.background = i.background;
    o.foreground = i.foreground;
    o.value = i.value;
    return o;
}
