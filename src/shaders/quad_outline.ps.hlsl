Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float cp : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
    nointerpolation float4 outlineColor : COLOR1;
    nointerpolation float2 thickness : TEXCOORD2;
};

float4 main(I i) : SV_TARGET {
    float2 t = i.thickness;
    float a = 0;
    a += i.color.a * tex0.Sample(samp0, i.uv + float2(-t.x, t.y)).a;
    a += i.color.a * tex0.Sample(samp0, i.uv + float2(t.x, t.y)).a;
    a += i.color.a * tex0.Sample(samp0, i.uv + float2(t.x, -t.y)).a;
    a += i.color.a * tex0.Sample(samp0, i.uv + float2(-t.x, -t.y)).a;
    float4 c = i.color * tex0.Sample(samp0, i.uv);
    c = float4(saturate((c.rgb + 0.00001) * i.cp), saturate(c.a));
    a = saturate(a) - c.a;
    return a > 0.5 ? i.outlineColor : c;
}
