#include "grid.h"

RWByteAddressBuffer Material : register(u0); // float2(original mold, caramel film)
RWByteAddressBuffer Solid : register(u1);

float caramelRuns(float angle, float y, float hem) {
    static const float3 runs[] = {
        float3(-2.78, .11, .051), float3(-2.38, .36, .082), float3(-1.85, .21, .12), float3(-1.57, .41, .08),
        float3(-1.26, .18, .068), float3(-.939, .50, .067), float3(-.91, .13, .12), float3(-.60, .24, .057),
        float3(-.505, .175, .066), float3(-.264, .043, .061), float3(.132, .746, .072), float3(.17, .104, .12),
        float3(.48, .325, .068), float3(.73, .09, .066), float3(1.055, .46, .087), float3(1.35, .15, .095),
        float3(1.72, .85, .072), float3(2.12, .32, .096), float3(2.58, .19, .058), float3(2.85, .47, .094)
    };
    float distance = hem - y;
    [unroll] for (uint n = 0; n < 20; ++n) {
        float3 run = runs[n];
        float delta = angle - run.x;
        if (abs(delta) > .45) continue;
        float t = saturate((hem - y) / run.y);
        float u = 1 - t;
        float radius = run.z * (.72 + .22 * cos(6.2 * t) + .65 * u*u*u*u*u
                                + .185 * exp(-(t - .976) * (t - .976) * 61));
        float dx = (delta - .014 * sin(run.x * 17 + t * 4) * t + .018 * t * cos(run.x * 5)) * 1.46;
        float dy = max(0, hem - run.y - y);
        distance = -smoothMax(-distance, radius - length(float2(dx, dy)), .056);
    }
    return distance;
}

[numthreads(256, 1, 1)]
void GenerateVolume(uint3 threadId : SV_DispatchThreadID) {
    uint index = threadId.x;
    if (index >= volumeCount) return;

    float3 p = origin + gridPoint(index) * stepSize;
    float x = p.x, y = p.y, z = p.z;
    float radius = length(float2(x, z));
    if (radius > 1.80) {
        Material.Store2(index * 8, asuint(float2(0.05, 0)));
        Solid.Store(index * 4, asuint(0.05));
        return;
    }
    float angle = radius == 0 ? 0 : atan2(x, z);
    float flute = cos(14 * angle + 0.07 + sin(3 * angle) * 0.04);
    float fluteOffset = 0.083 * flute - 0.019 * cos(28 * angle + 0.14) + 0.006 * sin(6 * angle);
    float top = 1.6 + 0.0037 * sin(x * 5 + z * 4) * cos(z * 6)
        + 0.0023 * sin(x * 9 + z * 11) + 0.002 * sin(z * 16 + x * 5);
    float angleHem = 1.468 + 0.021 * sin(angle * 14 + 3.6) + 0.028 * sin(angle * 5)
        + 0.02 * sin(8 * angle - 1.2) + 0.008 * sin(33 * angle);
    float heightRatio = y / 1.6;
    float caramel = radius < 1.15 ? angleHem - y : caramelRuns(angle, y, angleHem);
    float bulge = 0.016 * smoothstep(0.017, -0.023, caramel)
        + 0.013 * smoothstep(0, -0.074, caramel);
    float side = radius - (1.648 - 0.266 * heightRatio + fluteOffset * (1.025 - heightRatio * 0.13)
        + 0.009 * sin(y * 3 + 3 * angle) + 0.002 * sin(x * 14 + z * 22) * sin(y * 9) + bulge);
    float base = 0.012 - y;
    float wall = smoothMax(side, base, 0.135);
    float edge = smoothMax(y - top, wall, 0.208);
    float distance = smoothMax(edge, base, 0.036);
    caramel = min(max(caramel, -distance - 0.040), top - y - 0.036);
    Material.Store2(index * 8, asuint(float2(distance, caramel)));
    Solid.Store(index * 4, asuint(distance));
}
