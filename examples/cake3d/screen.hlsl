cbuffer Screen : register(b0) {
    float2 size;
    float focus, aperture;
    float4 dock;  // center, half width, radius
    float4 tools; // X centers, shared Y, radius
    float opacity, loadingOpacity, loadingPulse, padding;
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
    Pixel output;
    output.uv = float2((id << 1) & 2, id & 2);
    output.clip = float4(output.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return output;
}

float Hash(float2 p) {
    float3 h = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yzx + 33.33);
    return frac((h.x + h.y) * h.z);
}

float DepthAt(float2 uv) {
    float depth = frame.SampleLevel(nearestSampler, uv, 0).a;
    return depth > 0 ? depth : 65.0;
}

float3 ToneMap(float3 color) {
    color = max((0.0).xxx, color * 0.95);
    float3 mapped = (color * (1.78 * color + 0.109)) / (color * (1.73 * color + 0.64) + 0.153);
    mapped = lerp(mapped, dot(mapped, float3(0.27, 0.61, 0.12)), 0.023);
    return clamp(mapped, 0.0, 1.0);
}

float4 PostPS(Pixel input) : SV_Target {
    float2 uv = input.uv;
    float depth = DepthAt(uv);
    float circleOfConfusion = clamp((depth - focus) * aperture / depth, -0.026, 0.032) * size.y;
    float blurRadius = max(0.42, abs(circleOfConfusion) - 0.91);
    float randomValue = Hash(float2(input.clip.x, size.y - input.clip.y));
    float3 color = frame.SampleLevel(linearSampler, uv, 0).rgb;

    // Gather a spiral of samples, suppressing foreground bleed into distant pixels.
    if (blurRadius > 0.62) {
        float3 sum = color;
        float weight = 1.0;
        float angle = randomValue * 6.283;
        float2 direction = float2(sin(angle), cos(angle));

        float mipLevel = clamp(log2(max(1.0, blurRadius * 0.355)), 0.0, 3.9);
        for (int i = 0; i < 24; i++) {
            direction = -0.73737 * direction + 0.67549 * float2(-direction.y, direction.x);
            float fraction = (float(i) + 0.5) / 24.0;
            float2 sampleUV = uv + (direction * float2(1, -1) * sqrt(fraction) * blurRadius) / size;
            float depthDelta = DepthAt(sampleUV) - depth;
            float sampleWeight = 1.0
                                 - smoothstep(0.34, 1.49, -depthDelta) * step(0.0, circleOfConfusion)
                                       * (1.0 - smoothstep(11.85, 13.7, depth + depthDelta));
            sum += frame.SampleLevel(linearSampler, sampleUV, mipLevel).rgb * sampleWeight;
            weight += sampleWeight;
        }
        color = sum / weight;
    }

    float2 centeredUV = uv * 2.0 - 1.0;
    float vignette = 1.0 - 0.47 * pow(clamp(0.55 * dot(centeredUV, centeredUV), 0.0, 1.0), 1.47);
    color *= vignette;
    color = pow(ToneMap(color), (0.476).xxx);
    color += (randomValue - 0.5) * 0.016;
    return float4(color, 1.0);
}

float3 LoadingBackground(float2 uv) {
    float radialFade = saturate(length(uv - 0.5) * 1.414);
    return lerp(float3(52, 34, 23), float3(19, 14, 11), radialFade) / 255.0;
}

// Blend the premultiplied DirectWrite/Direct2D layer after the lens pass.
float4 OverlayPS(Pixel input) : SV_Target {
    float2 uv = input.uv;
    float2 pixelPos = input.clip.xy;
    float3 base = frame.SampleLevel(linearSampler, uv, 0).rgb;
    float4 ink = hud.SampleLevel(linearSampler, uv, 0).bgra;
    float3 color = base;
    if (loadingOpacity < 1) {
        float2 dockOffset = abs(pixelPos - dock.xy);
        dockOffset.x = max(0.0, dockOffset.x - dock.z + dock.w);
        float controlDistance =
            min(length(dockOffset) - dock.w,
                length(float2(min(abs(pixelPos.x - tools.x), abs(pixelPos.x - tools.y)), pixelPos.y - tools.z))
                    - tools.w);
        if (controlDistance < 0) {
            color = frame.SampleLevel(linearSampler, uv, 4.9).rgb;
        }
        float edge = 1.0 - uv.y;
        float fade = edge < 0.11 ? lerp(0.44, 0.085, edge / 0.11) : 0.085 * saturate((0.21 - edge) / 0.10);
        color = lerp(color, float3(14, 7, 2) / 255.0, fade);
        color = lerp(color, float3(10, 7, 2) / 255.0, 0.49 * saturate(1.0 - length(uv / float2(0.45, 0.33))));
    }
    if (loadingOpacity >= 1) {
        color = LoadingBackground(uv);
        if (uv.y < 0.51) {
            ink *= loadingPulse;
        }
    }
    color = lerp(base, color * (1.0 - ink.a) + ink.rgb, opacity);
    if (loadingOpacity > 0 && loadingOpacity < 1) {
        color = lerp(color, LoadingBackground(uv), loadingOpacity);
    }
    return float4(color, 1);
}
