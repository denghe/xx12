#include "grid.h"

ByteAddressBuffer Data : register(t0); // field, spoon vertices, or bite vertices
ByteAddressBuffer Indices : register(t1); // static indices or indirect draw arguments
RWByteAddressBuffer Result : register(u0);
cbuffer Ray : register(b0) {
    float3 rayOrigin;
    uint triangleCount;
    float3 rayDirection;
};

float field(int i) { return asfloat(Data.Load(i * 4)); }
float samplePlane(int i, float2 t) {
    return lerp(lerp(field(i), field(i + 1), t.x), lerp(field(i + nx), field(i + nx + 1), t.x), t.y);
}
float sampleField(float3 p) {
    float3 g = clamp((p - origin) / stepSize, 0, float3(nx, ny, nx) - 1.001);
    int i = fieldIndex(int3(g));
    float3 t = frac(g);
    return lerp(samplePlane(i, t.xy), samplePlane(i + stride, t.xy), t.z);
}

// March only inside the occupied grid. The carved field isn't a true SDF;
// cap the step to avoid skipping thin remnants, then bisect the first crossing.
[numthreads(1, 1, 1)]
void PickVolume() {
    Result.Store4(0, 0);
    Result.Store4(16, 0);
    float3 inv = select(rayDirection < 0, -1.0, 1.0) / max(abs(rayDirection), 1e-8);
    float3 a = (origin - rayOrigin) * inv;
    float3 b = (origin + (float3(nx, ny, nx) - 1) * stepSize - rayOrigin) * inv;
    float3 lo = min(a, b), hi = max(a, b);
    float t = max(0, max(lo.x, max(lo.y, lo.z)));
    float end = min(hi.x, min(hi.y, hi.z));
    float last = t;
    [loop] for (uint k = 0; k < 1200 && t <= end; ++k) {
        float d = sampleField(rayOrigin + rayDirection * t);
        if (d <= 0) {
            [unroll] for (int i = 0; i < 9; ++i) {
                float mid = (last + t) * .5;
                if (sampleField(rayOrigin + rayDirection * mid) > 0) last = mid;
                else t = mid;
            }
            float3 p = rayOrigin + t * rayDirection;
            float3 e = float3(stepSize, 0, 0);
            float3 n = float3(sampleField(p + e) - sampleField(p - e),
                              sampleField(p + e.yxz) - sampleField(p - e.yxz),
                              sampleField(p + e.yzx) - sampleField(p - e.yzx));
            n *= rsqrt(dot(n, n) + 1e-12);
            Result.Store4(0, uint4(asuint(p), 1));
            Result.Store3(16, asuint(n));
            return;
        }
        last = t;
        t += clamp(d * .65, .005, .02);
    }
}

void testTriangle(uint3 indices) {
    float3 a = asfloat(Data.Load3(indices.x * 44));
    float3 ab = asfloat(Data.Load3(indices.y * 44)) - a;
    float3 ac = asfloat(Data.Load3(indices.z * 44)) - a;
    float3 h = cross(rayDirection, ac);
    float det = dot(ab, h);
    if (abs(det) < 1e-13) return;
    float3 s = rayOrigin - a;
    float3 q = cross(s, ab);
    float u = dot(s, h) / det, v = dot(rayDirection, q) / det;
    if (u >= 0 && v >= 0 && u + v <= 1 && dot(ac, q) / det >= 0) Result.InterlockedOr(28, 1);
}

[numthreads(128, 1, 1)]
void PickSpoon(uint id : SV_DispatchThreadID) {
    if (id < triangleCount) testTriangle(Indices.Load3(id * 12));
}

[numthreads(128, 1, 1)]
void PickBite(uint id : SV_DispatchThreadID) {
    if (id * 3 < Indices.Load(0)) testTriangle(id * 3 + uint3(0, 1, 2));
}
