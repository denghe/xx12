struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float2 size : TEXCOORD1;
    nointerpolation float4 border : COLOR0;
    nointerpolation float4 background : COLOR1;
    nointerpolation float4 foreground : COLOR2;
    nointerpolation float value : TEXCOORD2;
};

float4 main(I i) : SV_TARGET {
    if (i.uv.x < 2 || i.uv.x >= i.size.x - 2 || i.uv.y < 2 || i.uv.y >= i.size.y - 2) return i.border;
    return i.uv.x / i.size.x <= i.value ? i.foreground : i.background;
}
