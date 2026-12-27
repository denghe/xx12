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
    float2 local : TEXCOORD6;
    nointerpolation float4 exParam : TEXCOORD7;
    nointerpolation float2 exExtra : TEXCOORD8;
};

float Hash21(float2 p) {
    uint2 q = uint2(max(floor(p), 0.0));
    uint h = q.x * 374761393u ^ q.y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777215.0;
}

float VNoise(float2 p) {
    float2 c = floor(p);
    float2 f = p - c;
    f = f * f * (3.0 - 2.0 * f);
    float a = Hash21(c);
    float b = Hash21(c + float2(1.0, 0.0));
    float d = Hash21(c + float2(0.0, 1.0));
    float e = Hash21(c + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
}

float4 UnpackRGBA8(uint p) {
    return float4(
        float(p & 0xFFu),
        float((p >> 8) & 0xFFu),
        float((p >> 16) & 0xFFu),
        float((p >> 24) & 0xFFu)) * (1.0 / 255.0);
}

float sdRoundBox(float2 p, float2 b, float r) {
    float2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float4 main(I i) : SV_TARGET {
    uint mode = i.modeExtra.x;
    // A wave can contain both sprites (zero sentinel) and procedural quads.
    // Keep the address valid even when a lane's load is evaluated speculatively.
    uint extraIndex = max(i.modeExtra.y, 1u) - 1u;
    float3 addRgb = UnpackRGBA8(i.addColor).rgb;

    if (mode < 4u || mode == 9u) {
        Texture2D tex = textures[NonUniformResourceIndex(i.texInfo.x)];
        SamplerState samp = samplers[NonUniformResourceIndex(i.texInfo.y)];

        if (mode == 0u) {
            float4 c = i.color * tex.Sample(samp, i.uv);
            return float4(c.rgb * i.colorMult + addRgb * c.a, c.a);
        }

        if (mode == 9u) {
            // Green is the baked pixel-art contour: zero outside, increasing
            // inward. Bevel, weathering and stipple share one world pixel grid.
            uint2 local = uint2(clamp(floor(i.local * i.exParam.z), 0.0, i.exParam.z - 1.0));
            uint2 origin = uint2(i.packedRect.x & 0xFFFFu, i.packedRect.x >> 16);
            float2 contour = tex.Load(int3(origin + local * uint(i.exParam.w), 0)).gb;
            float depth = contour.x;
            if (depth == 0.0) return 0.0;
            uint2 pixel = uint2(i.exParam.xy) + local;
            float3 body = float3(0.156, 0.17, 0.19);
            float grain = 0.82 + 0.18 * Hash21(pixel >> 3) + 0.18 * VNoise(pixel * 0.08);
            // Offset alternate rows and columns of the sparse square stipple.
            uint2 cell = pixel >> 2;
            uint2 spot = 1u + (cell.yx & 1u) * uint2(2u, 1u);
            if (all((pixel & 3u) == spot)) {
                float fleck = Hash21(cell + 41u);
                grain += fleck < 0.08 ? -0.24 : 0.54 + 0.42 * fleck;
            }
            float3 base = body * grain;
            if (depth < 1.0) {
                // All pixels behind one exposed lip share its chip. Vary the
                // spacing in patches, and keep the dark tips inside the bevel.
                uint packed = uint(contour.y * 255.0 + 0.5);
                float2 edge = float2(pixel) + float2(packed & 15u, packed >> 4) - 8.0;
                float wear = VNoise(edge * 0.16 + 31.0);
                float density = lerp(0.07, 0.36, smoothstep(0.24, 0.78, wear));
                float split = saturate(1.0 - Hash21(edge + 79.0) / density);
                if (split > 0.0 && depth < 0.01) return 0.0;

                float face = VNoise((pixel + 0.5) * 0.32 + 11.0);
                float facet = smoothstep(0.28, 0.72, face);
                float lip = 1.0 - depth;
                float relief = lip * (0.40 + 0.60 * lip) * (0.52 + 0.48 * facet);
                float band = floor(relief * 8.0 + 0.5) / 8.0;
                float3 bevel = lerp(body, float3(0.94, 1.0, 1.10), band);
                if (split > 0.0) {
                    float cut = 0.62 * split * split;
                    bevel *= lerp(0.06, 1.0, smoothstep(cut, cut + 0.18, depth));
                }
                base = lerp(bevel, base, smoothstep(0.74, 1.0, depth));
            }
            float alpha = i.color.a;
            float3 rgb = i.color.rgb * base * alpha;
            return float4(rgb * i.colorMult + addRgb * alpha, alpha);
        }

        if (mode == 1u) {
            float4 c = i.color * tex.Sample(samp, i.uv);
            float gray = dot(float3(0.299, 0.587, 0.114), c.rgb);
            return float4(gray.xxx * i.colorMult + addRgb * c.a, c.a);
        }

        if (mode == 2u) {
            QuadExtra ex = extraBuf[extraIndex];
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

        // mode == 3u (Ex: UV tiling & offset)
        uint w, h;
        tex.GetDimensions(w, h);
        float2 inv = 1.0 / float2(w, h);
        float2 rectMin = float2(float(i.packedRect.x & 0xFFFFu), float(i.packedRect.x >> 16)) * inv;
        float2 rectSize = float2(float(i.packedRect.y & 0xFFFFu), float(i.packedRect.y >> 16)) * inv;
        float2 uv = rectMin + frac(i.uv) * rectSize;
        float4 c = i.color * tex.Sample(samp, uv);
        return float4(c.rgb * i.colorMult + addRgb * c.a, c.a);
    }

    // Procedural SDF modes (4..7)
    QuadExtra ex = extraBuf[extraIndex];

    if (mode == 4u) {
        // Ring / Solid circle / Dashed ring / Optional radial inner fill (xx2 Shader_Ring)
        float innerR = asfloat(ex.param.x);
        float softness = max(asfloat(ex.param.y), 0.0);
        float dashCount = asfloat(ex.param.z);
        float dashDuty = clamp(asfloat(ex.param.w), 0.01, 1.0);
        float innerFillAlpha = max(ex.anchor.x, 0.0);

        float2 p = (i.uv - 0.5) * 2.0;
        float dist = length(p);
        float aa = max(fwidth(dist), 1e-4);
        float edge = aa + softness;

        float outerMask = 1.0 - smoothstep(1.0 - edge, 1.0 + aa, dist);
        float innerMask = (innerR > 0.0) ? smoothstep(innerR - aa, innerR + edge, dist) : 1.0;
        float mask = outerMask * innerMask;

        if (dashCount > 0.5) {
            float ang = atan2(p.y, p.x); // [-pi, pi]
            float u = frac((ang * 0.15915494309 + 0.5) * dashCount); // 1 / (2*pi)
            // Analytic AA width along the arc avoids the atan2(-pi/+pi) fwidth seam
            float dashAA = clamp(aa * dashCount / max(dist * 6.28318530718, 1e-4), 0.002, 0.25);
            float d0 = smoothstep(0.0, dashAA, u);
            float d1 = 1.0 - smoothstep(dashDuty - dashAA, dashDuty, u);
            mask *= d0 * d1;
        }

        if (innerFillAlpha > 0.0 && innerR > 0.0) {
            float fillMask = (1.0 - smoothstep(innerR - aa, innerR + aa, dist)) * dist * innerFillAlpha;
            mask = max(mask, fillMask);
        }

        float a = i.color.a * mask;
        float3 rgb = (i.color.rgb * i.colorMult + addRgb) * a;
        return float4(rgb, a);
    }

    if (mode == 5u) {
        // Sector / Arc / Cooldown sweep
        float innerR = asfloat(ex.param.x);
        float halfSweep = clamp(asfloat(ex.param.y), 0.0, 3.14159265);
        float borderW = max(asfloat(ex.param.z), 0.0);
        float4 borderColor = UnpackRGBA8(ex.param.w);

        float2 p = (i.uv - 0.5) * 2.0;
        float dist = length(p);
        float aa = max(fwidth(dist), 1e-4);

        float outerMask = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, dist);
        float innerMask = (innerR > 0.0) ? smoothstep(innerR - aa, innerR + aa, dist) : 1.0;
        float ringMask = outerMask * innerMask;

        float ang = abs(atan2(p.y, p.x));
        float angAA = clamp(aa / max(dist, 1e-4), 0.001, 0.5);
        float angMask = (halfSweep >= 3.1415) ? 1.0 : (1.0 - smoothstep(halfSweep - angAA, halfSweep + angAA, ang));

        float fillMask = ringMask * angMask;
        float a = i.color.a * fillMask;
        float3 bodyRgb = (i.color.rgb * i.colorMult + addRgb) * a;

        if (borderW > 0.0 && borderColor.a > 0.0) {
            float dOuter = abs(dist - (1.0 - borderW * 0.5)) - borderW * 0.5;
            float dInner = (innerR > 0.0) ? (abs(dist - (innerR + borderW * 0.5)) - borderW * 0.5) : 1e6;
            float dRadial = min(dOuter, dInner);
            float radialBorder = (1.0 - smoothstep(-aa, aa, dRadial)) * angMask;
            float edgeDist = abs(ang - halfSweep) * max(dist, 0.001) - borderW;
            float sideBorder = (halfSweep >= 3.1415) ? 0.0 : ((1.0 - smoothstep(-aa, aa, edgeDist)) * ringMask);
            float bMask = saturate(max(radialBorder, sideBorder)) * fillMask;
            float bA = borderColor.a * bMask;
            float3 bRgb = borderColor.rgb * bA;
            return float4(bRgb + bodyRgb * (1.0 - bA), bA + a * (1.0 - bA));
        }
        return float4(bodyRgb, a);
    }

    if (mode == 6u) {
        // RoundRect with optional border
        float cornerR = max(asfloat(ex.param.x), 0.0);
        float borderW = max(asfloat(ex.param.y), 0.0);
        float4 borderColor = UnpackRGBA8(ex.param.z);
        float aspect = max(asfloat(ex.param.w), 1e-4);

        float2 halfSize = float2(0.5 * aspect, 0.5);
        float2 p = (i.uv - 0.5) * float2(aspect, 1.0);
        float r = min(cornerR, min(halfSize.x, halfSize.y));
        float d = sdRoundBox(p, halfSize, r);
        float aa = max(fwidth(d), 1e-4);

        float outerMask = 1.0 - smoothstep(-aa, aa, d);
        if (borderW > 0.0 && borderColor.a > 0.0) {
            float innerMask = 1.0 - smoothstep(-aa, aa, d + borderW);
            float fillA = i.color.a * innerMask;
            float3 fillRgb = (i.color.rgb * i.colorMult + addRgb) * fillA;
            float borderA = borderColor.a * saturate(outerMask - innerMask);
            float3 borderRgb = borderColor.rgb * borderA;
            return float4(fillRgb + borderRgb, fillA + borderA);
        }
        float a = i.color.a * outerMask;
        float3 rgb = (i.color.rgb * i.colorMult + addRgb) * a;
        return float4(rgb, a);
    }

    if (mode == 7u) {
        // Soft radial glow / falloff halo
        float falloff = max(asfloat(ex.param.x), 0.1);
        float coreR = clamp(asfloat(ex.param.y), 0.0, 0.99);
        float intensity = max(asfloat(ex.param.z), 0.0);

        float2 p = (i.uv - 0.5) * 2.0;
        float dist = length(p);
        float t = saturate((1.0 - dist) / max(1.0 - coreR, 1e-4));
        float g = pow(t, falloff);
        float a = i.color.a * g;
        float3 rgb = (i.color.rgb * (i.colorMult * intensity) + addRgb) * a;
        return float4(rgb, a);
    }

    if (mode == 8u) {
        // Radiate golden rays (ported from xx2 Shader_RadiateGoldenRays)
        // anchor.xy stores (flickerPhase, flickerStrength); addColor stores centerColor; color stores rayColor
        float rayCount = max(asfloat(ex.param.x), 1.0);
        float raySharpness = max(asfloat(ex.param.y), 0.1);
        float radiusFade = max(asfloat(ex.param.z), 1e-4);
        float centerGlowRadius = max(asfloat(ex.param.w), 1e-4);
        float flickerPhase = ex.anchor.x;
        float flickerStrength = ex.anchor.y;

        float2 p = (i.uv - 0.5) * 2.0;
        float dist = length(p);
        float angle = atan2(p.y, p.x);

        float radial = 1.0 - smoothstep(0.0, radiusFade, dist);
        radial *= radial;

        float sliceAngle = 6.28318530718 / rayCount;
        float shifted = angle + 3.14159265359;
        float inSlice = shifted - sliceAngle * floor(shifted / sliceAngle);
        float distFromCenter = abs(inSlice - sliceAngle * 0.5);
        float ray = 1.0 - smoothstep(0.0, sliceAngle * 0.35, distFromCenter);
        ray = pow(max(ray, 0.0), raySharpness);

        float rayIndex = floor(shifted / sliceAngle);
        float flicker = 0.5 + 0.5 * sin(flickerPhase + rayIndex * 1.618);
        flicker = lerp(1.0, flicker, flickerStrength);
        ray *= flicker;

        float glow = 1.0 - smoothstep(0.0, centerGlowRadius, dist);
        float alpha = saturate((ray * 0.75 + glow * 0.5) * radial);
        float3 col = lerp(i.color.rgb, addRgb, glow) * i.colorMult;
        return float4(col * alpha, i.color.a * alpha);
    }

    return float4(1, 0, 1, 1);
}
