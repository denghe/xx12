struct QuadExtra {
    float2 anchor;
    float colorMult;
    uint addColor;
    uint4 param;
};

StructuredBuffer<QuadExtra> extraBuf : register(t1, space0);
Texture2D textures[] : register(t0, space1);
SamplerState samplers[] : register(s0, space1);

struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float colorMult : TEXCOORD1;
    nointerpolation float4 color : COLOR0;
    nointerpolation uint addColor : TEXCOORD2;
    nointerpolation uint2 texInfo : TEXCOORD3;
    nointerpolation uint2 modeExtra : TEXCOORD4;
    nointerpolation uint2 packedRect : TEXCOORD5;
};

float4 UnpackRGBA8(uint p) {
    return float4(
        float(p & 0xFFu),
        float((p >> 8) & 0xFFu),
        float((p >> 16) & 0xFFu),
        float((p >> 24) & 0xFFu)) * (1.0 / 255.0);
}

float4 main(I i) : SV_TARGET {
    Texture2D tex = textures[NonUniformResourceIndex(i.texInfo.x)];
    SamplerState samp = samplers[NonUniformResourceIndex(i.texInfo.y)];
    uint mode = i.modeExtra.x;
    float3 addRgb = UnpackRGBA8(i.addColor).rgb;

    if (mode == 0u) {
        float4 c = i.color * tex.Sample(samp, i.uv);
        return float4(c.rgb * i.colorMult + addRgb * c.a, c.a);
    }

    if (mode == 1u) {
        float4 c = i.color * tex.Sample(samp, i.uv);
        float gray = dot(float3(0.299, 0.587, 0.114), c.rgb);
        return float4(gray.xxx * i.colorMult + addRgb * c.a, c.a);
    }

    if (mode == 2u) {
        QuadExtra ex = extraBuf[i.modeExtra.y - 1u];
        float4 outlineColor = UnpackRGBA8(ex.param.x);
        float2 t = asfloat(ex.param.yz);
        float2 d = t * 0.70710678;

        float maxA = 0.0;
        maxA = max(maxA, tex.Sample(samp, i.uv + float2( t.x,  0.0)).a);
        maxA = max(maxA, tex.Sample(samp, i.uv + float2(-t.x,  0.0)).a);
        maxA = max(maxA, tex.Sample(samp, i.uv + float2( 0.0,  t.y)).a);
        maxA = max(maxA, tex.Sample(samp, i.uv + float2( 0.0, -t.y)).a);
        maxA = max(maxA, tex.Sample(samp, i.uv + float2( d.x,  d.y)).a);
        maxA = max(maxA, tex.Sample(samp, i.uv + float2(-d.x,  d.y)).a);
        maxA = max(maxA, tex.Sample(samp, i.uv + float2( d.x, -d.y)).a);
        maxA = max(maxA, tex.Sample(samp, i.uv + float2(-d.x, -d.y)).a);

        float4 c = i.color * tex.Sample(samp, i.uv);
        float ca = saturate(c.a);
        float outA = saturate(maxA * i.color.a) * outlineColor.a;
        float3 bodyRgb = c.rgb * i.colorMult + addRgb * ca;
        float invCa = 1.0 - ca;
        return float4(bodyRgb + outlineColor.rgb * (outA * invCa), ca + outA * invCa);
    }

    if (mode == 3u) {
        uint w, h;
        tex.GetDimensions(w, h);
        float2 inv = 1.0 / float2(w, h);
        float2 rectMin = float2(float(i.packedRect.x & 0xFFFFu), float(i.packedRect.x >> 16)) * inv;
        float2 rectSize = float2(float(i.packedRect.y & 0xFFFFu), float(i.packedRect.y >> 16)) * inv;
        float2 uv = rectMin + frac(i.uv) * rectSize;
        float4 c = i.color * tex.Sample(samp, uv);
        return float4(c.rgb * i.colorMult + addRgb * c.a, c.a);
    }

    return float4(1, 0, 1, 1);
}
