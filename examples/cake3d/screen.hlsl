cbuffer Screen : register(b0) {
    float2 size;
    float focus, aperture;
    float4 dock;  // center, half width, radius
    float4 tools; // X centers, shared Y, radius
    float opacity, boot, pulse, scale;
};
Texture2D frame : register(t0);
Texture2D hud : register(t1);
SamplerState linearSampler : register(s0);
SamplerState nearestSampler : register(s1);

struct Pixel {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD;
};
Pixel ScreenVS(uint id : SV_VertexID) {
    Pixel o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.clip = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}

float hash(float2 p) {
    float3 h = frac(p.xyx * float3(.1031, .1030, .0973));
    h += dot(h, h.yzx + 33.33);
    return frac((h.x + h.y) * h.z);
}
float distanceAt(float2 uv) {
    float d = frame.SampleLevel(nearestSampler, uv, 0).a;
    return d > 0 ? d : 65.;
}
float3 film(float3 c) {
    c = max((0.).xxx, c * .95);
    float3 m = (c * (1.78 * c + .109)) / (c * (1.73 * c + .64) + .153);
    m = lerp(m, dot(m, float3(.27, .61, .12)), .023);
    return clamp(m, 0., 1.);
}
float4 PostPS(Pixel input) : SV_Target {
    float2 t = input.uv;
    float z = distanceAt(t);
    float coc = clamp((z - focus) * aperture / z, -.026, .032) * size.y;
    float r = max(.42, abs(coc) - .91);
    float rnd = hash(float2(input.clip.x, size.y - input.clip.y));
    float3 color = frame.SampleLevel(linearSampler, t, 0).rgb;
    if (r > .62) {
        float3 sum = color;
        float weight = 1., a = rnd * 6.283;
        float2 v = float2(sin(a), cos(a));

        float stepL = clamp(log2(max(1., r * .355)), 0., 3.9);
        for (int i = 0; i < 24; i++) {
            v = -.73737 * v + .67549 * float2(-v.y, v.x);
            float f = (float(i) + .5) / 24.;
            float2 st = t + (v * float2(1, -1) * sqrt(f) * r) / size;
            float d = distanceAt(st) - z;
            float k = 1. - smoothstep(.34, 1.49, -d) * step(0., coc) * (1. - smoothstep(11.85, 13.7, z + d));
            sum += frame.SampleLevel(linearSampler, st, stepL).rgb * k;
            weight += k;
        }
        color = sum / weight;
    }
    float2 uv = t * 2. - 1.;
    float vig = 1. - .47 * pow(clamp(.55 * dot(uv, uv), 0., 1.), 1.47);
    color *= vig;
    color = pow(film(color), (.476).xxx);
    color += (rnd - .5) * .016;
    return float4(color, 1.);
}

// Blend the premultiplied DirectWrite/Direct2D layer after the lens pass.
float4 OverlayPS(Pixel input) : SV_Target {
    float2 uv = input.uv, p = input.clip.xy;
    float3 base = frame.SampleLevel(linearSampler, uv, 0).rgb;
    float4 ink = hud.SampleLevel(linearSampler, uv, 0).bgra;
    float3 c = base;
    if (boot < 1) {
        float2 q = abs(p - dock.xy);
        q.x = max(0., q.x - dock.z + dock.w);
        float sd = min(length(q) - dock.w,
                       length(float2(min(abs(p.x - tools.x), abs(p.x - tools.y)), p.y - tools.z)) - tools.w);
        if (sd < 0) c = frame.SampleLevel(linearSampler, uv, 4.9).rgb;
        float edge = 1. - uv.y;
        float fade = edge < .11 ? lerp(.44, .085, edge / .11) : .085 * saturate((.21 - edge) / .10);
        c = lerp(c, float3(14, 7, 2) / 255., fade);
        c = lerp(c, float3(10, 7, 2) / 255., .49 * saturate(1. - length(uv / float2(.45, .33))));
    }
    if (boot >= 1) {
        float f = saturate(length(uv - .5) * 1.414);
        c = lerp(float3(52, 34, 23), float3(19, 14, 11), f) / 255.;
        if (uv.y < .51) ink *= pulse;
    }
    c = lerp(base, c * (1. - ink.a) + ink.rgb, opacity);
    if (boot > 0 && boot < 1)
        c = lerp(c, lerp(float3(52, 34, 23), float3(19, 14, 11), saturate(length(uv - .5) * 1.414)) / 255., boot);
    return float4(c, 1);
}
