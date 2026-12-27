#include "grid.h"
#include "gpu_tables.hlsli"

ByteAddressBuffer Field : register(t0);
ByteAddressBuffer Material : register(t1);
RWByteAddressBuffer Vertices : register(u0);
RWByteAddressBuffer Arguments : register(u1);
RWByteAddressBuffer Flux : register(u2);
cbuffer Mesh : register(b0) { uint capacity, isBite; };

static const int3 cornerDelta[8] = {
    int3(0, 0, 0), int3(1, 0, 0), int3(1, 1, 0), int3(0, 1, 0),
    int3(0, 0, 1), int3(1, 0, 1), int3(1, 1, 1), int3(0, 1, 1)
};
static const int edgeCorner[12] = {0, 1, 3, 0, 4, 5, 7, 4, 0, 1, 2, 3};
static const int edgeAxis[12] = {0, 1, 0, 1, 0, 1, 0, 1, 2, 2, 2, 2};
static const int3 axisDelta[3] = {int3(1, 0, 0), int3(0, 1, 0), int3(0, 0, 1)};

float field(int i) { return asfloat(Field.Load(4 * i)); }
float3 gradient(int i) {
    return float3(field(i + 1) - field(i - 1), field(i + nx) - field(i - nx),
                  field(i + stride) - field(i - stride));
}
float3 fluxAt(int i) { return asfloat(Flux.Load3(12 * i)); }
float3 planeLight(int i, float2 t) {
    return lerp(lerp(fluxAt(i), fluxAt(i + 1), t.x), lerp(fluxAt(i + fw), fluxAt(i + fw + 1), t.x), t.y);
}
float3 sampleLight(float3 p) {
    p = clamp(p / 3, 0, float3(fw, fh, fw) - 1.001);
    int i = fluxIndex(int3(p));
    float3 t = frac(p);
    return lerp(planeLight(i, t.xy), planeLight(i + fs, t.xy), t.z);
}

void writeVertex(uint vertex, int3 cell, int edge) {
    int3 start = cell + cornerDelta[edgeCorner[edge]];
    int3 axis = axisDelta[edgeAxis[edge]];
    int a = fieldIndex(start), b = fieldIndex(start + axis);
    float t = field(a) / (field(a) - field(b));
    float3 p = float3(start) + float3(axis) * t;
    float3 n = lerp(gradient(a), gradient(b), t);
    n *= rsqrt(dot(n, n) + 1e-12);
    float2 material = lerp(asfloat(Material.Load2(a * 8)), asfloat(Material.Load2(b * 8)), t);
    uint address = vertex * 44;
    Vertices.Store3(address, asuint(origin + p * stepSize));
    Vertices.Store3(address + 12, asuint(n));
    Vertices.Store2(address + 24, asuint(float2(material.y, -material.x)));
    Vertices.Store3(address + 32, asuint(sampleLight(p - n * .1)));
    if (isBite) {
        // Grid coordinates are positive, so their IEEE bits sort as unsigned ints.
        Arguments.InterlockedMin(16, asuint(p.x));
        Arguments.InterlockedMin(20, asuint(p.y));
        Arguments.InterlockedMin(24, asuint(p.z));
        Arguments.InterlockedMax(28, asuint(p.x));
        Arguments.InterlockedMax(32, asuint(p.z));
    }
}

[numthreads(256, 1, 1)]
void BuildMesh(uint id : SV_DispatchThreadID) {
    if (id >= cellCount) return;
    const uint sx = nx - 3, sy = ny - 3;
    int3 cell = int3(id % sx, (id / sx) % sy, id / (sx * sy)) + 1;
    uint cube = 0;
    [unroll] for (int c = 0; c < 8; ++c)
        cube |= (field(fieldIndex(cell + cornerDelta[c])) < 0) ? (1u << c) : 0;
    if (!edgeTable[cube]) return;

    uint count = vertexCount[cube];
    uint base;
    Arguments.InterlockedAdd(0, count, base);
    if (base + count > capacity) return; // FinalizeMesh rejects the whole result.
    [loop] for (uint v = 0; v < count; ++v) {
        uint corner = v % 3;
        uint index = v - corner + (corner == 0 ? 0 : 3 - corner);
        writeVertex(base + v, cell, triTable[cube * 16 + index]);
    }
}
