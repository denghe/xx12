#include "grid.h"

cbuffer Cut : register(b0) {
    float3 center;
    float padding1;
    float3 along;
    float padding2;
};

ByteAddressBuffer Solid : register(t0);
RWByteAddressBuffer Status : register(u0);
RWByteAddressBuffer Candidate : register(u1);
RWByteAddressBuffer Scratch : register(u2);

[numthreads(1, 1, 1)]
void ResetCut(uint3 threadId : SV_DispatchThreadID) {
    Status.Store4(0, 0);
    Status.Store4(16, 0);
}

[numthreads(256, 1, 1)]
void Carve(uint3 threadId : SV_DispatchThreadID) {
    uint index = threadId.x;
    if (index >= volumeCount) return;
    int3 p = gridPoint(index);
    float previous = asfloat(Solid.Load(index * 4));
    int3 lower = max(1, int3(floor((center - 0.74 - origin) / stepSize)));
    int3 upper = min(int3(nx, ny, nx) - 2, int3(ceil((center + 0.74 - origin) / stepSize)));
    upper.y = ny - 2;
    if (any(p < lower) || any(p > upper)) {
        Candidate.Store(index * 4, asuint(previous));
        Scratch.Store(index * 4, asuint(0.75));
        return;
    }
    float3 delta = origin + p * stepSize - center;
    float opening = smoothstep(0.62, 1.02, center.y);
    float localX = (delta.x * along.x + delta.z * along.z) / 0.55;
    float localZ = (delta.z * along.x - delta.x * along.z) / 0.428;
    float localY = (delta.y - 0.069 * localX) / 0.51;
    float flare = opening * smoothstep(-0.15, 0.96, localY);
    if (localY > 0) localY *= 1 - 0.755 * opening;
    float tear = 0.0039 * sin(delta.x * 41 + delta.z * 21) * sin(delta.y * 37 - delta.z * 27)
        + 0.006 * sin(delta.z * 25 + delta.x * 13 + delta.y * 11)
        * sin(delta.x * 23 - delta.y * 15);
    float cutX = localX * (1 - 0.031 * flare) - 0.093 * flare;
    float cutZ = localZ * (1 + 0.045 * flare);
    float cutter = (length(float3(cutX, localY, cutZ)) - 1) * 0.428 + tear;
    bool outside = cutter > 0.14;
    float bite = outside ? 0.75 : smoothMax(previous, cutter, 0.027);
    float next = outside ? previous : smoothMax(previous, -cutter, 0.032);
    Scratch.Store(index * 4, asuint(bite));
    Candidate.Store(index * 4, asuint(next));
    if (!outside && bite < 0) Status.InterlockedAdd(0, 1);
}
