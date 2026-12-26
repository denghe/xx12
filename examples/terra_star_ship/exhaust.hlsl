// Ship-local adaptation of the supplied Shadertoy fire. The star field is
// already drawn by View, and its repeating noise texture supplies iChannel0.
cbuffer ExhaustParams : register(b0) {
    float2 nozzle, along;
    float2 across;
    float iTime, power;
    float lengthScale, widthScale, flare, tailFadeStart;
    float tailFadeEnd, noiseScale, noiseDrift, fireSharpness;
    float glow, tipRound, opacity, reserved;
};
Texture2D iChannel0 : register(t0);
SamplerState linearWrap : register(s0);

struct Vertex {
    float4 pos : SV_Position;
    float2 local : TEXCOORD0;
};

Vertex vs(uint id : SV_VertexID) {
    const float2 corners[6] = {
        float2(0,-1), float2(1,-1), float2(0,1),
        float2(0,1), float2(1,-1), float2(1,1)
    };
    Vertex v;
    v.local = corners[id];
    v.pos = float4(nozzle + along * v.local.x + across * v.local.y, 0, 1);
    return v;
}

// IQ cosine palette.
float3 getPalette(float t) {
    return .5 + .5 * cos(6.2830 * (t + float3(0, .33, .67)));
}

float fbm1(float2 uv) {
    float amp = 1, freq = 1, result = 0;
    [unroll] for (int i = 0; i < 4; ++i) {
        result += iChannel0.SampleLevel(linearWrap, uv * freq - iTime * noiseDrift, 0).x * amp;
        freq *= .5;
        amp *= 2;
    }
    return result;
}

float3 fire(float2 uv, float fs) {
    float jitter = floor(fmod(iTime * 1000, 1.5)) * .008;
    uv += float2(-jitter, jitter);
    float a = atan2(uv.y, uv.x);
    float r = length(uv);
    float v = max(abs(uv.x), abs(uv.y)) * fs;
    float2 wave = float2(cos(a + r), sin(a - r));
    float nv = max(0, dot(float2(.8, .8), normalize(wave)));
    return getPalette(.96) * pow(nv, 7) / max(v * v, .0001);
}

float4 ps(Vertex v) : SV_Target {
    float x = v.local.x, y = v.local.y;
    // Rotate the shader's diagonal flame lobe onto the exhaust axis.
    // The noise travels away from the nozzle in this same coordinate frame.
    float u = .085 + x * (.205 + .115 * flare * x);
    float lateral = y * (.103 + .045 * flare * x);
    float2 uv = float2(u - lateral, u + lateral) * .70710678;
    float fs = fbm1(uv * max(noiseScale, .01));
    float3 col = smoothstep(0, 1, fire(uv, lerp(7.5, fs, fireSharpness)));

    // Keep the root at the nozzle radius, then flare into a rounded plume.
    // The outer half follows an ellipse instead of pinching to a point.
    float dome = saturate((x - .36) / max(tipRound, .02));
    // The transverse axis already includes widthScale. Keep the mouth fitted
    // to the nozzle even when the body of the plume is at maximum width.
    float width = lerp(.235 / widthScale, .88, smoothstep(0, .36, x)) * sqrt(max(0, 1 - dome * dome));
    float mask = (1 - smoothstep(.52, 1.12, abs(y) / max(width, .001)))
        * (1 - smoothstep(tailFadeStart, max(tailFadeEnd, tailFadeStart + .001), x));
    col *= mask * smoothstep(0, .4, power) * opacity;
    float3 glowColor = float3(1, .26, .045) * exp2(-3 * x - 5 * y * y) * power * glow;
    return float4(col + glowColor * smoothstep(0, .12, x) * (1 - smoothstep(.72, 1, x)) * (1 - smoothstep(.88, 1, abs(y))),
                  max(col.r, max(col.g, col.b)));
}
