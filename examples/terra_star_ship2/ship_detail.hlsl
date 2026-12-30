// Magnified Miner 07. Pixel coordinates are local to one animation frame.
cbuffer DetailParams : register(b0) {
    float2 clipScale, center;
    float2 frameOrigin, frameSize;
    float2 invAtlas;
    float scale, angle;
    float anchorX, outline, grainScale, grainBlend;
};
Texture2D sheet : register(t0);
SamplerState linearClamp : register(s0);
Texture2D noise : register(t1);
SamplerState linearWrap : register(s1);

struct Vertex {
    float4 pos : SV_Position;
    float2 local : TEXCOORD0;
};

Vertex vs(uint id : SV_VertexID) {
    const float2 corners[6] = {float2(0,0), float2(1,0), float2(0,1),
                               float2(0,1), float2(1,0), float2(1,1)};
    Vertex v;
    v.local = corners[id] * frameSize;
    float2 p = (corners[id] - float2(anchorX, .5)) * (scale * frameSize);
    float s, c;
    sincos(angle, s, c);
    p = center + float2(p.x*c - p.y*s, p.x*s + p.y*c);
    v.pos = float4(p * clipScale + float2(-1,1), 0, 1);
    return v;
}

float4 Read(float2 p) {
    return sheet.SampleLevel(linearClamp, (frameOrigin + clamp(p, .5, frameSize-.5)) * invAtlas, 0);
}

// Match DrawOutline's eight taps and premultiplied coverage at the silhouette.
float4 Silhouette(float2 p, float4 base) {
    float2 t = float2(outline, 0);
    float2 d = outline * float2(.70710678, .70710678);
    float a = max(Read(p+t).a, Read(p-t).a);
    a = max(a, max(Read(p+t.yx).a, Read(p-t.yx).a));
    a = max(a, max(Read(p+d).a, Read(p-d).a));
    d.x = -d.x;
    a = max(a, max(Read(p+d).a, Read(p-d).a));
    return base + float4(float3(5,12,26)/255., 1) * (a * (220./255.) * (1-base.a));
}

float Luma(float3 rgb) { return dot(rgb, float3(.2126,.7152,.0722)); }

// Exclude transparent neighbors from both blur kernels to prevent bright rims.
float Contrast(float2 p, float2 d, float y) {
    float2 e = float2(-d.y, d.x);
    float4 sum = Read(p+d) + Read(p-d) + Read(p+e) + Read(p-e);
    return (y * sum.a - Luma(sum.rgb)) * .25;
}

float Grain(float2 p, float brushed) {
    float2 uv = p / 256.;
    float speckle = noise.SampleLevel(linearWrap, uv, 0).r - .5;
    float streak = noise.SampleLevel(linearWrap, uv * float2(.85,.14), 0).g - .5;
    return speckle + brushed*streak;
}

float4 ps(Vertex v) : SV_Target {
    float4 base = Read(v.local);
    if (base.a < 1) return Silhouette(v.local, base);

    float y = Luma(base.rgb);
    float fine = Contrast(v.local, float2(1,0), y);
    float broad = Contrast(v.local, float2(2.4,2.4), y);
    // Limit overshoot on high-contrast edges while lifting low-contrast engravings.
    float high = 1.45*fine + .38*broad;
    float sharp = high / (1 + 11*abs(high));
    sharp *= smoothstep(.045,.18,y);
    // A trace of brushed metal in large close-ups. Keep glass and shadows quiet.
    float closeUp = smoothstep(1.6,4,scale);
    float brushed = closeUp * smoothstep(.22,.42,y);
    float2 p = v.local * grainScale * .72;
    float grain = lerp(Grain(p,brushed), Grain(p*2,brushed), grainBlend);
    float roughness = (.06 + .025*closeUp) * smoothstep(.10,.30,y) * (1-smoothstep(.72,1,y));
    float boost = smoothstep(1,1.65,scale) * (sharp + grain*roughness);
    return float4(saturate(base.rgb + boost), base.a);
}
