struct I {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    nointerpolation float3 flickerMult : TEXCOORD1;
    nointerpolation float4 params : TEXCOORD2;
    nointerpolation float4 rayColor : COLOR0;
    nointerpolation float4 centerColor : COLOR1;
};

float4 main(I i) : SV_TARGET {
    // Radiate golden rays (ported from xx2 Shader_RadiateGoldenRays)
    float rayCount = max(i.params.x, 1.0);
    float raySharpness = max(i.params.y, 0.1);
    float radiusFade = max(i.params.z, 1e-4);
    float centerGlowRadius = max(i.params.w, 1e-4);
    float flickerPhase = i.flickerMult.x;
    float flickerStrength = i.flickerMult.y;
    float colorMult = i.flickerMult.z;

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
    float3 col = lerp(i.rayColor.rgb, i.centerColor.rgb, glow) * colorMult;
    return float4(col * alpha, i.rayColor.a * alpha);
}
