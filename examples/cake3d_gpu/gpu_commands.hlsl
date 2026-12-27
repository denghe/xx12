#include "grid.h"

// D3D12_DRAW_ARGUMENTS then min X,Y,Z and max X,Z of the generated bite.
RWByteAddressBuffer Arguments : register(u0);
RWByteAddressBuffer Status : register(u1);
cbuffer Mesh : register(b0) { uint capacity, isBite; };

[numthreads(1, 1, 1)]
void ResetMesh() {
    Arguments.Store4(0, uint4(0, 1, 0, 0));
    Arguments.Store3(16, 0x7f800000u);
    Arguments.Store2(28, 0);
}

[numthreads(1, 1, 1)]
void FinalizeMesh() {
    uint count = Arguments.Load(0);
    Status.Store(8 + 4 * isBite, count);
    if (count > capacity) {
        Arguments.Store(0, 0);
        Status.InterlockedOr(4, 1u << isBite);
    } else if (isBite && count) {
        float3 pivot = asfloat(Arguments.Load3(16));
        pivot.xz = (pivot.xz + asfloat(Arguments.Load2(28))) * .5;
        Status.Store3(16, asuint(origin + pivot * stepSize));
    }
}
