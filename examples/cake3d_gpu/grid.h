// Shared by the dispatch code and DXC. X is contiguous, Y points up.
#ifdef __cplusplus
#pragma once
namespace cake::grid {
#endif
static const int nx = 187, ny = 89, stride = nx * ny, volumeCount = stride * nx;
static const int cellCount = (nx - 3) * (ny - 3) * (nx - 3);
static const float stepSize = 0.02f, x0 = -1.86f, y0 = -0.08f;
static const int fw = 1 + (nx - 1) / 3, fh = 1 + (ny - 1) / 3;
static const int fs = fw * fh, fluxCount = fs * fw;
static const int bodyCapacity = 1500000, biteCapacity = 300000;
#ifdef __cplusplus
}
#else
static const float3 origin = float3(x0, y0, x0);
int3 gridPoint(uint id) { return int3(id % nx, (id / nx) % ny, id / stride); }
int fieldIndex(int3 p) { return p.x + p.y * nx + p.z * stride; }
int fluxIndex(int3 p) { return p.x + p.y * fw + p.z * fs; }
float smoothMax(float a, float b, float k) {
    float v = max(0, k - abs(a - b));
    return max(a, b) + v * v * 0.25 / k;
}
#endif
