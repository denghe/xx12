cbuffer Params : register(b0) {
    float sx, sy, ox, oy;
    uint maskSrv;
    uint flags;
    uint pad0, pad1;
};

Texture2D textures[] : register(t0, space1);
SamplerState samplers[] : register(s0, space1);

struct SceneInput {
    float2 corner : POSITION;
    float2 p00 : QTOPLEFT;
    float2 p10 : QTOPRIGHT;
    float2 p01 : QBOTLEFT;
    uint2 texInfo : TEXINFO;
    float4 mult : MULT;
    float4 add : ADD;
};

struct SceneOutput {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation uint2 texInfo : TEXCOORD1;
    nointerpolation float4 mult : TEXCOORD2;
    nointerpolation float4 add : TEXCOORD3;
};

SceneOutput SceneVS(SceneInput i) {
    SceneOutput o;
    float2 p = i.p00 + i.corner.x * (i.p10 - i.p00) + i.corner.y * (i.p01 - i.p00);
    o.pos = float4(p.x * sx + ox, p.y * sy + oy, 0.0, 1.0);
    o.uv = i.corner;
    o.texInfo = i.texInfo;
    o.mult = i.mult;
    o.add = i.add;
    return o;
}

float4 ScenePS(SceneOutput i) : SV_TARGET {
    if ((flags & 2u) != 0u) {
        Texture2D maskTex = textures[NonUniformResourceIndex(maskSrv)];
        float maskAlpha = maskTex.Load(int3(int2(i.pos.xy), 0)).a;
        if (maskAlpha < (0.5 / 255.0)) discard;
    }
    Texture2D tex = textures[NonUniformResourceIndex(i.texInfo.x)];
    SamplerState samp = samplers[NonUniformResourceIndex(i.texInfo.y)];
    float4 c = tex.Sample(samp, i.uv);
    if ((flags & 1u) != 0u) {
        float a = c.a;
        if (a <= 0.0) discard;
        return float4(a, a, a, a);
    }
    float a = c.a;
    if (a <= 0.0) return float4(0.0, 0.0, 0.0, 0.0);
    float3 straight = c.rgb / a;
    float aout = saturate(a * i.mult.a + i.add.a * (1.0 / 255.0));
    float3 rgb = saturate(straight * i.mult.rgb + i.add.rgb * (1.0 / 255.0)) * aout;
    return float4(rgb, aout);
}
