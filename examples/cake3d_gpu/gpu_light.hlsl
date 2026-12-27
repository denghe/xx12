#include "grid.h"

ByteAddressBuffer Field : register(t0);
ByteAddressBuffer Material : register(t1);
RWByteAddressBuffer Flux : register(u0);         // float3
RWByteAddressBuffer Coefficients : register(u1); // float3 incident, float3 weight; zero outside
cbuffer Sweep : register(b0) { uint parity; };

static const int offsets[] = {1, -1, fw, -fw, fs, -fs};
float field(int i) { return asfloat(Field.Load(i * 4)); }
bool inside(int3 p) {
    if (any(p < 1) || any(p >= int3(fw, fh, fw) - 1)) return false;
    return field(fieldIndex(3 * p)) <= .017;
}

float3 boundaryLight(int3 p) {
    int i = fieldIndex(p);
    float3 pos = origin + p * stepSize;
    float2 material = asfloat(Material.Load2(i * 8));
    float3 n = float3(field(i + 2) - field(i - 2), field(i + 2*nx) - field(i - 2*nx),
                      field(i + 2*stride) - field(i - 2*stride));
    n *= rsqrt(dot(n, n) + 1e-8);
    float key = max(0, dot(n, float3(-.807, .54, -.244)));
    float soft = max(0, dot(n, float3(.46, .52, .72)));
    float fill = max(0, dot(n, float3(.75, .42, -.51)));
    float base = .21 + .15 * n.y + .10 * max(0, -n.y);
    float visibility = 1;
    if (material.x < -.048) {
        for (int s = 1; s <= 6; ++s) {
            if (pos.y + .056 * s > 1.64) break;
            int index = i + fieldIndex(int3(floor(n * 3 + float3(-4.1, 2.8, -1.2) * s + .5)));
            if (index >= 0 && index < volumeCount && field(index) < -.025) {
                visibility = .13;
                break;
            }
        }
    }
    float angle = all(pos.xz == 0) ? 0 : atan2(pos.x, pos.z);
    float ao = (.57 + .43 * smoothstep(0, .38, pos.y)) * (.96 + .04 * cos(14 * angle))
               * (.89 + .11 * smoothstep(-.24, -.04, material.x));
    float skin = smoothstep(.03, -.045, material.y);
    float honey = 1 - .30 * skin, transmission = 1 - .84 * skin;
    float radiance = key * 1.51 * visibility + soft * .235 + base;
    return ao * (radiance * float3(1, .955, .89) + fill * float3(.82, .55, .3) + float3(.16, .11, .05))
           * float3(honey, .33 * honey + .67 * transmission, transmission);
}

[numthreads(128, 1, 1)]
void InitLight(uint id : SV_DispatchThreadID) {
    if (id >= fluxCount) return;
    int3 p = int3(id % fw, (id / fw) % fh, id / fs);
    float3 light = 0, weight = 0, incident = 0;
    if (inside(p)) {
        int faces = 6;
        [unroll] for (uint axis = 0; axis < 3; ++axis) {
            int3 d = int3(axis == 0, axis == 1, axis == 2);
            faces -= int(inside(p + d)) + int(inside(p - d));
        }
        if (faces > 0) light = boundaryLight(3 * p);
        float3 ratio = (3 * stepSize) / float3(.187, .118, .070);
        float3 boundary = faces * .84 * ratio;
        weight = 1 / (6 - faces + boundary + ratio * ratio);
        incident = light * boundary;
    }
    Flux.Store3(id * 12, asuint(light * .5));
    Coefficients.Store3(id * 24, asuint(incident));
    Coefficients.Store3(id * 24 + 12, asuint(weight));
}

// The 63 x 30 plane has odd row stride and even plane stride. Flip the
// checkerboard on odd Z slices so all six neighbors have the opposite color.
[numthreads(128, 1, 1)]
void Diffuse(uint tid : SV_DispatchThreadID) {
    uint id = tid * 2 + (parity ^ ((tid * 2 / fs) & 1));
    if (id >= fluxCount) return;
    float3 weight = asfloat(Coefficients.Load3(id * 24 + 12));
    if (weight.x == 0) return;
    float3 sum = 0;
    [unroll] for (int i = 0; i < 6; ++i) sum += asfloat(Flux.Load3((id + offsets[i]) * 12));
    float3 target = (sum + asfloat(Coefficients.Load3(id * 24))) * weight;
    float3 previous = asfloat(Flux.Load3(id * 12));
    Flux.Store3(id * 12, asuint(lerp(previous, target, 1.24)));
}

[numthreads(128, 1, 1)]
void ExtendLight(uint id : SV_DispatchThreadID) {
    const uint margin = fs + fw + 1;
    if (id < margin || id >= fluxCount - margin || Coefficients.Load(id * 24 + 12)) return;
    float3 sum = 0;
    uint neighbors = 0;
    [unroll] for (int i = 0; i < 6; ++i) {
        uint j = id + offsets[i];
        if (Coefficients.Load(j * 24 + 12)) {
            sum += asfloat(Flux.Load3(j * 12));
            ++neighbors;
        }
    }
    if (neighbors) Flux.Store3(id * 12, asuint(sum / neighbors));
}
