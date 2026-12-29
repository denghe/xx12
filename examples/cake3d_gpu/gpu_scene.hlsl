// Runtime mesh generation for cake3d_gpu. Every prop is expanded once at startup
// from the small recipe blob embedded in resource 101. Formulas mirror
// examples/cake3d/geometry.cpp; keep the two in sync if the scene changes.
#include "gpu_tables.hlsli"

cbuffer Job : register(b0) {
    uint jobVertexCount;
    uint jobIndexCount;
    uint param0;
    uint param1;
};

ByteAddressBuffer Descriptors : register(t0);
ByteAddressBuffer Points : register(t1);
RWByteAddressBuffer Vertices : register(u0);
RWByteAddressBuffer Indices : register(u1);

static const float PI = 3.14159265358979323846f;
static const float TAU = 6.28318530717958647692f;

struct Vtx {
    float3 position;
    float3 normal;
    float2 uv;
    float3 color;
};

void storeVertex(uint index, float3 position, float3 normal, float2 uv, float3 color) {
    uint address = index * 44;
    Vertices.Store3(address, asuint(position));
    Vertices.Store3(address + 12, asuint(normal));
    Vertices.Store2(address + 24, asuint(uv));
    Vertices.Store3(address + 32, asuint(color));
}
void storeIndex(uint index, uint value) { Indices.Store(index * 4, value); }

float length3(float3 v) { return sqrt(dot(v, v)); }
float3 normalize3(float3 v) {
    float l = dot(v, v);
    return l > 0.0f ? v * rsqrt(l) : float3(0, 0, 0);
}

// Rotation and Transform mirror the helpers in geometry.h.
struct Rot {
    float3 x, y, z;
};
Rot makeRot(float3 x, float3 y, float3 z) { Rot r; r.x = x; r.y = y; r.z = z; return r; }
float3 applyRot(Rot r, float3 p) { return r.x * p.x + r.y * p.y + r.z * p.z; }
Rot rotX(float a) {
    float c = cos(a), s = sin(a);
    return makeRot(float3(1, 0, 0), float3(0, c, s), float3(0, -s, c));
}
Rot rotY(float a) {
    float c = cos(a), s = sin(a);
    return makeRot(float3(c, 0, -s), float3(0, 1, 0), float3(s, 0, c));
}
Rot rotZ(float a) {
    float c = cos(a), s = sin(a);
    return makeRot(float3(c, s, 0), float3(-s, c, 0), float3(0, 0, 1));
}
Rot rotFromUp(float3 d) {
    if (d.y <= -1.0f) return rotX(PI);
    float k = 1.0f / (1.0f + d.y);
    return makeRot(float3(1.0f - d.x * d.x * k, -d.x, -d.x * d.z * k), d,
               float3(-d.x * d.z * k, -d.z, 1.0f - d.z * d.z * k));
}
Rot mulRot(Rot a, Rot b) { return makeRot(applyRot(a, b.x), applyRot(a, b.y), applyRot(a, b.z)); }

// ---- AddSurface-compatible grid helpers ------------------------------------

static const uint SK_Caramel = 0, SK_SpoonBowl = 1, SK_SpoonHandle = 2, SK_Leaves = 3, SK_Linen = 4, SK_Desk = 5;

uint surfaceIndex(uint k, uint cols, uint rows, bool flip) {
    uint cell = k / 6, corner = k % 6;
    uint cj = cell / cols + 1, ci = cell % cols + 1;
    uint id = cj * (cols + 1) + ci;
    uint above = id - (cols + 1), left = id - 1, diagonal = above - 1;
    if (flip) {
        if (corner == 0 || corner == 3) return diagonal;
        if (corner == 1) return left;
        if (corner == 2 || corner == 4) return id;
        return above;
    }
    if (corner == 0 || corner == 3) return diagonal;
    if (corner == 1) return above;
    if (corner == 2 || corner == 4) return id;
    return left;
}

static const float2 plateProfile[43] = {
    float2(0.0001, -0.21), float2(1.5, -0.21), float2(1.62, -0.212), float2(1.67, -0.221),
    float2(1.71, -0.245), float2(1.75, -0.265), float2(1.86, -0.265), float2(1.896, -0.255),
    float2(1.91, -0.215), float2(1.94, -0.18), float2(2.05, -0.158), float2(2.37, -0.137),
    float2(2.53, -0.114), float2(2.7, -0.067), float2(2.88, 0.012), float2(3.09, 0.085),
    float2(3.28, 0.139), float2(3.44, 0.172), float2(3.55, 0.19), float2(3.586, 0.205),
    float2(3.611, 0.22), float2(3.619, 0.241), float2(3.616, 0.26), float2(3.605, 0.273),
    float2(3.58, 0.279), float2(3.54, 0.28), float2(3.49, 0.276), float2(3.42, 0.27),
    float2(3.35, 0.262), float2(3.25, 0.246), float2(3.11, 0.217), float2(2.99, 0.184),
    float2(2.86, 0.145), float2(2.76, 0.105), float2(2.67, 0.073), float2(2.58, 0.043),
    float2(2.49, 0.023), float2(2.39, 0.012), float2(2.25, 0.004), float2(2.15, 0.002),
    float2(1.89, 0.0001), float2(1.65, 0), float2(0.0001, 0)
};

static const float caramelRadii[27] = {
    0.01, 1.28, 1.47, 1.55, 1.58, 1.61, 1.65, 1.7, 1.78, 1.88, 1.96, 2.01, 2.046, 2.079,
    2.105, 2.13, 2.149, 2.168, 2.184, 2.196, 2.207, 2.217, 2.226, 2.233, 2.237, 2.240, 2.242
};

static const float3 spoonHandleControl[13] = {
    float3(0.57, 0.184, 0.093), float3(0.705, 0.23, 0.081), float3(0.82, 0.256, 0.066),
    float3(1.02, 0.288, 0.057), float3(1.33, 0.312, 0.061), float3(1.85, 0.32, 0.072),
    float3(2.39, 0.314, 0.095), float3(2.87, 0.293, 0.13), float3(3.26, 0.27, 0.173),
    float3(3.51, 0.253, 0.19), float3(3.66, 0.246, 0.159), float3(3.75, 0.244, 0.103),
    float3(3.78, 0.243, 0.008)
};

static const float4 leafOriginLength[4] = {
    float4(-0.063, 0.014, -0.058, 0.83), float4(-0.075, 0.012, -0.087, 0.69),
    float4(0.075, 0.018, -0.090, 0.667), float4(-0.067, 0.01, -0.073, 0.70)
};
static const float4 leafShape[4] = {
    float4(0.224, 3.40, 0.167, -0.56), float4(0.184, 4.33, 0.437, -0.42),
    float4(0.22, 5.43, 0.313, -0.42), float4(0.19, 2.82, 0.082, 0.29)
};

float3 linenBasePos(uint layer) {
    const float3 basePos = float3(-3.11f, -0.218f, 0.68f);
    float3 offsetPos = float3((float(layer) - 1.0f) * 0.065f, float(layer) * 0.027f, -float(layer) * 0.18f);
    Rot baseRot = rotY(-0.476f);
    float3 p = basePos + applyRot(baseRot, offsetPos);
    return p;
}
Rot linenRotation(uint layer) {
    Rot baseRot = rotY(-0.476f);
    Rot offRot = rotY((float(layer) - 1.0f) * 0.034f);
    return mulRot(baseRot, offRot);
}

float2 spoonPath(uint j) {
    if (j <= 40) {
        float i = float(j);
        float t = max(0.001f, sin(PI * 0.491f * i / 40.0f));
        return float2(t, 0.206f * (0.81f * t * t + 0.19f * pow(t, 6.0f)));
    }
    if (j <= 45) {
        static const float2 extra[5] = {
            float2(1.003, 0.208), float2(1.012, 0.208), float2(1.019, 0.204), float2(1.021, 0.2),
            float2(1.021, 0.193)
        };
        return extra[j - 41];
    }
    float i = float(40 - int(j - 46));
    float t = max(0.001f, sin(PI * 0.49f * i / 40.0f));
    return float2(t * 1.021f, 0.211f * (0.81f * t * t + 0.19f * pow(t, 6.0f)) - 0.022f);
}

float3 sampleHandleCurve(float t) {
    const int count = 13;
    float segment = t * float(count - 1);
    int index = min(int(segment), count - 2);
    float3 previous, start, end, next;
    int i0 = index - 1, i1 = index, i2 = index + 1, i3 = index + 2;
    if (i0 < 0) previous = spoonHandleControl[0] * 2.0f - spoonHandleControl[1];
    else previous = spoonHandleControl[i0];
    if (i1 < 0) start = spoonHandleControl[0] * 2.0f - spoonHandleControl[1];
    else if (i1 >= count) start = spoonHandleControl[count - 1] * 2.0f - spoonHandleControl[count - 2];
    else start = spoonHandleControl[i1];
    if (i2 < 0) end = spoonHandleControl[0] * 2.0f - spoonHandleControl[1];
    else if (i2 >= count) end = spoonHandleControl[count - 1] * 2.0f - spoonHandleControl[count - 2];
    else end = spoonHandleControl[i2];
    if (i3 < 0) next = spoonHandleControl[0] * 2.0f - spoonHandleControl[1];
    else if (i3 >= count) next = spoonHandleControl[count - 1] * 2.0f - spoonHandleControl[count - 2];
    else next = spoonHandleControl[i3];
    float before = sqrt(length3(start - previous));
    float span = sqrt(length3(end - start));
    float after = sqrt(length3(next - end));
    float3 startTangent =
        ((start - previous) * (1.0f / before) - (end - previous) * (1.0f / (before + span)) +
         (end - start) * (1.0f / span)) * span;
    float3 endTangent =
        ((end - start) * (1.0f / span) - (next - start) * (1.0f / (span + after)) +
         (next - end) * (1.0f / after)) * span;
    float fraction = segment - float(index);
    float f2 = fraction * fraction, f3 = f2 * fraction;
    return start + startTangent * fraction + ((end - start) * 3.0f - startTangent * 2.0f - endTangent) * f2 +
           ((start - end) * 2.0f + startTangent + endTangent) * f3;
}

void surfaceShape(uint kind, out uint cols, out uint rows, out bool flip) {
    if (kind == SK_Caramel) { cols = 384; rows = 26; flip = true; }
    else if (kind == SK_SpoonBowl) { cols = 144; rows = 86; flip = false; }
    else if (kind == SK_SpoonHandle) { cols = 56; rows = 128; flip = false; }
    else if (kind == SK_Leaves) { cols = 18; rows = 72; flip = false; }
    else if (kind == SK_Linen) { cols = 104; rows = 60; flip = true; }
    else { cols = 1; rows = 1; flip = true; }
}

float3 surfacePos(uint kind, uint local, uint extra) {
    uint cols, rows;
    bool flip;
    surfaceShape(kind, cols, rows, flip);
    uint i = local % (cols + 1), j = local / (cols + 1);
    float s = float(i) / float(cols), t = float(j) / float(rows);
    if (kind == SK_Caramel) {
        const float poolRadius = 2.242f;
        uint rowsCount = 26;
        float angle = TAU * s;
        float edgeRadius = poolRadius + 0.029f * cos(3.0f * angle - 0.45f) + 0.017f * sin(angle * 5.0f + 1.0f) +
                           0.008f * sin(9.0f * angle) + 0.008f * cos(13.0f * angle) + 0.008f * sin(2.0f * angle);
        float radiusBase = caramelRadii[j];
        float radius = radiusBase * edgeRadius / poolRadius;
        float edgeDistance = edgeRadius - radius;
        float y = 0.038f + 0.0035f * sin(angle * 6.0f + radius * 5.0f) -
                  0.0285f * exp(-max(0.0f, edgeDistance) * 70.0f) + 0.004f * sin(3.0f * angle + 0.4f);
        if (j == rowsCount) y = 0.004f;
        return float3(sin(angle) * radius, y, cos(angle) * radius);
    }
    if (kind == SK_SpoonBowl) {
        float2 path = spoonPath(j);
        float radius = path.x, height = path.y;
        float angle = s * TAU;
        float x = radius * cos(angle);
        float sine = sin(angle);
        return float3(0.705f * x,
                      height + 0.037f * x - 0.03f * (1.0f - x * x) * (sine * sine) * radius * radius,
                      0.461f * sine * radius * (1.0f - 0.145f * x));
    }
    if (kind == SK_SpoonHandle) {
        float3 sample = sampleHandleCurve(t);
        float sine = sin(TAU * s), cosine = cos(TAU * s);
        float zSign = sine < 0.0f ? -1.0f : 1.0f;
        float ySign = cosine < 0.0f ? -1.0f : 1.0f;
        float z = sample.z * zSign * pow(abs(sine), 0.83f);
        float tc = (t - 0.857f) / 0.16f;
        float thickness = 0.025f * (0.92f + 0.28f * exp(-(tc * tc)));
        float rim = (abs(sine) - 0.84f) * 19.0f;
        float y = sample.y + thickness * ySign * pow(abs(cosine), 0.74f) - 0.008f * sine * sine +
                  0.003f * exp(-(rim * rim));
        return float3(sample.x, y, z);
    }
    if (kind == SK_Leaves) {
        float4 ol = leafOriginLength[extra];
        float4 sh = leafShape[extra];
        float width = sh.x, angle = sh.y, lift = sh.z, lean = sh.w;
        float v = (s - 0.5f) * 2.0f;
        float leafWidth = pow(max(0.0001f, sin(t * PI)), 0.78f) * width * (1.0f - 0.33f * t);
        float offset = leafWidth * v * (1.0f + 0.054f * (abs(fmod(t * 18.0f, 1.0f) - 0.5f) * 4.0f - 1.0f));
        float bend = 0.18f * ol.w * sin(t * PI) + t * lift + 0.025f * sin(t * 9.0f) * v;
        float side = 0.097f * abs(v) * sin(t * PI) - 0.035f * v * v * sin(t * PI) + 0.018f * abs(v) * sin(15.0f * t);
        float along = t * ol.w;
        float across = offset + 0.046f * sin(t * 4.0f);
        return float3(cos(angle) * along - sin(angle) * across + ol.x, bend + side + offset * lean + ol.y,
                      sin(angle) * along + cos(angle) * across + ol.z);
    }
    if (kind == SK_Linen) {
        uint layerIndex = extra;
        float z = (t - 0.5f) * 10.7f, x = (s - 0.5f) * 2.74f;
        float u = x + 0.12f * sin(z * 0.62f);
        float y = 0.033f * sin(6.0f * u + z * 0.83f) + 0.035f * sin(11.0f * u + z * 0.58f) +
                  0.016f * cos(18.0f * u - 0.6f * z) + 0.005f * cos(29.0f * u + 0.69f * z);
        float e1 = 4.0f * (u + 0.43f), e2 = 14.0f * (x - 1.23f);
        y += 0.124f * exp(-e1 * e1) + 0.029f * exp(-e2 * e2);
        y += 0.009f * abs(x) + 0.015f * sin(2.0f * z + 3.0f * x);
        float3 localPos = float3(x, y, z);
        Rot rot = linenRotation(layerIndex);
        return linenBasePos(layerIndex) + applyRot(rot, localPos);
    }
    // Desk quad.
    return float3((s - 0.5f) * 95.0f, -0.28f, (t - 0.5f) * 95.0f);
}

float3 surfaceNormal(uint kind, uint local, uint extra) {
    uint cols, rows;
    bool flip;
    surfaceShape(kind, cols, rows, flip);
    uint i = local % (cols + 1), j = local / (cols + 1);
    uint cjMin = j == 0 ? 1 : j;
    uint cjMax = j == rows ? rows : min(rows, j + 1);
    uint ciMin = i == 0 ? 1 : i;
    uint ciMax = i == cols ? cols : min(cols, i + 1);
    float3 acc = float3(0, 0, 0);
    for (uint cj = cjMin; cj <= cjMax; ++cj) {
        for (uint ci = ciMin; ci <= ciMax; ++ci) {
            uint stride = cols + 1;
            uint diagId = (cj - 1) * stride + (ci - 1);
            uint aboveId = (cj - 1) * stride + ci;
            uint leftId = cj * stride + (ci - 1);
            uint idId = cj * stride + ci;
            float3 pDiag = surfacePos(kind, diagId, extra);
            float3 pAbove = surfacePos(kind, aboveId, extra);
            float3 pLeft = surfacePos(kind, leftId, extra);
            float3 pId = surfacePos(kind, idId, extra);
            // Triangle order matches AddSurface / AddQuad.
            for (uint tr = 0; tr < 2; ++tr) {
                uint a, b, c;
                if (!flip) {
                    if (tr == 0) { a = diagId; b = aboveId; c = idId; }
                    else { a = diagId; b = idId; c = leftId; }
                } else {
                    if (tr == 0) { a = diagId; b = leftId; c = idId; }
                    else { a = diagId; b = idId; c = aboveId; }
                }
                if (local == a || local == b || local == c) {
                    float3 pa = surfacePos(kind, a, extra);
                    float3 pb = surfacePos(kind, b, extra);
                    float3 pc = surfacePos(kind, c, extra);
                    acc += cross(pb - pa, pc - pa);
                }
            }
        }
    }
    return normalize3(acc);
}

// ---- AddSphere-compatible helpers -----------------------------------------

uint sphereIndex(uint k, uint columns, uint rows) {
    uint stride = columns + 1;
    uint tri = k / 3, corner = k % 3;
    uint row1Tris = columns;
    uint middleTris = (rows > 2 ? rows - 2 : 0) * columns * 2;
    uint j, i;
    uint kind; // 0 = (above, diagonal, id), 1 = (diagonal, left, id)
    if (tri < row1Tris) {
        j = 1; i = tri + 1; kind = 1;
    } else if (tri < row1Tris + middleTris) {
        uint r = tri - row1Tris;
        j = 2 + r / (columns * 2);
        i = (r % (columns * 2)) / 2 + 1;
        kind = r % 2;
    } else {
        uint r = tri - row1Tris - middleTris;
        j = rows; i = r + 1; kind = 0;
    }
    uint id = j * stride + i;
    uint above = id - stride, left = id - 1, diagonal = above - 1;
    if (kind == 0) {
        if (corner == 0) return above;
        if (corner == 1) return diagonal;
        return id;
    }
    if (corner == 0) return diagonal;
    if (corner == 1) return left;
    return id;
}

void sphereVertex(uint local, uint columns, uint rows, float3 center, float radius, float3 color,
                  float verticalScale, out float3 position, out float3 normal, out float2 uv) {
    uint stride = columns + 1;
    uint j = local / stride, i = local % stride;
    float s = float(i) / float(columns), t = float(j) / float(rows);
    float3 radial = float3(-cos(TAU * s) * sin(PI * t), cos(PI * t) * verticalScale, sin(TAU * s) * sin(PI * t));
    position = center + radial * radius;
    normal = radial;
    uv = float2(s, 1.0f - t);
}

// ---- AddCylinder helpers ---------------------------------------------------

Vtx makeCylinderVertex(uint k, float3 start, float3 end, float radius, float3 color, float taper) {
    Vtx v;
    v.uv = float2(0, 0);
    v.color = color;
    float3 axis = end - start;
    float3 unit = normalize3(axis);
    float len = length3(axis);
    Rot rot = rotFromUp(unit);
    if (k < 14) {
        uint j = k / 7, i = k % 7;
        float s = float(i) / 6.0f, t = float(j);
        float3 radial = applyRot(rot, float3(sin(TAU * s), 0, cos(TAU * s)));
        v.position = start + axis * t + radial * (radius * lerp(1.0f, taper, t));
        // AddSurface({.generateNormals = false}) stores this skewed normal unnormalized.
        v.normal = radial + unit * (radius * (1.0f - taper) / len);
        v.uv = float2(s, t);
        return v;
    }
    if (k < 22) {
        uint local = k - 14;
        float3 n = rot.y * -1.0f;
        if (local == 0) {
            v.position = start;
            v.normal = n;
            return v;
        }
        uint i = local - 1;
        float angle = -TAU * float(i) / 6.0f;
        v.position = start + applyRot(rot, float3(sin(angle) * radius, 0, cos(angle) * radius));
        v.normal = n;
        return v;
    }
    uint local = k - 22;
    float3 n = rot.y;
    if (local == 0) {
        v.position = end;
        v.normal = n;
        return v;
    }
    uint i = local - 1;
    float angle = TAU * float(i) / 6.0f;
    v.position = end + applyRot(rot, float3(sin(angle) * (radius * taper), 0, cos(angle) * (radius * taper)));
    v.normal = n;
    return v;
}

uint cylinderIndexLocal(uint k, bool tapered) {
    if (k < 36) return surfaceIndex(k, 6, 1, false);
    if (k < 54) {
        uint kk = k - 36;
        uint i = kk / 3 + 1;
        uint corner = kk % 3;
        if (corner == 0) return 14;
        if (corner == 1) return 14 + i;
        return 14 + i + 1;
    }
    uint kk = k - 54;
    uint i = kk / 3 + 1;
    uint corner = kk % 3;
    if (corner == 0) return 22;
    if (corner == 1) return 22 + i;
    return 22 + i + 1;
}

// ---- Random (same 32-bit LCG as examples/cake3d/geometry.cpp) --------------

float rng01(inout uint state) {
    state = state * 1664525u + 1013904223u;
    return float(state) / 4294967296.0f;
}
float rngRange(inout uint state, float a, float b) { return a + rng01(state) * (b - a); }

// ==== Per-prop entry points =================================================

[numthreads(256, 1, 1)] void PlateCS(uint id : SV_DispatchThreadID) {
    if (id < jobVertexCount) {
        uint i = id / 43, j = id % 43;
        float angle = TAU * float(i) / 384.0f;
        float2 cur = plateProfile[j];
        float2 prev = plateProfile[max(0, int(j) - 1)];
        float2 next = plateProfile[min(42, int(j) + 1)];
        float dr = next.x - prev.x, dy = next.y - prev.y;
        float3 normal = normalize3(float3(dy * sin(angle), -dr, dy * cos(angle)));
        float3 pos = float3(cur.x * sin(angle), cur.y, cur.x * cos(angle));
        storeVertex(id, pos, normal, float2(0, 0), float3(0, 0, 0));
        return;
    }
    uint k = id - jobVertexCount;
    uint cell = k / 6, corner = k % 6;
    uint i = cell / 42 + 1, j = cell % 42 + 1;
    uint vid = i * 43 + j;
    uint idx;
    if (corner == 0 || corner == 3) idx = vid - 1;
    else if (corner == 1) idx = vid;
    else if (corner == 2 || corner == 4) idx = vid - 43;
    else idx = vid - 44;
    storeIndex(k, idx);
}

[numthreads(256, 1, 1)] void CaramelCS(uint id : SV_DispatchThreadID) {
    const uint cols = 384, rows = 26;
    if (id < jobVertexCount) {
        uint i = id % (cols + 1), j = id / (cols + 1);
        float s = float(i) / float(cols), t = float(j) / float(rows);
        float angle = TAU * s;
        const float poolRadius = 2.242f;
        float edgeRadius = poolRadius + 0.029f * cos(3.0f * angle - 0.45f) + 0.017f * sin(angle * 5.0f + 1.0f) +
                           0.008f * sin(9.0f * angle) + 0.008f * cos(13.0f * angle) + 0.008f * sin(2.0f * angle);
        float radius = caramelRadii[j] * edgeRadius / poolRadius;
        float edgeDistance = edgeRadius - radius;
        float y = 0.038f + 0.0035f * sin(angle * 6.0f + radius * 5.0f) -
                  0.0285f * exp(-max(0.0f, edgeDistance) * 70.0f) + 0.004f * sin(3.0f * angle + 0.4f);
        if (j == rows) y = 0.004f;
        float3 pos = float3(sin(angle) * radius, y, cos(angle) * radius);
        float3 nrm = surfaceNormal(SK_Caramel, id, 0);
        storeVertex(id, pos, nrm, float2(edgeDistance, t), float3(0, 0, 0));
        return;
    }
    uint k = id - jobVertexCount;
    storeIndex(k, surfaceIndex(k, cols, rows, true));
}

[numthreads(256, 1, 1)] void SpoonCS(uint id : SV_DispatchThreadID) {
    const uint bowlVerts = 12615, bowlIndices = 74304;
    if (id < jobVertexCount) {
        if (id < bowlVerts) {
            float3 pos = surfacePos(SK_SpoonBowl, id, 0);
            float3 nrm = surfaceNormal(SK_SpoonBowl, id, 0);
            storeVertex(id, pos, nrm, float2(0, 0), float3(0, 0, 0));
        } else {
            uint local = id - bowlVerts;
            float3 pos = surfacePos(SK_SpoonHandle, local, 0);
            float3 nrm = surfaceNormal(SK_SpoonHandle, local, 0);
            storeVertex(id, pos, nrm, float2(0, 0), float3(0, 0, 0));
        }
        return;
    }
    uint k = id - jobVertexCount;
    uint idx;
    if (k < bowlIndices) idx = surfaceIndex(k, 144, 86, false);
    else idx = bowlVerts + surfaceIndex(k - bowlIndices, 56, 128, false);
    storeIndex(k, idx);
}

[numthreads(256, 1, 1)] void LinenCS(uint id : SV_DispatchThreadID) {
    const uint cols = 104, rows = 60, perLayerV = 6405, perLayerI = 37440;
    if (id < jobVertexCount) {
        uint layer = id / perLayerV;
        uint local = id % perLayerV;
        uint i = local % (cols + 1), j = local / (cols + 1);
        float s = float(i) / float(cols), t = float(j) / float(rows);
        float z = (t - 0.5f) * 10.7f, x = (s - 0.5f) * 2.74f;
        float u = x + 0.12f * sin(z * 0.62f);
        float y = 0.033f * sin(6.0f * u + z * 0.83f) + 0.035f * sin(11.0f * u + z * 0.58f) +
                  0.016f * cos(18.0f * u - 0.6f * z) + 0.005f * cos(29.0f * u + 0.69f * z);
        float e1 = 4.0f * (u + 0.43f), e2 = 14.0f * (x - 1.23f);
        y += 0.124f * exp(-e1 * e1) + 0.029f * exp(-e2 * e2);
        y += 0.009f * abs(x) + 0.015f * sin(2.0f * z + 3.0f * x);
        float3 localPos = float3(x, y, z);
        float3 pos = linenBasePos(layer) + applyRot(linenRotation(layer), localPos);
        float3 nrm = surfaceNormal(SK_Linen, local, layer);
        storeVertex(id, pos, nrm, float2(s, t), localPos);
        return;
    }
    uint k = id - jobVertexCount;
    uint layer = k / perLayerI;
    uint localK = k % perLayerI;
    storeIndex(k, layer * perLayerV + surfaceIndex(localK, cols, rows, true));
}

[numthreads(256, 1, 1)] void LeavesCS(uint id : SV_DispatchThreadID) {
    const uint cols = 18, rows = 72, perLeafV = 1387, perLeafI = 7776;
    if (id < jobVertexCount) {
        uint leaf = id / perLeafV;
        uint local = id % perLeafV;
        uint i = local % (cols + 1), j = local / (cols + 1);
        float s = float(i) / float(cols), t = float(j) / float(rows);
        float v = (s - 0.5f) * 2.0f;
        float3 pos = surfacePos(SK_Leaves, local, leaf);
        float3 nrm = surfaceNormal(SK_Leaves, local, leaf);
        storeVertex(id, pos, nrm, float2(v, t), float3(0, 0, 0));
        return;
    }
    uint k = id - jobVertexCount;
    uint leaf = k / perLeafI;
    uint localK = k % perLeafI;
    storeIndex(k, leaf * perLeafV + surfaceIndex(localK, cols, rows, false));
}

[numthreads(256, 1, 1)] void SkyCS(uint id : SV_DispatchThreadID) {
    const uint cols = 48, rows = 32, stride = cols + 1;
    if (id < jobVertexCount) {
        float3 pos, nrm;
        float2 uv;
        sphereVertex(id, cols, rows, float3(0, 0, 0), 49.0f, float3(0, 0, 0), 1.0f, pos, nrm, uv);
        storeVertex(id, pos, nrm, uv, float3(0, 0, 0));
        return;
    }
    uint k = id - jobVertexCount;
    storeIndex(k, sphereIndex(k, cols, rows));
}

[numthreads(256, 1, 1)] void DeskCS(uint id : SV_DispatchThreadID) {
    if (id < jobVertexCount) {
        uint i = id % 2, j = id / 2;
        float s = float(i), t = float(j);
        float3 pos = float3((s - 0.5f) * 95.0f, -0.28f, (t - 0.5f) * 95.0f);
        float3 nrm = surfaceNormal(SK_Desk, id, 0);
        storeVertex(id, pos, nrm, float2(0, 0), float3(0, 0, 0));
        return;
    }
    uint k = id - jobVertexCount;
    storeIndex(k, surfaceIndex(k, 1, 1, true));
}

static const float3 berryCenters[3] = {
    float3(-0.203, 0.206, 0.037), float3(0.19, 0.183, 0.048), float3(-0.047, 0.302, -0.183)
};
static const float berryRadii[3] = {0.203, 0.185, 0.184};
static const float3 berryTips[3] = {
    float3(-0.22, 0.88, 0.44), float3(0.56, 0.51, 0.63), float3(0.12, 0.88, 0.44)
};

[numthreads(256, 1, 1)] void BerriesCS(uint id : SV_DispatchThreadID) {
    const uint cols = 56, rows = 44, perV = 2565, perI = 14448;
    if (id < jobVertexCount) {
        uint berry = id / perV;
        uint local = id % perV;
        float4 color = asfloat(Descriptors.Load4(berry * 16));
        float3 pos, nrm;
        float2 uv;
        sphereVertex(local, cols, rows, berryCenters[berry], berryRadii[berry], color.xyz, 0.963f, pos, nrm, uv);
        storeVertex(id, pos, nrm, uv, color.xyz);
        return;
    }
    uint k = id - jobVertexCount;
    uint berry = k / perI;
    uint localK = k % perI;
    storeIndex(k, berry * perV + sphereIndex(localK, cols, rows));
}

float3 berryCalyxCenter(uint berry) {
    return berryCenters[berry] + normalize3(berryTips[berry]) * (berryRadii[berry] * 0.925f);
}

[numthreads(64, 1, 1)] void CalyxCS(uint tid : SV_GroupThreadID, uint gid : SV_GroupID) {
    // 3 berries * (1 sphere + 5 tapered-off calyx spikes) = 18 primitives.
    uint berry = gid / 6, slot = gid % 6;
    uint berryVBase = berry * 198, berryIBase = berry * 630;
    if (slot == 0) {
        float3 tip = normalize3(berryTips[berry]);
        Rot rot = rotFromUp(tip);
        float3 center = berryCalyxCenter(berry);
        float3 sphereCenter = center + applyRot(rot, float3(0, 0.006f, 0));
        const uint cols = 10, rows = 7, perV = 88, perI = 360;
        for (uint k = tid; k < perV; k += 64) {
            float3 pos, nrm;
            float2 uv;
            sphereVertex(k, cols, rows, sphereCenter, 0.026f, float3(0, 0, 0), 1.0f, pos, nrm, uv);
            storeVertex(berryVBase + k, pos, nrm, uv, float3(0, 0, 0));
        }
        for (uint k = tid; k < perI; k += 64) {
            storeIndex(berryIBase + k, berryVBase + sphereIndex(k, cols, rows));
        }
        return;
    }
    uint ci = slot - 1;
    float angle = TAU * float(ci) / 5.0f;
    float3 center = berryCalyxCenter(berry);
    Rot rot = rotFromUp(normalize3(berryTips[berry]));
    float3 base = center + applyRot(rot, float3(0.025f * cos(angle), 0.012f, 0.025f * sin(angle)));
    float3 offset = applyRot(rot, normalize3(float3(cos(angle), 0.49f, sin(angle)))) * 0.023f;
    float3 start = base - offset, end = base + offset;
    uint vBase = berryVBase + 88 + ci * 22, iBase = berryIBase + 360 + ci * 54;
    for (uint k = tid; k < 22; k += 64) {
        Vtx v = makeCylinderVertex(k, start, end, 0.013f, float3(0, 0, 0), 0.0f);
        storeVertex(vBase + k, v.position, v.normal, v.uv, v.color);
    }
    for (uint k = tid; k < 54; k += 64) {
        storeIndex(iBase + k, vBase + cylinderIndexLocal(k, false));
    }
}

[numthreads(256, 1, 1)] void SugarCS(uint id : SV_DispatchThreadID) {
    if (id < jobVertexCount) {
        uint crystal = id / 60, local = id % 60;
        uint face = local / 3;
        float4 da = asfloat(Descriptors.Load4(crystal * 32));
        float4 db = asfloat(Descriptors.Load4(crystal * 32 + 16));
        float3 position = da.xyz;
        float radius = da.w;
        float3 angles = db.xyz;
        float yScale = db.w;
        float3 scale = float3(radius, yScale, radius * 0.87f);
        Rot rx = rotX(angles.x), ry = rotY(angles.y), rz = rotZ(angles.z);
        int i0 = icosahedronIndices[face * 3 + 0], i1 = icosahedronIndices[face * 3 + 1],
            i2 = icosahedronIndices[face * 3 + 2];
        float3 a = icosahedron[i0], b = icosahedron[i1], c = icosahedron[i2];
        float3 faceNormal = normalize3(cross(b - a, c - a));
        uint shapeIndex = icosahedronIndices[local];
        float3 sv = icosahedron[shapeIndex];
        float3 scaled = sv * scale;
        float3 mapped = applyRot(rx, applyRot(ry, applyRot(rz, scaled)));
        float3 normalScaled = faceNormal * scale;
        float3 normal = normalize3(applyRot(rx, applyRot(ry, applyRot(rz, normalScaled))));
        storeVertex(id, position + mapped, normal, float2(0, 0), sv);
        return;
    }
    uint k = id - jobVertexCount;
    uint crystal = k / 60, local = k % 60;
    storeIndex(k, crystal * 60 + local);
}

[numthreads(256, 1, 1)] void GoldCS(uint id : SV_DispatchThreadID) {
    const uint perCrystal = 108; // 36 dodecahedron faces * 3 corners
    if (id < jobVertexCount) {
        uint crystal = id / perCrystal, local = id % perCrystal;
        uint face = local / 3;
        float4 da = asfloat(Descriptors.Load4(crystal * 32));
        float4 db = asfloat(Descriptors.Load4(crystal * 32 + 16));
        float3 position = da.xyz;
        float angle = da.w;
        float3 scale = db.xyz;
        Rot ry = rotY(angle);
        int i0 = dodecahedronIndices[face * 3 + 0], i1 = dodecahedronIndices[face * 3 + 1],
            i2 = dodecahedronIndices[face * 3 + 2];
        float3 a = dodecahedron[i0], b = dodecahedron[i1], c = dodecahedron[i2];
        float3 faceNormal = normalize3(cross(b - a, c - a));
        uint shapeIndex = dodecahedronIndices[local];
        float3 sv = dodecahedron[shapeIndex];
        float3 mapped = applyRot(ry, sv * scale);
        float3 normal = normalize3(applyRot(ry, faceNormal * scale));
        storeVertex(id, position + mapped, normal, float2(0, 0), sv);
        return;
    }
    uint k = id - jobVertexCount;
    uint crystal = k / perCrystal, local = k % perCrystal;
    storeIndex(k, crystal * perCrystal + local);
}

[numthreads(256, 1, 1)] void HollyCS(uint id : SV_DispatchThreadID) {
    const uint cols = 18, rows = 12, perV = 247, perI = 1188;
    if (id < jobVertexCount) {
        uint sphere = id / perV;
        uint local = id % perV;
        float4 desc = asfloat(Descriptors.Load4(sphere * 16));
        float3 pos, nrm;
        float2 uv;
        sphereVertex(local, cols, rows, desc.xyz, desc.w, float3(0, 0, 0), 1.0f, pos, nrm, uv);
        storeVertex(id, pos, nrm, uv, float3(0, 0, 0));
        return;
    }
    uint k = id - jobVertexCount;
    uint sphere = k / perI;
    uint localK = k % perI;
    storeIndex(k, sphere * perV + sphereIndex(localK, cols, rows));
}

[numthreads(256, 1, 1)] void BulbsCS(uint id : SV_DispatchThreadID) {
    const uint cols = 12, rows = 8, perV = 117, perI = 504;
    if (id < jobVertexCount) {
        uint bulb = id / perV;
        uint local = id % perV;
        float4 desc = asfloat(Descriptors.Load4(bulb * 16));
        float3 pos, nrm;
        float2 uv;
        sphereVertex(local, cols, rows, desc.xyz, 0.026f * desc.w, float3(8.4f, 3.9f, 0.82f), 1.0f, pos, nrm, uv);
        storeVertex(id, pos, nrm, uv, float3(8.4f, 3.9f, 0.82f));
        return;
    }
    uint k = id - jobVertexCount;
    uint bulb = k / perI;
    uint localK = k % perI;
    storeIndex(k, bulb * perV + sphereIndex(localK, cols, rows));
}

[numthreads(256, 1, 1)] void GlowsCS(uint id : SV_DispatchThreadID) {
    if (id < jobVertexCount) {
        uint bulb = id / 4, local = id % 4;
        float4 desc = asfloat(Descriptors.Load4(bulb * 16));
        uint i = local % 2, j = local / 2;
        storeVertex(id, desc.xyz, float3(desc.w, 0, 0), float2(float(i), float(j)), float3(0, 0, 0));
        return;
    }
    uint k = id - jobVertexCount;
    uint bulb = k / 6;
    storeIndex(k, bulb * 4 + surfaceIndex(k % 6, 1, 1, false));
}

[numthreads(64, 1, 1)] void NeedlesCS(uint tid : SV_GroupThreadID, uint gid : SV_GroupID) {
    if (tid != 0) return;
    uint base = gid * 48;
    float4 startScale = asfloat(Descriptors.Load4(base));
    float4 endCount = asfloat(Descriptors.Load4(base + 16));
    uint4 meta = Descriptors.Load4(base + 32); // count, seed, firstNeedle, pad
    float3 start = startScale.xyz, end = endCount.xyz;
    float scale = startScale.w;
    uint count = meta.x, state = meta.y, firstNeedle = meta.z;
    float3 direction = normalize3(end - start);
    float3 axis = normalize3(cross(direction, float3(0, 1, 0)));
    float3 across = normalize3(cross(axis, direction));
    float turn = rng01(state) * 6.0f;
    for (uint i = 0; i < count; ++i) {
        turn += 2.39996f + rngRange(state, -0.23f, 0.23f);
        float t = float(i) / float(count);
        float3 basePos = lerp(start, end, t);
        float3 away = axis * cos(turn) + across * sin(turn);
        float3 cr = cross(direction, away);
        float spread = rngRange(state, 0.7f, 1.08f);
        float length = scale * rngRange(state, 0.265f, 0.49f) * (1.0f - t * 0.21f);
        float3 tip = basePos + away * (length * (spread - 0.56f * t)) + direction * (length * (0.53f + 0.49f * t));
        tip.y += 0.055f * scale;
        // EnforceMinRadius(tip, 3.733f)
        float dist = sqrt(tip.x * tip.x + tip.z * tip.z);
        if (dist < 3.733f && dist > 0.0f) {
            tip.x *= 3.733f / dist;
            tip.z *= 3.733f / dist;
        }
        float3 normal = normalize3(away * 0.72f - direction * 0.61f + cr * rngRange(state, -0.56f, 0.56f));
        float3 side = cr * (rngRange(state, 0.006f, 0.017f) * scale);
        float3 color = float3(rngRange(state, 0.016f, 0.065f), rngRange(state, 0.067f, 0.162f),
                              rngRange(state, 0.021f, 0.061f));
        color = color * rngRange(state, 0.46f, 1.06f);
        if (rng01(state) < 0.106f) color = float3(0.103f, 0.166f, 0.044f);
        uint v = (firstNeedle + i) * 4;
        float3 cLow = color * 0.51f, cHigh = color * 1.12f;
        storeVertex(v + 0, basePos - side, normal, float2(0, 0), cLow);
        storeVertex(v + 1, basePos + side, normal, float2(0, 0), cLow);
        storeVertex(v + 2, tip + side * 0.28f, normal, float2(0, 0), cHigh);
        storeVertex(v + 3, tip - side * 0.17f, normal, float2(0, 0), cHigh);
        uint idx = (firstNeedle + i) * 6;
        storeIndex(idx + 0, v + 0);
        storeIndex(idx + 1, v + 1);
        storeIndex(idx + 2, v + 2);
        storeIndex(idx + 3, v + 0);
        storeIndex(idx + 4, v + 2);
        storeIndex(idx + 5, v + 3);
    }
}

// ---- Branch primitives (cylinders, spot spheres, light cables) ------------

static const int cableSamples = 200, cableSegments = 350, cableSides = 5;
groupshared float cableLengths[cableSamples + 1];
groupshared float cableTwist;
groupshared float3 cableCenter[cableSegments + 1];
groupshared float3 cableTangent[cableSegments + 1];
groupshared float3 cableNormal[cableSegments + 1];

float3 loadCablePoint(uint offset, uint count, int index) {
    int i = index;
    if (i < 0) i += int(count);
    if (i >= int(count)) i -= int(count);
    return asfloat(Points.Load3((offset + uint(i)) * 16));
}

float3 cableAt(uint offset, uint count, float t) {
    int n = int(count);
    bool closed = true;
    float segment = t * float(n);
    int index = min(int(segment), n - 1);
    float3 previous = loadCablePoint(offset, count, index - 1);
    float3 start = loadCablePoint(offset, count, index);
    float3 end = loadCablePoint(offset, count, index + 1);
    float3 next = loadCablePoint(offset, count, index + 2);
    float before = sqrt(length3(start - previous));
    float span = sqrt(length3(end - start));
    float after = sqrt(length3(next - end));
    float3 startTangent =
        ((start - previous) * (1.0f / before) - (end - previous) * (1.0f / (before + span)) +
         (end - start) * (1.0f / span)) * span;
    float3 endTangent =
        ((end - start) * (1.0f / span) - (next - start) * (1.0f / (span + after)) +
         (next - end) * (1.0f / after)) * span;
    float fraction = segment - float(index);
    float f2 = fraction * fraction, f3 = f2 * fraction;
    return start + startTangent * fraction + ((end - start) * 3.0f - startTangent * 2.0f - endTangent) * f2 +
           ((start - end) * 2.0f + startTangent + endTangent) * f3;
}

float3 rotateAxis(float3 v, float3 axis, float angle) {
    float c = cos(angle), s = sin(angle);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0f - c));
}

[numthreads(64, 1, 1)] void BranchesCS(uint tid : SV_GroupThreadID, uint gid : SV_GroupID) {
    uint base = gid * 64;
    uint4 meta = Descriptors.Load4(base); // kind, vertexOffset, indexOffset, aux
    float4 a = asfloat(Descriptors.Load4(base + 16));
    float4 b = asfloat(Descriptors.Load4(base + 32));
    float4 c = asfloat(Descriptors.Load4(base + 48));
    uint kind = meta.x, vBase = meta.y, iBase = meta.z, aux = meta.w;
    if (kind == 0) {
        float3 start = a.xyz, end = b.xyz;
        float radius = a.w, taper = b.w;
        float3 color = c.xyz;
        bool tapered = taper > 0.0f;
        uint vCount = tapered ? 30u : 22u;
        uint iCount = tapered ? 72u : 54u;
        for (uint k = tid; k < vCount; k += 64) {
            Vtx v = makeCylinderVertex(k, start, end, radius, color, taper);
            storeVertex(vBase + k, v.position, v.normal, v.uv, v.color);
        }
        for (uint k = tid; k < iCount; k += 64) {
            storeIndex(iBase + k, vBase + cylinderIndexLocal(k, tapered));
        }
        return;
    }
    if (kind == 1) {
        const uint cols = 6, rows = 5, perV = 42, perI = 144;
        for (uint k = tid; k < perV; k += 64) {
            float3 pos, nrm;
            float2 uv;
            sphereVertex(k, cols, rows, a.xyz, a.w, b.xyz, 1.0f, pos, nrm, uv);
            storeVertex(vBase + k, pos, nrm, uv, b.xyz);
        }
        for (uint k = tid; k < perI; k += 64) {
            storeIndex(iBase + k, vBase + sphereIndex(k, cols, rows));
        }
        return;
    }
    // Cable.
    uint pointCount = asuint(c.w);
    if (tid == 0) {
        float3 previous = cableAt(aux, pointCount, 0.0f);
        cableLengths[0] = 0.0f;
        for (int i = 1; i <= cableSamples; ++i) {
            float3 pt = cableAt(aux, pointCount, float(i) / float(cableSamples));
            cableLengths[i] = cableLengths[i - 1] + length3(pt - previous);
            previous = pt;
        }
        for (int i = 0; i <= cableSegments; ++i) {
            float distance = (float(i) / float(cableSegments)) * cableLengths[cableSamples];
            uint upper = 1;
            for (uint u = 1; u <= cableSamples; ++u) {
                if (cableLengths[u] >= distance) { upper = u; break; }
            }
            float fraction = (distance - cableLengths[upper - 1]) /
                             (cableLengths[upper] - cableLengths[upper - 1]);
            float t = (float(upper - 1) + fraction) / float(cableSamples);
            cableCenter[i] = cableAt(aux, pointCount, t);
            float3 direction = normalize3(cableAt(aux, pointCount, min(1.0f, t + 0.0001f)) -
                                          cableAt(aux, pointCount, max(0.0f, t - 0.0001f)));
            cableTangent[i] = direction;
            if (i == 0) {
                float3 axis = abs(direction.y) <= abs(direction.x) ? float3(0, 1, 0) : float3(1, 0, 0);
                if (abs(direction.z) <= min(abs(direction.x), abs(direction.y))) axis = float3(0, 0, 1);
                cableNormal[i] = cross(direction, normalize3(cross(direction, axis)));
            } else {
                float3 axis = cross(cableTangent[i - 1], direction);
                cableNormal[i] = cableNormal[i - 1];
                if (length3(axis) > 1.1920929e-7f) {
                    cableNormal[i] = rotateAxis(cableNormal[i], normalize3(axis),
                                                acos(clamp(dot(cableTangent[i - 1], direction), -1.0f, 1.0f)));
                }
            }
        }
        float twist = acos(clamp(dot(cableNormal[0], cableNormal[cableSegments]), -1.0f, 1.0f)) /
                      float(cableSegments);
        if (dot(cableTangent[0], cross(cableNormal[0], cableNormal[cableSegments])) > 0.0f) twist = -twist;
        cableTwist = twist;
    }
    GroupMemoryBarrierWithGroupSync();
    float twist = cableTwist;
    float3 color = a.xyz;
    for (uint k = tid; k < 2106; k += 64) {
        uint i = k / 6, j = k % 6;
        int row = i % cableSegments;
        float3 twistedNormal = rotateAxis(cableNormal[row], cableTangent[row], twist * float(row));
        float3 binormal = cross(cableTangent[row], twistedNormal);
        float angle = TAU * float(j) / float(cableSides);
        float3 radial = normalize3(binormal * sin(angle) - twistedNormal * cos(angle));
        float3 pos = cableCenter[row] + radial * 0.009f;
        storeVertex(vBase + k, pos, radial, float2(float(i) / float(cableSegments), float(j) / float(cableSides)),
                    color);
    }
    for (uint k = tid; k < 10500; k += 64) {
        uint cell = k / 6, corner = k % 6;
        uint ci = cell / cableSides + 1, cj = cell % cableSides + 1;
        uint id = ci * 6 + cj;
        uint diagonal = id - 7;
        // AddCable: {diagonal, id-1, diagonal+1, id-1, id, diagonal+1}
        uint value;
        if (corner == 0) value = diagonal;
        else if (corner == 1 || corner == 3) value = id - 1;
        else if (corner == 2 || corner == 5) value = diagonal + 1;
        else value = id;
        storeIndex(iBase + k, vBase + value);
    }
}


