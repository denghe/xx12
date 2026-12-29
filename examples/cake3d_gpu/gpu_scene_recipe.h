#pragma once

#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

// Compact descriptors recorded while the baker builds the CPU scene. The GPU
// runtime regenerates the full meshes from these tables, so the executable only
// has to carry a few kilobytes of parameters instead of tens of megabytes of
// vertices. Keep every binary structure 16-byte aligned and in sync with
// gpu_scene.hlsl and renderer.cpp.
namespace cake::recipe {

inline constexpr uint32_t sceneMagic = 0x52504347u; // "GCPR"
inline constexpr uint32_t sceneVersion = 1;

enum PropIndex : int {
    Plate, Caramel, Spoon, Leaves, Berries, Calyx, Sugar, Gold,
    Desk, Linen, Sky, Needles, Branches, Holly, Bulbs, Glows, PropCount
};

enum BranchKind : uint32_t { Cylinder = 0, BranchSphere = 1, Cable = 2 };

struct alignas(16) ShootDesc {
    float start[4]; // xyz, scale
    float end[4];   // xyz, unused
    uint32_t count, seed, firstNeedle, pad;
};
static_assert(sizeof(ShootDesc) == 48);

struct alignas(16) BranchDesc {
    uint32_t kind, vertexOffset, indexOffset, aux; // aux = first cable point
    float a[4]; // cylinder: start xyz + radius; sphere: center xyz + radius; cable: color rgb
    float b[4]; // cylinder: end xyz + taper; sphere: color rgb; cable: unused
    float c[4]; // cylinder: color rgb; cable: c[3] bit pattern = point count
};
static_assert(sizeof(BranchDesc) == 64);

struct alignas(16) SphereDesc {
    float center[4]; // xyz, radius
};
static_assert(sizeof(SphereDesc) == 16);

struct alignas(16) BulbDesc {
    float data[4]; // xyz, scale
};
static_assert(sizeof(BulbDesc) == 16);

struct alignas(16) CrystalDesc {
    float a[4]; // sugar: position xyz + radius; gold: position xyz + Y rotation
    float b[4]; // sugar: rotation xyz + Y scale; gold: scale xyz + pad
};
static_assert(sizeof(CrystalDesc) == 32);

struct alignas(16) BerryDesc {
    float color[4];
};
static_assert(sizeof(BerryDesc) == 16);

struct alignas(16) CablePoint {
    float p[4];
};
static_assert(sizeof(CablePoint) == 16);

struct alignas(16) SceneBlobHeader {
    uint32_t magic, version;
    uint32_t vertexCount[PropCount];
    uint32_t indexCount[PropCount];
    uint32_t shootCount, branchCount, cablePointCount, hollyCount, bulbCount, sugarCount, goldCount, berryCount;
    uint32_t boxCount[4]; // needles, branches, holly, bulbs
    uint32_t pad[2]{};
};
static_assert(sizeof(SceneBlobHeader) == 192);

struct SceneRecipe {
    std::vector<ShootDesc> shoots;
    std::vector<BranchDesc> branches;
    std::vector<CablePoint> cablePoints;
    std::vector<SphereDesc> holly;
    std::vector<BulbDesc> bulbs;
    std::vector<CrystalDesc> sugar;
    std::vector<CrystalDesc> gold;
    std::vector<BerryDesc> berries;
    uint32_t shootFirstNeedle{};
};

inline SceneRecipe* recording = nullptr;

inline void recordShoot(float sx, float sy, float sz, float ex, float ey, float ez, float scale, uint32_t count,
                        uint32_t seed) {
    if (!recording) return;
    ShootDesc d{};
    d.start[0] = sx; d.start[1] = sy; d.start[2] = sz; d.start[3] = scale;
    d.end[0] = ex; d.end[1] = ey; d.end[2] = ez;
    d.count = count;
    d.seed = seed;
    d.firstNeedle = recording->shootFirstNeedle;
    recording->shootFirstNeedle += count;
    recording->shoots.push_back(d);
}

inline void recordBranchCylinder(float sx, float sy, float sz, float ex, float ey, float ez, float radius, float taper,
                                 float r, float g, float b) {
    if (!recording) return;
    BranchDesc d{};
    d.kind = Cylinder;
    d.a[0] = sx; d.a[1] = sy; d.a[2] = sz; d.a[3] = radius;
    d.b[0] = ex; d.b[1] = ey; d.b[2] = ez; d.b[3] = taper;
    d.c[0] = r; d.c[1] = g; d.c[2] = b;
    recording->branches.push_back(d);
}

inline void recordBranchSphere(float cx, float cy, float cz, float radius, float r, float g, float b) {
    if (!recording) return;
    BranchDesc d{};
    d.kind = BranchSphere;
    d.a[0] = cx; d.a[1] = cy; d.a[2] = cz; d.a[3] = radius;
    d.b[0] = r; d.b[1] = g; d.b[2] = b;
    recording->branches.push_back(d);
}

template<class Point>
inline void recordCable(Point const* points, size_t count, float r, float g, float b) {
    if (!recording) return;
    BranchDesc d{};
    d.kind = Cable;
    d.aux = uint32_t(recording->cablePoints.size());
    d.a[0] = r; d.a[1] = g; d.a[2] = b;
    uint32_t bits = uint32_t(count);
    std::memcpy(&d.c[3], &bits, sizeof(bits));
    for (size_t i = 0; i < count; ++i) {
        CablePoint p{};
        p.p[0] = points[i].x; p.p[1] = points[i].y; p.p[2] = points[i].z;
        recording->cablePoints.push_back(p);
    }
    recording->branches.push_back(d);
}

inline void recordHolly(float cx, float cy, float cz, float radius) {
    if (!recording) return;
    SphereDesc d{};
    d.center[0] = cx; d.center[1] = cy; d.center[2] = cz; d.center[3] = radius;
    recording->holly.push_back(d);
}

inline void recordBulb(float x, float y, float z, float scale) {
    if (!recording) return;
    BulbDesc d{};
    d.data[0] = x; d.data[1] = y; d.data[2] = z; d.data[3] = scale;
    recording->bulbs.push_back(d);
}

inline void recordSugar(float x, float y, float z, float radius, float ax, float ay, float az, float yScale) {
    if (!recording) return;
    CrystalDesc d{};
    d.a[0] = x; d.a[1] = y; d.a[2] = z; d.a[3] = radius;
    d.b[0] = ax; d.b[1] = ay; d.b[2] = az; d.b[3] = yScale;
    recording->sugar.push_back(d);
}

inline void recordGold(float x, float y, float z, float angle, float sx, float sy, float sz) {
    if (!recording) return;
    CrystalDesc d{};
    d.a[0] = x; d.a[1] = y; d.a[2] = z; d.a[3] = angle;
    d.b[0] = sx; d.b[1] = sy; d.b[2] = sz;
    recording->gold.push_back(d);
}

inline void recordBerry(float r, float g, float b) {
    if (!recording) return;
    BerryDesc d{};
    d.color[0] = r; d.color[1] = g; d.color[2] = b;
    recording->berries.push_back(d);
}

} // namespace cake::recipe
