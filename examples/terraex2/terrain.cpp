#include "terrain.h"
#include <TaskScheduler.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace terraex2 {
namespace {

struct Asteroid {
    double cx, cy;
    double baseR;
    double maxR;
    double minR;
    double noiseAmp;
    double noiseFreq;
    uint32_t seed;
    bool primary;
};

struct RoughOctave {
    double period;
    double invPeriod;
    float amp;
    double offX, offY;
    uint32_t seedXor;
};

constexpr RoughOctave kRoughOctaves[10]{
    {16777216.0, 1.0 / 16777216.0, 0.032f,    3.1,  -7.4, 0x201u},
    { 4194304.0, 1.0 /  4194304.0, 0.021f,   -9.7,  11.2, 0x202u},
    { 1048576.0, 1.0 /  1048576.0, 0.014f,   17.3,  -4.8, 0x203u},
    {  262144.0, 1.0 /   262144.0, 0.0095f,  -5.2, -14.1, 0x204u},
    {   65536.0, 1.0 /    65536.0, 0.0062f,  12.6,   8.3, 0x205u},
    {   16384.0, 1.0 /    16384.0, 0.0040f, -18.4,   2.9, 0x206u},
    {    4096.0, 1.0 /     4096.0, 0.0026f,   7.1, -13.4, 0x207u},
    {    1024.0, 1.0 /     1024.0, 0.0017f,  -3.2,   8.9, 0x208u},
    {     256.0, 1.0 /      256.0, 0.0011f,  19.7,   5.3, 0x209u},
    {      64.0, 1.0 /       64.0, 0.0007f, -11.5, -19.2, 0x20Au},
};

struct ActiveOctave {
    double invPeriod;
    double offX, offY;
    float weightedAmp;
    uint32_t seed;
};

inline int64_t FastFloor64(double x) {
    int64_t i = int64_t(x);
    return i - (x < double(i));
}

inline uint32_t HashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

inline float Hash2D(int64_t ix, int64_t iy, uint32_t seed) {
    uint32_t h = uint32_t(ix) * 374761393u ^ uint32_t(iy) * 668265263u ^ seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) * (1.f / 16777215.f);
}

inline float ValueNoise2D(double x, double y, uint32_t seed) {
    int64_t ix = FastFloor64(x);
    int64_t iy = FastFloor64(y);
    float fx = float(x - double(ix));
    float fy = float(y - double(iy));
    float ux = fx * fx * (3.f - 2.f * fx);
    float uy = fy * fy * (3.f - 2.f * fy);
    float a = Hash2D(ix, iy, seed);
    float b = Hash2D(ix + 1, iy, seed);
    float c = Hash2D(ix, iy + 1, seed);
    float d = Hash2D(ix + 1, iy + 1, seed);
    float ab = a + (b - a) * ux;
    float cd = c + (d - c) * ux;
    return ab + (cd - ab) * uy;
}

inline float Ridged2D(double x, double y, uint32_t seed) {
    // Rotate domain by (0.8, 0.6) & sum two angled layers for organic non-grid cosmic rifts.
    double rx = x * 0.8 - y * 0.6;
    double ry = x * 0.6 + y * 0.8;
    float n1 = ValueNoise2D(rx, ry, seed);
    float n2 = ValueNoise2D(rx * 1.41 + 17.3, ry * 1.41 - 9.1, seed ^ 0x9E37u);
    float n = n1 * 0.72f + n2 * 0.28f;
    return std::abs(n * 2.f - 1.f);
}

inline float SmoothFade(double period, double step) {
    // Smooth 2-octave fade over period/step in [2.0 .. 8.0] so roughness octaves never pop.
    double ratio = period / std::max(step, 1.0);
    if (ratio >= 8.0) return 1.f;
    if (ratio <= 2.0) return 0.f;
    float t = float((std::log2(ratio) - 1.0) * 0.5);
    return t * t * (3.f - 2.f * t);
}

inline float CavityFade4(double fullWidth, double step) {
    // Smooth 4-octave logarithmic fade (ratio 16.0 -> 1.0) so adjacent LODs never pop or leave 1x1 speckles.
    double ratio = fullWidth / std::max(step, 1.0);
    if (ratio >= 16.0) return 1.f;
    if (ratio <= 1.0) return 0.f;
    float t = float(std::log2(ratio) * 0.25); // [1.0 .. 16.0] -> [0 .. 1]
    return t * t * (3.f - 2.f * t);
}

inline float LerpCaveThresh(float fullThresh, float floorThresh, float fade) {
    if (fade <= 0.f) return 0.f;
    return floorThresh + (fullThresh - floorThresh) * fade;
}

inline float Cave2DCenter(double x, double y, uint32_t seed) {
    double rx = x * 0.8 + y * 0.6;
    double ry = -x * 0.6 + y * 0.8;
    float n1 = ValueNoise2D(rx, ry, seed);
    float n2 = ValueNoise2D(rx * 2.15 - 11.7, ry * 2.15 + 6.3, seed ^ 0x517Cu);
    return n1 * 0.72f + n2 * 0.28f;
}

// Fast 2-octave organic cave evaluator: skips 2nd octave on ~75% pixels far from cave walls.
inline bool InsideCave2D(double x, double y, uint32_t seed, float thresh, float roughBias, float localRoughBound, auto&& getLocalRough, float roughScale) {
    double rx = x * 0.8 + y * 0.6;
    double ry = -x * 0.6 + y * 0.8;
    float n1w = ValueNoise2D(rx, ry, seed) * 0.72f + roughBias;
    float rb = localRoughBound * roughScale;
    if (n1w > thresh + rb) return false;              // guaranteed solid even with n2 == 0
    if (n1w + 0.28f < thresh - rb) return true;       // guaranteed empty even with n2 == 1
    float n2 = ValueNoise2D(rx * 2.15 - 11.7, ry * 2.15 + 6.3, seed ^ 0x517Cu);
    float v = n1w + n2 * 0.28f;
    if (v < thresh - rb) return true;
    if (v > thresh + rb) return false;
    return v + getLocalRough() * roughScale < thresh;
}

std::vector<Asteroid> const& BuildAsteroids(uint32_t seed) {
    static uint32_t cachedSeed = 0;
    static std::vector<Asteroid> list;
    if (!list.empty() && cachedSeed == seed) return list;
    cachedSeed = seed;
    list.clear();
    list.reserve(56);

    constexpr double Half = double(Terrain::MapSize) * 0.5; // 536,870,912

    // Primary colossal shattered dwarf-planet / super-asteroid at the center of the 1.07B sector.
    list.push_back({Half, Half, 345000000.0, 448000000.0, 238000000.0, 86000000.0, 1.0 / 110000000.0, seed ^ 0xA1B2C3D4u, true});

    // Outer orbital asteroid belt (36 major asteroids) + 18 smaller moonlets.
    constexpr double TwoPi = 6.283185307179586;
    for (int i = 0; i < 36; ++i) {
        uint32_t s = HashU32(seed + uint32_t(i + 1) * 0x9e3779b9u);
        double angle = (double(i) + 0.12 + 0.76 * (double(s & 0xFFFFu) / 65535.0)) * (TwoPi / 36.0);
        double ring = 420000000.0 + 88000000.0 * (double((s >> 16) & 0xFFFFu) / 65535.0);
        double cx = Half + std::cos(angle) * ring;
        double cy = Half + std::sin(angle) * ring;
        uint32_t s2 = HashU32(s ^ 0x517cc1b7u);
        double r = 14000000.0 + 44000000.0 * (double(s2 & 0xFFFFu) / 65535.0);
        double amp = r * 0.28;
        double margin = r + amp * 1.2 + 2000000.0;
        cx = std::clamp(cx, margin, double(Terrain::MapSize) - margin);
        cy = std::clamp(cy, margin, double(Terrain::MapSize) - margin);
        list.push_back({cx, cy, r, r + amp * 1.15, std::max(0.0, r - amp * 1.15), amp, 1.0 / std::max(5000000.0, r * 0.65), s2, false});
    }
    for (int i = 0; i < 18; ++i) {
        uint32_t s = HashU32(seed + uint32_t(i + 101) * 0x85ebca6bu);
        double angle = (double(i) + 0.2 + 0.6 * (double(s & 0xFFFFu) / 65535.0)) * (TwoPi / 18.0);
        double ring = 385000000.0 + 130000000.0 * (double((s >> 16) & 0xFFFFu) / 65535.0);
        double cx = Half + std::cos(angle) * ring;
        double cy = Half + std::sin(angle) * ring;
        uint32_t s2 = HashU32(s ^ 0xc2b2ae35u);
        double r = 3500000.0 + 11000000.0 * (double(s2 & 0xFFFFu) / 65535.0);
        double amp = r * 0.30;
        double margin = r + amp * 1.2 + 1000000.0;
        cx = std::clamp(cx, margin, double(Terrain::MapSize) - margin);
        cy = std::clamp(cy, margin, double(Terrain::MapSize) - margin);
        list.push_back({cx, cy, r, r + amp * 1.15, std::max(0.0, r - amp * 1.15), amp, 1.0 / std::max(1500000.0, r * 0.65), s2, false});
    }
    return list;
}

inline double SegmentDist2(double px, double py, double ax, double ay, double bx, double by) {
    double dx = bx - ax, dy = by - ay;
    double len2 = dx * dx + dy * dy;
    double t = len2 > 1e-12 ? std::clamp(((px - ax) * dx + (py - ay) * dy) / len2, 0.0, 1.0) : 0.0;
    double qx = ax + t * dx, qy = ay + t * dy;
    double ex = px - qx, ey = py - qy;
    return ex * ex + ey * ey;
}

inline bool InsideHomeCarve(double wx, double wy, double hx, double hy) {
    double dx = wx - hx;
    double dy = wy - hy;
    if (std::abs(dx) > 540.0 || std::abs(dy) > 380.0) return false;
    if (dx * dx + dy * dy <= 76.0 * 76.0) return true;
    if (SegmentDist2(dx, dy, -200.0, 95.0, 42.0, -58.0) <= 54.0 * 54.0) return true;
    if (SegmentDist2(dx, dy, 42.0, -58.0, 480.0, -140.0) <= 68.0 * 68.0) return true;
    if (SegmentDist2(dx, dy, -45.0, 28.0, 155.0, 150.0) <= 26.0 * 26.0) return true;
    return false;
}

inline uint32_t CompactEvenBits(uint64_t x) {
    x &= 0x5555555555555555ULL;
    x = (x | (x >> 1)) & 0x3333333333333333ULL;
    x = (x | (x >> 2)) & 0x0F0F0F0F0F0F0F0FULL;
    x = (x | (x >> 4)) & 0x00FF00FF00FF00FFULL;
    x = (x | (x >> 8)) & 0x0000FFFF0000FFFFULL;
    x = (x | (x >> 16)) & 0x00000000FFFFFFFFULL;
    return uint32_t(x);
}

inline uint64_t BitRangeMask(int a, int b) {
    return (~0ULL >> (63 - (b - a))) << a;
}

inline void ClearBitRange(uint64_t& w, int a, int b) {
    w &= ~BitRangeMask(a, b);
}

// Aligned tiles up to 64x64 fit in one chunk and one word per row.
inline bool HasBaseRock(Terrain::Chunk const& chunk, int x, int y, int side) {
    if (chunk.kind != Terrain::Kind::Mixed) return chunk.kind == Terrain::Kind::Full;
    int first = x & 63;
    uint64_t mask = BitRangeMask(first, first + side - 1);
    size_t word = size_t(y & (Terrain::ChunkSize - 1)) * 2 + ((x >> 6) & 1);
    for (int row = 0; row < side; ++row, word += 2) {
        if ((*chunk.bits)[word] & mask) return true;
    }
    return false;
}

inline bool CircleVsBoxContact(double cx, double cy, double radius, double bx0, double by0, double bx1, double by1, Terrain::Contact& best) {
    double px = std::clamp(cx, bx0, bx1);
    double py = std::clamp(cy, by0, by1);
    double dx = cx - px;
    double dy = cy - py;
    double d2 = dx * dx + dy * dy;
    if (d2 >= radius * radius) return false;
    if (d2 > 1e-12) {
        double d = std::sqrt(d2);
        double depth = radius - d;
        if (depth > best.depth) {
            best.depth = depth;
            best.normalX = dx / d;
            best.normalY = dy / d;
            best.pointX = px;
            best.pointY = py;
            return true;
        }
        return false;
    }
    // Circle center is inside the box: push out toward the nearest face.
    double dl = cx - bx0;
    double dr = bx1 - cx;
    double dt = cy - by0;
    double db = by1 - cy;
    double m = dl;
    double nx = -1.0, ny = 0.0;
    double qx = bx0, qy = cy;
    if (dr < m) { m = dr; nx = 1.0; ny = 0.0; qx = bx1; qy = cy; }
    if (dt < m) { m = dt; nx = 0.0; ny = -1.0; qx = cx; qy = by0; }
    if (db < m) { m = db; nx = 0.0; ny = 1.0; qx = cx; qy = by1; }
    double depth = radius + m;
    if (depth > best.depth) {
        best.depth = depth;
        best.normalX = nx;
        best.normalY = ny;
        best.pointX = qx;
        best.pointY = qy;
        return true;
    }
    return false;
}

inline void SetAllOnes(Terrain::Chunk& chunk) {
    if (!chunk.bits) chunk.bits = std::make_unique<std::array<uint64_t, Terrain::ChunkSize * 2>>();
    chunk.bits->fill(~0ULL);
    chunk.kind = Terrain::Kind::Mixed;
}

} // namespace

Terrain::Terrain() = default;
Terrain::~Terrain() = default;

bool Terrain::SampleSolidRaw(double wx, double wy) const {
    auto const& asteroids = BuildAsteroids(worldSeed);
    bool solid = false;
    for (auto const& a : asteroids) {
        double dx = wx - a.cx, dy = wy - a.cy;
        double d2 = dx * dx + dy * dy;
        if (d2 > a.maxR * a.maxR) continue;
        if (d2 < a.minR * a.minR) { solid = true; break; }
        float n1 = ValueNoise2D(wx * a.noiseFreq, wy * a.noiseFreq, a.seed);
        float n2 = ValueNoise2D(wx * a.noiseFreq * 2.7 + 13.0, wy * a.noiseFreq * 2.7 - 9.0, a.seed ^ 0x5555u);
        double r = a.baseR + a.noiseAmp * (double(n1 - 0.5f) * 1.45 + double(n2 - 0.5f) * 0.55);
        if (d2 < r * r) { solid = true; break; }
    }
    if (!solid) return false;
    // Check all cavity tiers at LOD 0 so HomePos lands cleanly in solid rock.
    if (Ridged2D(wx * (1.0 / 56000000.0) + 11.3, wy * (1.0 / 56000000.0) - 4.7, worldSeed ^ 0x101u) < 0.11f) return false;
    if (Cave2DCenter(wx * (1.0 / 26000000.0) - 5.4, wy * (1.0 / 26000000.0) + 14.2, worldSeed ^ 0x505u) < 0.34f) return false;
    if (Ridged2D(wx * (1.0 / 4200000.0) - 7.2, wy * (1.0 / 4200000.0) + 3.9, worldSeed ^ 0x606u) < 0.10f) return false;
    if (Cave2DCenter(wx * (1.0 / 48000.0) + 9.1, wy * (1.0 / 48000.0) - 12.6, worldSeed ^ 0x707u) < 0.31f) return false;
    if (Cave2DCenter(wx * (1.0 / 2400.0) - 4.3, wy * (1.0 / 2400.0) + 16.8, worldSeed ^ 0x808u) < 0.30f) return false;
    return true;
}

void Terrain::Reset(uint32_t seed) {
    if (!scheduler) {
        scheduler = std::make_unique<enki::TaskScheduler>();
        scheduler->Initialize();
    }
    worldSeed = seed;
    chunks.clear();
    giantCarves.clear();
    modifiedCount = 0;
    unmodifiedCount = 0;
    frameIndex = 0;
    BuildAsteroids(worldSeed);

    // Deterministically pick a solid rocky site inside the primary super-asteroid for the landing bay.
    constexpr double Half = double(MapSize) * 0.5;
    homeX = Half + 220000000.0;
    homeY = Half - 42000000.0;
    for (int i = 0; i < 400; ++i) {
        double cx = Half + 220000000.0 - double(i % 20) * 6500000.0;
        double cy = Half - 42000000.0 + double(i / 20) * 4800000.0;
        if (SampleSolidRaw(cx, cy) &&
            SampleSolidRaw(cx - 260.0, cy) && SampleSolidRaw(cx + 260.0, cy) &&
            SampleSolidRaw(cx, cy - 220.0) && SampleSolidRaw(cx, cy + 220.0)) {
            homeX = cx;
            homeY = cy;
            break;
        }
    }

    // Pre-warm LOD FallbackLod..MaxLod in parallel (85 chunks total, < 1 ms) so fallback is always instant.
    std::vector<ChunkKey> warmKeys;
    warmKeys.reserve(85);
    for (int lod = FallbackLod; lod <= MaxLod; ++lod) {
        int n = ChunksPerAxis(lod);
        for (int cy = 0; cy < n; ++cy)
            for (int cx = 0; cx < n; ++cx)
                warmKeys.push_back({uint8_t(lod), cx, cy});
    }
    GenerateBatch(warmKeys);
}

Terrain::Chunk const* Terrain::FindChunk(int lod, int cx, int cy) const {
    int n = ChunksPerAxis(lod);
    if (unsigned(lod) > unsigned(MaxLod) || unsigned(cx) >= unsigned(n) || unsigned(cy) >= unsigned(n))
        return nullptr;
    auto it = chunks.find(ChunkKey{uint8_t(lod), cx, cy}.Pack());
    return it == chunks.end() ? nullptr : &it->second;
}

Terrain::Chunk const* Terrain::TouchChunk(int lod, int cx, int cy) {
    int n = ChunksPerAxis(lod);
    if (unsigned(lod) > unsigned(MaxLod) || unsigned(cx) >= unsigned(n) || unsigned(cy) >= unsigned(n))
        return nullptr;
    auto it = chunks.find(ChunkKey{uint8_t(lod), cx, cy}.Pack());
    if (it == chunks.end()) return nullptr;
    it->second.lastUsedFrame = frameIndex;
    return &it->second;
}

Terrain::Chunk const* Terrain::GetChunk(int lod, int cx, int cy) {
    int n = ChunksPerAxis(lod);
    if (unsigned(lod) > unsigned(MaxLod) || unsigned(cx) >= unsigned(n) || unsigned(cy) >= unsigned(n))
        return nullptr;
    Chunk& c = EnsureChunk(lod, cx, cy);
    c.lastUsedFrame = frameIndex;
    return &c;
}

Terrain::Chunk& Terrain::EnsureChunk(int lod, int cx, int cy) {
    uint64_t key = ChunkKey{uint8_t(lod), cx, cy}.Pack();
    auto [it, inserted] = chunks.try_emplace(key);
    if (inserted) {
        GenerateChunk(it->second, lod, cx, cy);
        it->second.lastUsedFrame = frameIndex;
        ++unmodifiedCount;
    }
    return it->second;
}

int Terrain::GenerateBatch(std::vector<ChunkKey> const& keys) {
    if (keys.empty()) return 0;
    struct Job {
        uint64_t packed;
        ChunkKey key;
        Chunk chunk;
    };
    std::vector<Job> jobs;
    jobs.reserve(keys.size());
    for (auto const& k : keys) {
        int n = ChunksPerAxis(k.lod);
        if (unsigned(k.lod) > unsigned(MaxLod) || unsigned(k.cx) >= unsigned(n) || unsigned(k.cy) >= unsigned(n))
            continue;
        uint64_t p = k.Pack();
        if (chunks.find(p) != chunks.end()) continue;
        jobs.push_back({p, k, {}});
    }
    if (jobs.empty()) return 0;

    std::sort(jobs.begin(), jobs.end(), [](Job const& a, Job const& b) { return a.packed < b.packed; });
    jobs.erase(std::unique(jobs.begin(), jobs.end(), [](Job const& a, Job const& b) { return a.packed == b.packed; }), jobs.end());

    if (scheduler && jobs.size() >= 4) {
        enki::TaskSet task(uint32_t(jobs.size()), [&](enki::TaskSetPartition range, uint32_t) {
            for (uint32_t i = range.start; i < range.end; ++i) {
                auto& j = jobs[i];
                GenerateChunk(j.chunk, j.key.lod, j.key.cx, j.key.cy);
            }
        });
        scheduler->AddTaskSetToPipe(&task);
        scheduler->WaitforTask(&task);
    } else {
        for (auto& j : jobs) GenerateChunk(j.chunk, j.key.lod, j.key.cx, j.key.cy);
    }

    for (auto& j : jobs) {
        j.chunk.lastUsedFrame = frameIndex;
        auto [it, inserted] = chunks.emplace(j.packed, std::move(j.chunk));
        if (inserted) ++unmodifiedCount;
    }
    return int(jobs.size());
}

void Terrain::GenerateChunk(Chunk& out, int lod, int cx, int cy) const {
    auto const& asteroids = BuildAsteroids(worldSeed);
    double step = double(CellSize(lod));
    double worldW = double(ChunkWorldSize(lod));
    double x0 = double(cx) * worldW;
    double y0 = double(cy) * worldW;
    double x1 = x0 + worldW;
    double y1 = y0 + worldW;
    double centerX = x0 + worldW * 0.5;
    double centerY = y0 + worldW * 0.5;
    double halfDiag = worldW * 0.7071067811865476 + step;

    // 1. Whole-chunk giant carve culling.
    std::vector<CarveCapsule const*> activeCarves;
    for (auto const& cap : giantCarves) {
        if (x1 < cap.minX || x0 > cap.maxX || y1 < cap.minY || y0 > cap.maxY)
            continue;
        double d = std::sqrt(SegmentDist2(centerX, centerY, cap.ax, cap.ay, cap.bx, cap.by));
        if (d + halfDiag <= cap.radius) {
            out.kind = Kind::Empty;
            out.bits.reset();
            return;
        }
        if (d - halfDiag <= cap.radius) activeCarves.push_back(&cap);
    }

    // 2. Asteroid bounding-circle culling (usually 0 or 1 active asteroid).
    std::vector<Asteroid const*> activeAst;
    bool definitelyInside = false;
    for (auto const& a : asteroids) {
        double dx = centerX - a.cx, dy = centerY - a.cy;
        double d = std::sqrt(dx * dx + dy * dy);
        if (d > a.maxR + halfDiag) continue;
        activeAst.push_back(&a);
        if (d + halfDiag < a.minR) definitelyInside = true;
    }
    if (activeAst.empty()) {
        out.kind = Kind::Empty;
        out.bits.reset();
        return;
    }

    bool checkHome = std::abs(centerX - homeX) < halfDiag + 580.0 &&
                     std::abs(centerY - homeY) < halfDiag + 420.0;

    // 3. Split 10 fractal roughness octaves into:
    //    - macro octaves (period >= 16 * worldW): evaluated at 4 chunk corners ONLY & bilinearly interpolated!
    //    - local octaves (2.5 * step < period < 16 * worldW): at most 4 octaves, evaluated only on border pixels!
    //    - sub-Nyquist octaves (period <= 2.5 * step): skipped (weight == 0).
    float cR00 = 0.f, cR10 = 0.f, cR01 = 0.f, cR11 = 0.f;
    ActiveOctave localOcts[10];
    int localOctCount = 0;
    float localRoughBound = 0.f;
    float macroRoughBound = 0.f;

    for (auto const& oct : kRoughOctaves) {
        float w = SmoothFade(oct.period, step);
        if (w <= 0.f) continue;
        float wAmp = w * oct.amp;
        uint32_t s = worldSeed ^ oct.seedXor;
        if (oct.period >= 16.0 * worldW) {
            cR00 += wAmp * (ValueNoise2D(x0 * oct.invPeriod + oct.offX, y0 * oct.invPeriod + oct.offY, s) - 0.5f);
            cR10 += wAmp * (ValueNoise2D(x1 * oct.invPeriod + oct.offX, y0 * oct.invPeriod + oct.offY, s) - 0.5f);
            cR01 += wAmp * (ValueNoise2D(x0 * oct.invPeriod + oct.offX, y1 * oct.invPeriod + oct.offY, s) - 0.5f);
            cR11 += wAmp * (ValueNoise2D(x1 * oct.invPeriod + oct.offX, y1 * oct.invPeriod + oct.offY, s) - 0.5f);
            macroRoughBound += wAmp * 0.5f;
        } else {
            localOcts[localOctCount++] = {oct.invPeriod, oct.offX, oct.offY, wAmp, s};
            localRoughBound += wAmp * 0.5f;
        }
    }
    float macroMaxAbs = std::max({std::abs(cR00), std::abs(cR10), std::abs(cR01), std::abs(cR11)}) + macroRoughBound * 0.1f;
    float maxRough = macroMaxAbs + localRoughBound;

    // 4. Multi-scale cavity tiers with whole-chunk Lipschitz early-out.
    //    Tier A: Planetary scale (always active, visible from LOD 23 down to LOD 0).
    constexpr double kPlanRiftInv = 1.0 / 56000000.0;
    constexpr double kPlanCaveInv = 1.0 / 26000000.0;
    constexpr float kPlanRiftThresh = 0.068f;
    constexpr float kPlanCaveThresh = 0.27f;

    float planRiftC = Ridged2D(centerX * kPlanRiftInv + 11.3, centerY * kPlanRiftInv - 4.7, worldSeed ^ 0x101u);
    float planCaveC = Cave2DCenter(centerX * kPlanCaveInv - 5.4, centerY * kPlanCaveInv + 14.2, worldSeed ^ 0x505u);
    float planRiftD = float(5.4 * halfDiag * kPlanRiftInv);
    float planCaveD = float(3.2 * halfDiag * kPlanCaveInv);
    float planCaveRough = maxRough * 1.6f;

    if ((planRiftC + planRiftD < kPlanRiftThresh - maxRough) ||
        (planCaveC + planCaveD < kPlanCaveThresh - planCaveRough)) {
        out.kind = Kind::Empty;
        out.bits.reset();
        return;
    }
    bool needPlanRift = (planRiftC - planRiftD <= kPlanRiftThresh + maxRough);
    bool needPlanCave = (planCaveC - planCaveD <= kPlanCaveThresh + planCaveRough);

    //    Tier B: Mid/Local/Micro cavities fade smoothly across 4 full LOD octaves
    //            in the active noise range (so adjacent LODs never jump or vanish all at once).
    constexpr double kMidRiftInv = 1.0 / 4200000.0;
    constexpr double kMidMaskInv = 1.0 / 18000000.0;
    constexpr double kLocCaveInv = 1.0 / 48000.0;
    constexpr double kMicCaveInv = 1.0 / 2400.0;

    float midRiftThresh = 0.058f * CavityFade4(950000.0, step);
    float locCaveThresh = LerpCaveThresh(0.24f, 0.09f, CavityFade4(24000.0, step));
    float micCaveThresh = LerpCaveThresh(0.23f, 0.09f, CavityFade4(1200.0, step));

    float midRoughMargin = maxRough * 1.2f;
    float locRoughMargin = maxRough * 1.4f;
    float micRoughMargin = maxRough * 1.0f;
    bool needMidRift = false, needLocCave = false, needMicCave = false;

    if (midRiftThresh > 0.f) {
        float maskC = ValueNoise2D(centerX * kMidMaskInv + 4.1, centerY * kMidMaskInv - 8.3, worldSeed ^ 0x616u);
        float maskD = float(2.3 * halfDiag * kMidMaskInv);
        float minMaskBias = std::max(0.f, 0.50f - (maskC + maskD)) * 0.30f;
        float maxMaskBias = std::max(0.f, 0.50f - (maskC - maskD)) * 0.30f;
        float v = Ridged2D(centerX * kMidRiftInv - 7.2, centerY * kMidRiftInv + 3.9, worldSeed ^ 0x606u);
        float d = float(5.4 * halfDiag * kMidRiftInv);
        if (v + d + maxMaskBias < midRiftThresh - midRoughMargin) { out.kind = Kind::Empty; out.bits.reset(); return; }
        needMidRift = (v - d + minMaskBias <= midRiftThresh + midRoughMargin);
    }
    if (locCaveThresh > 0.f) {
        float v = Cave2DCenter(centerX * kLocCaveInv + 9.1, centerY * kLocCaveInv - 12.6, worldSeed ^ 0x707u);
        float d = float(3.2 * halfDiag * kLocCaveInv);
        if (v + d < locCaveThresh - locRoughMargin) { out.kind = Kind::Empty; out.bits.reset(); return; }
        needLocCave = (v - d <= locCaveThresh + locRoughMargin);
    }
    if (micCaveThresh > 0.f) {
        float v = Cave2DCenter(centerX * kMicCaveInv - 4.3, centerY * kMicCaveInv + 16.8, worldSeed ^ 0x808u);
        float d = float(3.2 * halfDiag * kMicCaveInv);
        if (v + d < micCaveThresh - micRoughMargin) { out.kind = Kind::Empty; out.bits.reset(); return; }
        needMicCave = (v - d <= micCaveThresh + micRoughMargin);
    }

    // Entire chunk guaranteed solid rock -> instant Full (< 0.2 us)!
    if (definitelyInside && !checkHome && activeCarves.empty() &&
        !needPlanRift && !needPlanCave && !needMidRift && !needLocCave && !needMicCave) {
        out.kind = Kind::Full;
        out.bits.reset();
        return;
    }

    auto evalLocalRough = [&](double wx, double wy) -> float {
        float r = 0.f;
        for (int i = 0; i < localOctCount; ++i) {
            auto const& o = localOcts[i];
            r += o.weightedAmp * (ValueNoise2D(wx * o.invPeriod + o.offX, wy * o.invPeriod + o.offY, o.seed) - 0.5f);
        }
        return r;
    };

    std::array<uint64_t, ChunkSize * 2> temp{};
    uint64_t anyOne = 0;
    uint64_t allOne = ~0ULL;
    constexpr float invN = 1.f / float(ChunkSize);

    for (int y = 0; y < ChunkSize; ++y) {
        double wy = y0 + (double(y) + 0.5) * step;
        float ty = (float(y) + 0.5f) * invN;
        float rowL = cR00 + (cR01 - cR00) * ty;
        float rowR = cR10 + (cR11 - cR10) * ty;
        uint64_t w0 = 0, w1Bits = 0;

        for (int x = 0; x < ChunkSize; ++x) {
            double wx = x0 + (double(x) + 0.5) * step;
            float tx = (float(x) + 0.5f) * invN;
            float macroRough = rowL + (rowR - rowL) * tx;
            bool haveLocalRough = false;
            float localRough = 0.f;
            auto getLocalRough = [&]() -> float {
                if (!haveLocalRough) {
                    localRough = evalLocalRough(wx, wy);
                    haveLocalRough = true;
                }
                return localRough;
            };

            bool solid = definitelyInside;
            if (!solid) {
                for (auto const* a : activeAst) {
                    double dx = wx - a->cx, dy = wy - a->cy;
                    double d2 = dx * dx + dy * dy;
                    if (d2 > a->maxR * a->maxR) continue;
                    if (d2 < a->minR * a->minR) { solid = true; break; }
                    float n1 = ValueNoise2D(wx * a->noiseFreq, wy * a->noiseFreq, a->seed);
                    float n2 = ValueNoise2D(wx * a->noiseFreq * 2.7 + 13.0, wy * a->noiseFreq * 2.7 - 9.0, a->seed ^ 0x5555u);
                    double baseCoast = a->baseR + a->noiseAmp * (double(n1 - 0.5f) * 1.45 + double(n2 - 0.5f) * 0.55 + double(macroRough) * 0.45);
                    double coastMargin = a->noiseAmp * double(localRoughBound) * 0.5;
                    double dist = std::sqrt(d2);
                    if (dist < baseCoast - coastMargin) {
                        solid = true;
                        break;
                    } else if (dist <= baseCoast + coastMargin) {
                        double r = baseCoast + a->noiseAmp * double(getLocalRough()) * 0.45;
                        if (dist < r) { solid = true; break; }
                    }
                }
            }

            if (solid) {
                if (checkHome && InsideHomeCarve(wx, wy, homeX, homeY)) {
                    solid = false;
                } else {
                    if (needPlanRift) {
                        float v = Ridged2D(wx * kPlanRiftInv + 11.3, wy * kPlanRiftInv - 4.7, worldSeed ^ 0x101u) + macroRough;
                        if (v < kPlanRiftThresh - localRoughBound) solid = false;
                        else if (v <= kPlanRiftThresh + localRoughBound && v + getLocalRough() < kPlanRiftThresh) solid = false;
                    }
                    if (solid && needPlanCave) {
                        if (InsideCave2D(wx * kPlanCaveInv - 5.4, wy * kPlanCaveInv + 14.2, worldSeed ^ 0x505u,
                                         kPlanCaveThresh, macroRough * 1.6f, localRoughBound, getLocalRough, 1.6f))
                            solid = false;
                    }
                    if (solid && needMidRift) {
                        float mask = ValueNoise2D(wx * kMidMaskInv + 4.1, wy * kMidMaskInv - 8.3, worldSeed ^ 0x616u);
                        float maskBias = std::max(0.f, 0.50f - mask) * 0.30f;
                        float mb = localRoughBound * 1.2f;
                        if (maskBias <= midRiftThresh + mb + std::abs(macroRough) * 1.2f) {
                            float v = Ridged2D(wx * kMidRiftInv - 7.2, wy * kMidRiftInv + 3.9, worldSeed ^ 0x606u) + maskBias + macroRough * 1.2f;
                            if (v < midRiftThresh - mb) solid = false;
                            else if (v <= midRiftThresh + mb && v + getLocalRough() * 1.2f < midRiftThresh) solid = false;
                        }
                    }
                    if (solid && needLocCave) {
                        if (InsideCave2D(wx * kLocCaveInv + 9.1, wy * kLocCaveInv - 12.6, worldSeed ^ 0x707u,
                                         locCaveThresh, macroRough * 1.4f, localRoughBound, getLocalRough, 1.4f))
                            solid = false;
                    }
                    if (solid && needMicCave) {
                        if (InsideCave2D(wx * kMicCaveInv - 4.3, wy * kMicCaveInv + 16.8, worldSeed ^ 0x808u,
                                         micCaveThresh, macroRough, localRoughBound, getLocalRough, 1.0f))
                            solid = false;
                    }
                    if (solid && !activeCarves.empty()) {
                        for (auto const* cap : activeCarves) {
                            if (SegmentDist2(wx, wy, cap->ax, cap->ay, cap->bx, cap->by) <= cap->radius2) {
                                solid = false;
                                break;
                            }
                        }
                    }
                }
            }
            if (solid) {
                if (x < 64) w0 |= (1ULL << x);
                else w1Bits |= (1ULL << (x - 64));
            }
        }
        temp[size_t(y) * 2 + 0] = w0;
        temp[size_t(y) * 2 + 1] = w1Bits;
        anyOne |= (w0 | w1Bits);
        allOne &= (w0 & w1Bits);
    }

    if (!anyOne) {
        out.kind = Kind::Empty;
        out.bits.reset();
    } else if (allOne == ~0ULL) {
        out.kind = Kind::Full;
        out.bits.reset();
    } else {
        out.kind = Kind::Mixed;
        out.bits = std::make_unique<std::array<uint64_t, ChunkSize * 2>>(temp);
    }
}

void Terrain::UpdateChunkKind(Chunk& chunk) {
    if (!chunk.bits) return;
    uint64_t anyOne = 0, allOne = ~0ULL;
    for (uint64_t w : *chunk.bits) {
        anyOne |= w;
        allOne &= w;
    }
    if (!anyOne) {
        chunk.kind = Kind::Empty;
        chunk.bits.reset();
    } else if (allOne == ~0ULL) {
        chunk.kind = Kind::Full;
        chunk.bits.reset();
    } else {
        chunk.kind = Kind::Mixed;
    }
}

bool Terrain::CarveChunkBits(Chunk& chunk, int lod, int cx, int cy, CarveCapsule const& cap) {
    if (chunk.kind == Kind::Empty) return false;
    double step = double(CellSize(lod));
    double worldW = double(ChunkWorldSize(lod));
    double x0 = double(cx) * worldW;
    double y0 = double(cy) * worldW;
    double centerX = x0 + worldW * 0.5;
    double centerY = y0 + worldW * 0.5;
    double halfDiag = worldW * 0.7071067811865476 + step;

    double d = std::sqrt(SegmentDist2(centerX, centerY, cap.ax, cap.ay, cap.bx, cap.by));
    if (d - halfDiag > cap.radius) return false;
    if (d + halfDiag <= cap.radius) {
        chunk.kind = Kind::Empty;
        chunk.bits.reset();
        return true;
    }

    bool wasFull = (chunk.kind == Kind::Full);
    if (wasFull) SetAllOnes(chunk);

    bool changed = false;
    int ly0 = std::max(0, int(std::floor((cap.minY - y0) / step)));
    int ly1 = std::min(ChunkSize - 1, int(std::ceil((cap.maxY - y0) / step)));
    int lx0 = std::max(0, int(std::floor((cap.minX - x0) / step)));
    int lx1 = std::min(ChunkSize - 1, int(std::ceil((cap.maxX - x0) / step)));

    bool isPoint = (cap.ax == cap.bx && cap.ay == cap.by);
    auto& bits = *chunk.bits;
    if (isPoint) {
        for (int y = ly0; y <= ly1; ++y) {
            double wy = y0 + (double(y) + 0.5) * step;
            double dy = wy - cap.ay;
            double rem = cap.radius2 - dy * dy;
            if (rem < 0.0) continue;
            double halfX = std::sqrt(rem);
            int a = std::max(0, int(std::ceil((cap.ax - halfX - x0) / step - 0.5)));
            int b = std::min(ChunkSize - 1, int(std::floor((cap.ax + halfX - x0) / step - 0.5)));
            if (a > b) continue;
            uint64_t& w0 = bits[size_t(y) * 2 + 0];
            uint64_t& w1 = bits[size_t(y) * 2 + 1];
            uint64_t old0 = w0, old1 = w1;
            if (a < 64) ClearBitRange(w0, a, std::min(b, 63));
            if (b >= 64) ClearBitRange(w1, std::max(a - 64, 0), b - 64);
            if (w0 != old0 || w1 != old1) changed = true;
        }
    } else {
        for (int y = ly0; y <= ly1; ++y) {
            double wy = y0 + (double(y) + 0.5) * step;
            uint64_t& w0 = bits[size_t(y) * 2 + 0];
            uint64_t& w1 = bits[size_t(y) * 2 + 1];
            if (!w0 && !w1) continue;
            uint64_t old0 = w0, old1 = w1;
            for (int x = lx0; x <= lx1; ++x) {
                uint64_t& w = (x < 64) ? w0 : w1;
                uint64_t bit = 1ULL << (x & 63);
                if (!(w & bit)) continue;
                double wx = x0 + (double(x) + 0.5) * step;
                if (SegmentDist2(wx, wy, cap.ax, cap.ay, cap.bx, cap.by) <= cap.radius2) {
                    w &= ~bit;
                }
            }
            if (w0 != old0 || w1 != old1) changed = true;
        }
    }

    if (changed) UpdateChunkKind(chunk);
    else if (wasFull) {
        chunk.kind = Kind::Full;
        chunk.bits.reset();
    }
    return changed;
}

uint64_t Terrain::CarveChunkCircle(Chunk& chunk, int lod, int cx, int cy, CarveCircle const& circle) {
    if (chunk.kind == Kind::Empty) return 0;
    double step = double(CellSize(lod));
    double worldW = double(ChunkWorldSize(lod));
    double x0 = double(cx) * worldW;
    double y0 = double(cy) * worldW;
    double centerX = x0 + worldW * 0.5;
    double centerY = y0 + worldW * 0.5;
    double halfDiag = worldW * 0.7071067811865476 + step;
    double dxC = centerX - circle.x;
    double dyC = centerY - circle.y;
    double d = std::sqrt(dxC * dxC + dyC * dyC);
    if (d - halfDiag > circle.radius) return 0;
    if (d + halfDiag <= circle.radius) {
        uint64_t cleared = 0;
        if (chunk.kind == Kind::Full) {
            cleared = uint64_t(ChunkSize) * ChunkSize;
        } else if (chunk.bits) {
            for (uint64_t w : *chunk.bits) cleared += uint64_t(std::popcount(w));
        }
        chunk.kind = Kind::Empty;
        chunk.bits.reset();
        return cleared;
    }

    bool wasFull = (chunk.kind == Kind::Full);
    if (wasFull) SetAllOnes(chunk);

    uint64_t cleared = 0;
    double r2 = circle.radius * circle.radius;
    int ly0 = std::max(0, int(std::floor((circle.y - circle.radius - y0) / step)));
    int ly1 = std::min(ChunkSize - 1, int(std::ceil((circle.y + circle.radius - y0) / step)));
    auto& bits = *chunk.bits;
    for (int y = ly0; y <= ly1; ++y) {
        double wy = y0 + (double(y) + 0.5) * step;
        double dy = wy - circle.y;
        double rem = r2 - dy * dy;
        if (rem < 0.0) continue;
        double halfX = std::sqrt(rem);
        int a = std::max(0, int(std::ceil((circle.x - halfX - x0) / step - 0.5)));
        int b = std::min(ChunkSize - 1, int(std::floor((circle.x + halfX - x0) / step - 0.5)));
        if (a > b) continue;
        uint64_t& w0 = bits[size_t(y) * 2 + 0];
        uint64_t& w1 = bits[size_t(y) * 2 + 1];
        if (a < 64) {
            uint64_t old0 = w0;
            ClearBitRange(w0, a, std::min(b, 63));
            cleared += uint64_t(std::popcount(old0 ^ w0));
        }
        if (b >= 64) {
            uint64_t old1 = w1;
            ClearBitRange(w1, std::max(a - 64, 0), b - 64);
            cleared += uint64_t(std::popcount(old1 ^ w1));
        }
    }

    if (cleared) UpdateChunkKind(chunk);
    else if (wasFull) {
        chunk.kind = Kind::Full;
        chunk.bits.reset();
    }
    return cleared;
}

void Terrain::PropagateUp(int cx0, int cy0) {
    std::vector<std::pair<int, int>> dirty{{cx0, cy0}};
    PropagateUpBatch(dirty);
}

void Terrain::PropagateUpBatch(std::vector<std::pair<int, int>>& dirty) {
    if (dirty.empty()) return;
    std::sort(dirty.begin(), dirty.end());
    dirty.erase(std::unique(dirty.begin(), dirty.end()), dirty.end());

    // Pre-generate any missing ancestors in parallel across worker threads.
    std::vector<ChunkKey> missingAnc;
    missingAnc.reserve(dirty.size() * MaxLod);
    {
        std::vector<std::pair<int, int>> cur = dirty;
        std::vector<std::pair<int, int>> next;
        for (int lod = 1; lod <= MaxLod; ++lod) {
            next.clear();
            for (auto [cx, cy] : cur) next.push_back({cx >> 1, cy >> 1});
            std::sort(next.begin(), next.end());
            next.erase(std::unique(next.begin(), next.end()), next.end());
            for (auto [pcx, pcy] : next) {
                if (!FindChunk(lod, pcx, pcy)) missingAnc.push_back({uint8_t(lod), pcx, pcy});
            }
            cur.swap(next);
        }
    }
    if (!missingAnc.empty()) GenerateBatch(missingAnc);

    std::vector<std::pair<int, int>> cur = dirty;
    std::vector<std::pair<int, int>> next;
    constexpr uint64_t maskEven = 0x5555555555555555ULL;

    for (int lod = 0; lod < MaxLod && !cur.empty(); ++lod) {
        next.clear();
        for (auto [cx, cy] : cur) {
            int pcx = cx >> 1, pcy = cy >> 1;
            int qx = cx & 1, qy = cy & 1;
            Chunk& parent = EnsureChunk(lod + 1, pcx, pcy);
            Chunk const* childPtr = FindChunk(lod, cx, cy);
            if (!childPtr) continue;
            Chunk const& child = *childPtr;

            if (!parent.modified) {
                parent.modified = true;
                ++modifiedCount;
                if (unmodifiedCount > 0) --unmodifiedCount;
            }
            next.push_back({pcx, pcy});

            if (parent.kind == child.kind && child.kind != Kind::Mixed) {
                continue;
            }
            if (!parent.bits) {
                parent.bits = std::make_unique<std::array<uint64_t, ChunkSize * 2>>();
                parent.bits->fill(parent.kind == Kind::Full ? ~0ULL : 0ULL);
            }
            auto& pbits = *parent.bits;
            int rowBase = qy * 64;
            if (child.kind == Kind::Empty) {
                for (int y = 0; y < 64; ++y) pbits[size_t(rowBase + y) * 2 + qx] = 0ULL;
            } else if (child.kind == Kind::Full) {
                for (int y = 0; y < 64; ++y) pbits[size_t(rowBase + y) * 2 + qx] = ~0ULL;
            } else {
                auto const& cbits = *child.bits;
                for (int y = 0; y < 64; ++y) {
                    uint64_t r0Lo = cbits[size_t(y * 2) * 2 + 0];
                    uint64_t r0Hi = cbits[size_t(y * 2) * 2 + 1];
                    uint64_t r1Lo = cbits[size_t(y * 2 + 1) * 2 + 0];
                    uint64_t r1Hi = cbits[size_t(y * 2 + 1) * 2 + 1];

                    auto maj = [](uint64_t r0, uint64_t r1) -> uint32_t {
                        uint64_t a = r0 & maskEven;
                        uint64_t b = (r0 >> 1) & maskEven;
                        uint64_t c = r1 & maskEven;
                        uint64_t d = (r1 >> 1) & maskEven;
                        uint64_t m = (a & b) | (c & d) | ((a | b) & (c | d));
                        return CompactEvenBits(m);
                    };
                    uint64_t packed = uint64_t(maj(r0Lo, r1Lo)) | (uint64_t(maj(r0Hi, r1Hi)) << 32);
                    pbits[size_t(rowBase + y) * 2 + qx] = packed;
                }
            }
        }

        std::sort(next.begin(), next.end());
        next.erase(std::unique(next.begin(), next.end()), next.end());
        for (auto [pcx, pcy] : next) {
            Chunk& parent = EnsureChunk(lod + 1, pcx, pcy);
            UpdateChunkKind(parent);
            ++parent.revision;
            parent.lastUsedFrame = frameIndex;
        }
        cur.swap(next);
    }
}

bool Terrain::FindDeepestContact(double cx, double cy, double radius, int lod, Contact& out) {
    lod = std::clamp(lod, 0, MaxLod);
    double step = double(CellSize(lod));
    double worldW = double(ChunkWorldSize(lod));
    int nChunks = ChunksPerAxis(lod);

    int cx0 = std::clamp(int(std::floor((cx - radius) / worldW)), 0, nChunks - 1);
    int cy0 = std::clamp(int(std::floor((cy - radius) / worldW)), 0, nChunks - 1);
    int cx1 = std::clamp(int(std::floor((cx + radius) / worldW)), 0, nChunks - 1);
    int cy1 = std::clamp(int(std::floor((cy + radius) / worldW)), 0, nChunks - 1);

    bool found = false;
    for (int cyi = cy0; cyi <= cy1; ++cyi) {
        double y0 = double(cyi) * worldW;
        int ly0 = std::max(0, int(std::floor((cy - radius - y0) / step)));
        int ly1 = std::min(ChunkSize - 1, int(std::floor((cy + radius - y0) / step)));
        for (int cxi = cx0; cxi <= cx1; ++cxi) {
            Chunk const* ch = GetChunk(lod, cxi, cyi);
            if (!ch || ch->kind == Kind::Empty) continue;
            double x0 = double(cxi) * worldW;
            if (ch->kind == Kind::Full) {
                if (CircleVsBoxContact(cx, cy, radius, x0, y0, x0 + worldW, y0 + worldW, out))
                    found = true;
                continue;
            }
            int lx0 = std::max(0, int(std::floor((cx - radius - x0) / step)));
            int lx1 = std::min(ChunkSize - 1, int(std::floor((cx + radius - x0) / step)));
            if (lx0 > lx1 || ly0 > ly1) continue;
            uint64_t mask0 = (lx0 < 64) ? BitRangeMask(lx0, std::min(lx1, 63)) : 0ULL;
            uint64_t mask1 = (lx1 >= 64) ? BitRangeMask(std::max(lx0 - 64, 0), lx1 - 64) : 0ULL;
            auto const& bits = *ch->bits;
            for (int y = ly0; y <= ly1; ++y) {
                double by0 = y0 + double(y) * step;
                double by1 = by0 + step;
                uint64_t w0 = bits[size_t(y) * 2 + 0] & mask0;
                while (w0) {
                    int b = std::countr_zero(w0);
                    w0 &= w0 - 1;
                    double bx0 = x0 + double(b) * step;
                    if (CircleVsBoxContact(cx, cy, radius, bx0, by0, bx0 + step, by1, out)) found = true;
                }
                uint64_t w1 = bits[size_t(y) * 2 + 1] & mask1;
                while (w1) {
                    int b = std::countr_zero(w1);
                    w1 &= w1 - 1;
                    double bx0 = x0 + double(64 + b) * step;
                    if (CircleVsBoxContact(cx, cy, radius, bx0, by0, bx0 + step, by1, out)) found = true;
                }
            }
        }
    }
    return found;
}

double Terrain::SweepCutterDistance(double cx, double cy, double radius, double dirX, double dirY, double maxStep, int lod) {
    if (maxStep <= 0.0) return 0.0;
    lod = std::clamp(lod, 0, MaxLod);
    double step = double(CellSize(lod));
    double worldW = double(ChunkWorldSize(lod));
    int nChunks = ChunksPerAxis(lod);

    double ex = cx + dirX * maxStep;
    double ey = cy + dirY * maxStep;
    double minX = std::min(cx, ex) - radius - step;
    double maxX = std::max(cx, ex) + radius + step;
    double minY = std::min(cy, ey) - radius - step;
    double maxY = std::max(cy, ey) + radius + step;

    int cx0 = std::clamp(int(std::floor(minX / worldW)), 0, nChunks - 1);
    int cy0 = std::clamp(int(std::floor(minY / worldW)), 0, nChunks - 1);
    int cx1 = std::clamp(int(std::floor(maxX / worldW)), 0, nChunks - 1);
    int cy1 = std::clamp(int(std::floor(maxY / worldW)), 0, nChunks - 1);

    double best = maxStep;
    double sideX = -dirY, sideY = dirX;
    double rSum = radius + step * 0.5;
    double rSum2 = rSum * rSum;

    auto testCell = [&](double wx, double wy) {
        double dx = wx - cx;
        double dy = wy - cy;
        double ahead = dx * dirX + dy * dirY;
        if (ahead <= 0.0 || ahead - rSum >= best) return;
        double lateral = dx * sideX + dy * sideY;
        if (std::abs(lateral) >= rSum) return;
        double dist = ahead - std::sqrt(rSum2 - lateral * lateral);
        best = std::min(best, std::max(0.0, dist - 1e-4 * step));
    };

    for (int cyi = cy0; cyi <= cy1 && best > 0.0; ++cyi) {
        double y0 = double(cyi) * worldW;
        int ly0 = std::max(0, int(std::floor((minY - y0) / step)));
        int ly1 = std::min(ChunkSize - 1, int(std::floor((maxY - y0) / step)));
        for (int cxi = cx0; cxi <= cx1 && best > 0.0; ++cxi) {
            Chunk const* ch = GetChunk(lod, cxi, cyi);
            if (!ch || ch->kind == Kind::Empty) continue;
            double x0 = double(cxi) * worldW;
            if (ch->kind == Kind::Full) {
                if (cx >= x0 && cx <= x0 + worldW && cy >= y0 && cy <= y0 + worldW) return 0.0;
                int lx0 = std::max(0, int(std::floor((minX - x0) / step)));
                int lx1 = std::min(ChunkSize - 1, int(std::floor((maxX - x0) / step)));
                for (int y = ly0; y <= ly1 && best > 0.0; ++y) {
                    double wy = y0 + (double(y) + 0.5) * step;
                    for (int x = lx0; x <= lx1; ++x) {
                        testCell(x0 + (double(x) + 0.5) * step, wy);
                    }
                }
                continue;
            }
            int lx0 = std::max(0, int(std::floor((minX - x0) / step)));
            int lx1 = std::min(ChunkSize - 1, int(std::floor((maxX - x0) / step)));
            if (lx0 > lx1 || ly0 > ly1) continue;
            uint64_t mask0 = (lx0 < 64) ? BitRangeMask(lx0, std::min(lx1, 63)) : 0ULL;
            uint64_t mask1 = (lx1 >= 64) ? BitRangeMask(std::max(lx0 - 64, 0), lx1 - 64) : 0ULL;
            auto const& bits = *ch->bits;
            for (int y = ly0; y <= ly1 && best > 0.0; ++y) {
                double wy = y0 + (double(y) + 0.5) * step;
                uint64_t w0 = bits[size_t(y) * 2 + 0] & mask0;
                while (w0) {
                    int b = std::countr_zero(w0);
                    w0 &= w0 - 1;
                    testCell(x0 + (double(b) + 0.5) * step, wy);
                }
                uint64_t w1 = bits[size_t(y) * 2 + 1] & mask1;
                while (w1) {
                    int b = std::countr_zero(w1);
                    w1 &= w1 - 1;
                    testCell(x0 + (double(64 + b) + 0.5) * step, wy);
                }
            }
        }
    }
    return best;
}

uint64_t Terrain::CountSolidInCircle(double cx, double cy, double radius, int lod) {
    lod = std::clamp(lod, 0, MaxLod);
    double step = double(CellSize(lod));
    double worldW = double(ChunkWorldSize(lod));
    int nChunks = ChunksPerAxis(lod);
    double r2 = radius * radius;

    int cx0 = std::clamp(int(std::floor((cx - radius) / worldW)), 0, nChunks - 1);
    int cy0 = std::clamp(int(std::floor((cy - radius) / worldW)), 0, nChunks - 1);
    int cx1 = std::clamp(int(std::floor((cx + radius) / worldW)), 0, nChunks - 1);
    int cy1 = std::clamp(int(std::floor((cy + radius) / worldW)), 0, nChunks - 1);

    uint64_t count = 0;
    for (int cyi = cy0; cyi <= cy1; ++cyi) {
        double y0 = double(cyi) * worldW;
        int ly0 = std::max(0, int(std::floor((cy - radius - y0) / step)));
        int ly1 = std::min(ChunkSize - 1, int(std::ceil((cy + radius - y0) / step)));
        for (int cxi = cx0; cxi <= cx1; ++cxi) {
            Chunk const* ch = GetChunk(lod, cxi, cyi);
            if (!ch || ch->kind == Kind::Empty) continue;
            double x0 = double(cxi) * worldW;
            for (int y = ly0; y <= ly1; ++y) {
                double wy = y0 + (double(y) + 0.5) * step;
                double dy = wy - cy;
                double rem = r2 - dy * dy;
                if (rem < 0.0) continue;
                double halfX = std::sqrt(rem);
                int a = std::max(0, int(std::ceil((cx - halfX - x0) / step - 0.5)));
                int b = std::min(ChunkSize - 1, int(std::floor((cx + halfX - x0) / step - 0.5)));
                if (a > b) continue;
                if (ch->kind == Kind::Full) {
                    count += uint64_t(b - a + 1);
                } else {
                    auto const& bits = *ch->bits;
                    if (a < 64) count += uint64_t(std::popcount(bits[size_t(y) * 2 + 0] & BitRangeMask(a, std::min(b, 63))));
                    if (b >= 64) count += uint64_t(std::popcount(bits[size_t(y) * 2 + 1] & BitRangeMask(std::max(a - 64, 0), b - 64)));
                }
            }
        }
    }
    return count;
}

void Terrain::CollectSolidCells(double cx, double cy, double radius, int lod, std::vector<std::pair<int64_t, int64_t>>& out,
                                size_t limit, std::vector<std::pair<int64_t, int64_t>>* remnants) {
    if (out.size() >= limit) return;
    lod = std::clamp(lod, 0, MaxLod);
    bool checkRemnants = remnants && lod > 0 && CellSize(lod) <= 64;
    double step = double(CellSize(lod));
    double worldW = double(ChunkWorldSize(lod));
    int nChunks = ChunksPerAxis(lod);
    double r2 = radius * radius;
    int cx0 = std::clamp(int(std::floor((cx - radius) / worldW)), 0, nChunks - 1);
    int cy0 = std::clamp(int(std::floor((cy - radius) / worldW)), 0, nChunks - 1);
    int cx1 = std::clamp(int(std::floor((cx + radius) / worldW)), 0, nChunks - 1);
    int cy1 = std::clamp(int(std::floor((cy + radius) / worldW)), 0, nChunks - 1);

    for (int cyi = cy0; cyi <= cy1 && out.size() < limit; ++cyi) {
        double y0 = double(cyi) * worldW;
        int ly0 = std::max(0, int(std::floor((cy - radius - y0) / step)));
        int ly1 = std::min(ChunkSize - 1, int(std::floor((cy + radius - y0) / step)));
        for (int cxi = cx0; cxi <= cx1 && out.size() < limit; ++cxi) {
            Chunk const* ch = GetChunk(lod, cxi, cyi);
            if (!ch || (ch->kind == Kind::Empty && !checkRemnants)) continue;
            double x0 = double(cxi) * worldW;
            int64_t baseX = int64_t(cxi) * ChunkSize;
            int64_t baseY = int64_t(cyi) * ChunkSize;
            for (int y = ly0; y <= ly1 && out.size() < limit; ++y) {
                double by0 = y0 + double(y) * step;
                double by1 = by0 + step;
                double dy = cy - std::clamp(cy, by0, by1);
                double rem = r2 - dy * dy;
                if (rem < 0.0) continue;
                double halfX = std::sqrt(rem);
                int a = std::max(0, int(std::floor((cx - halfX - x0) / step)));
                int b = std::min(ChunkSize - 1, int(std::floor((cx + halfX - x0) / step)));
                if (a > b) continue;
                for (int w = a >> 6; w <= (b >> 6) && out.size() < limit; ++w) {
                    int start = w * 64;
                    uint64_t range = BitRangeMask(std::max(0, a - start), std::min(63, b - start));
                    uint64_t row = ch->bits ? (*ch->bits)[size_t(y) * 2 + w] : (ch->kind == Kind::Full ? ~0ULL : 0ULL);
                    for (uint64_t solid = row & range; solid && out.size() < limit; solid &= solid - 1) {
                        out.emplace_back(baseX + start + std::countr_zero(solid), baseY + y);
                    }
                    if (!checkRemnants) continue;
                    // Coarse downsampling can discard the tips of a curved wall. Only probe
                    // air inside the same cutter footprint; solid tiles still need normal damage.
                    int gy = int((baseY + y) << lod);
                    int lastCx = -1;
                    Chunk const* base = nullptr;
                    for (uint64_t air = ~row & range; air; air &= air - 1) {
                        int64_t tx = baseX + start + std::countr_zero(air);
                        int gx = int(tx << lod);
                        if ((gx >> ChunkShift) != lastCx) {
                            lastCx = gx >> ChunkShift;
                            base = GetChunk(0, lastCx, gy >> ChunkShift);
                        }
                        if (HasBaseRock(*base, gx, gy, 1 << lod)) remnants->emplace_back(tx, baseY + y);
                    }
                }
            }
        }
    }
}

bool Terrain::IsSolidAt(int lod, int64_t tx, int64_t ty) const {
    if (lod < 0 || lod > MaxLod) return false;
    int64_t axisCells = MapSize >> lod;
    if (tx < 0 || ty < 0 || tx >= axisCells || ty >= axisCells) return false;
    int cx = int(tx >> ChunkShift);
    int cy = int(ty >> ChunkShift);
    Chunk const* ch = FindChunk(lod, cx, cy);
    if (!ch || ch->kind == Kind::Empty) return false;
    if (ch->kind == Kind::Full) return true;
    int lx = int(tx & (ChunkSize - 1));
    int ly = int(ty & (ChunkSize - 1));
    return (((*ch->bits)[size_t(ly) * 2 + (lx >> 6)] >> (lx & 63)) & 1ULL) != 0;
}

uint64_t Terrain::ClearCells(std::span<std::pair<int64_t, int64_t> const> cells) {
    if (cells.empty()) return 0;
    std::vector<std::pair<int, int>> dirtyChunks;
    uint64_t cleared = 0;

    for (auto [gx, gy] : cells) {
        if (gx < 0 || gy < 0 || gx >= MapSize || gy >= MapSize) continue;
        int cx = int(gx >> ChunkShift);
        int cy = int(gy >> ChunkShift);
        int lx = int(gx & (ChunkSize - 1));
        int ly = int(gy & (ChunkSize - 1));
        Chunk& chunk = EnsureChunk(0, cx, cy);
        chunk.lastUsedFrame = frameIndex;
        if (chunk.kind == Kind::Empty) continue;
        if (chunk.kind == Kind::Full) SetAllOnes(chunk);
        uint64_t& w = (*chunk.bits)[size_t(ly) * 2 + (lx >> 6)];
        uint64_t bit = 1ULL << (lx & 63);
        if (w & bit) {
            w &= ~bit;
            ++cleared;
            if (!chunk.modified) {
                chunk.modified = true;
                ++modifiedCount;
                if (unmodifiedCount > 0) --unmodifiedCount;
            }
            dirtyChunks.push_back({cx, cy});
        }
    }

    if (!dirtyChunks.empty()) {
        std::sort(dirtyChunks.begin(), dirtyChunks.end());
        dirtyChunks.erase(std::unique(dirtyChunks.begin(), dirtyChunks.end()), dirtyChunks.end());
        for (auto [cx, cy] : dirtyChunks) {
            Chunk& chunk = EnsureChunk(0, cx, cy);
            UpdateChunkKind(chunk);
            ++chunk.revision;
        }
        PropagateUpBatch(dirtyChunks);
    }
    return cleared;
}

uint64_t Terrain::ClearTiles(int lod, std::span<std::pair<int64_t, int64_t> const> tiles) {
    if (tiles.empty()) return 0;
    if (lod <= 0) return ClearCells(tiles);
    lod = std::clamp(lod, 0, MaxLod);
    int64_t step = int64_t(1) << lod;
    int64_t nTiles = MapSize >> lod;

    // Pre-generate any missing LOD 0 chunks in parallel.
    std::vector<ChunkKey> missingBase;
    for (auto [tx, ty] : tiles) {
        if (tx < 0 || ty < 0 || tx >= nTiles || ty >= nTiles) continue;
        int64_t gx0 = tx * step;
        int64_t gy0 = ty * step;
        int cx0 = int(gx0 >> ChunkShift);
        int cy0 = int(gy0 >> ChunkShift);
        int cx1 = int((gx0 + step - 1) >> ChunkShift);
        int cy1 = int((gy0 + step - 1) >> ChunkShift);
        for (int cy = cy0; cy <= cy1; ++cy) {
            for (int cx = cx0; cx <= cx1; ++cx) {
                if (!FindChunk(0, cx, cy)) missingBase.push_back({0, cx, cy});
            }
        }
    }
    if (!missingBase.empty()) GenerateBatch(missingBase);

    std::vector<std::pair<int, int>> dirtyChunks;
    uint64_t cleared = 0;

    for (auto [tx, ty] : tiles) {
        if (tx < 0 || ty < 0 || tx >= nTiles || ty >= nTiles) continue;
        int64_t gx0 = tx * step;
        int64_t gy0 = ty * step;
        int64_t gx1 = gx0 + step - 1;
        int64_t gy1 = gy0 + step - 1;
        int cx0 = int(gx0 >> ChunkShift);
        int cy0 = int(gy0 >> ChunkShift);
        int cx1 = int(gx1 >> ChunkShift);
        int cy1 = int(gy1 >> ChunkShift);

        for (int cy = cy0; cy <= cy1; ++cy) {
            int64_t chunkY0 = int64_t(cy) << ChunkShift;
            int ly0 = int(std::max<int64_t>(0, gy0 - chunkY0));
            int ly1 = int(std::min<int64_t>(ChunkSize - 1, gy1 - chunkY0));
            for (int cx = cx0; cx <= cx1; ++cx) {
                Chunk& chunk = EnsureChunk(0, cx, cy);
                chunk.lastUsedFrame = frameIndex;
                if (chunk.kind == Kind::Empty) continue;

                int64_t chunkX0 = int64_t(cx) << ChunkShift;
                int lx0 = int(std::max<int64_t>(0, gx0 - chunkX0));
                int lx1 = int(std::min<int64_t>(ChunkSize - 1, gx1 - chunkX0));

                uint64_t chunkCleared = 0;
                if (lx0 == 0 && lx1 == ChunkSize - 1 && ly0 == 0 && ly1 == ChunkSize - 1) {
                    if (chunk.kind == Kind::Full) {
                        chunkCleared = uint64_t(ChunkSize) * ChunkSize;
                    } else if (chunk.bits) {
                        for (uint64_t w : *chunk.bits) chunkCleared += uint64_t(std::popcount(w));
                    }
                    chunk.kind = Kind::Empty;
                    chunk.bits.reset();
                } else {
                    bool wasFull = (chunk.kind == Kind::Full);
                    if (wasFull) SetAllOnes(chunk);
                    auto& bits = *chunk.bits;
                    for (int y = ly0; y <= ly1; ++y) {
                        if (lx0 < 64) {
                            uint64_t& w0 = bits[size_t(y) * 2 + 0];
                            uint64_t old0 = w0;
                            ClearBitRange(w0, lx0, std::min(lx1, 63));
                            chunkCleared += uint64_t(std::popcount(old0 ^ w0));
                        }
                        if (lx1 >= 64) {
                            uint64_t& w1 = bits[size_t(y) * 2 + 1];
                            uint64_t old1 = w1;
                            ClearBitRange(w1, std::max(lx0 - 64, 0), lx1 - 64);
                            chunkCleared += uint64_t(std::popcount(old1 ^ w1));
                        }
                    }
                    if (!chunkCleared && wasFull) {
                        chunk.kind = Kind::Full;
                        chunk.bits.reset();
                    }
                }

                if (chunkCleared) {
                    if (!chunk.modified) {
                        chunk.modified = true;
                        ++modifiedCount;
                        if (unmodifiedCount > 0) --unmodifiedCount;
                    }
                    dirtyChunks.push_back({cx, cy});
                    cleared += chunkCleared;
                }
            }
        }
    }

    if (!dirtyChunks.empty()) {
        std::sort(dirtyChunks.begin(), dirtyChunks.end());
        dirtyChunks.erase(std::unique(dirtyChunks.begin(), dirtyChunks.end()), dirtyChunks.end());
        for (auto [cx, cy] : dirtyChunks) {
            Chunk& chunk = EnsureChunk(0, cx, cy);
            UpdateChunkKind(chunk);
            ++chunk.revision;
        }
        PropagateUpBatch(dirtyChunks);
    }
    return cleared;
}

uint64_t Terrain::CarveCircles(std::span<CarveCircle const> circles) {
    if (circles.empty()) return 0;
    double minX = double(MapSize), minY = double(MapSize);
    double maxX = 0.0, maxY = 0.0;
    for (auto const& c : circles) {
        minX = std::min(minX, c.x - c.radius);
        minY = std::min(minY, c.y - c.radius);
        maxX = std::max(maxX, c.x + c.radius);
        maxY = std::max(maxY, c.y + c.radius);
    }
    if (maxX < 0.0 || maxY < 0.0 || minX >= double(MapSize) || minY >= double(MapSize))
        return 0;

    int cx0 = std::clamp(int(std::floor(minX / ChunkSize)), 0, BaseChunks - 1);
    int cy0 = std::clamp(int(std::floor(minY / ChunkSize)), 0, BaseChunks - 1);
    int cx1 = std::clamp(int(std::floor(maxX / ChunkSize)), 0, BaseChunks - 1);
    int cy1 = std::clamp(int(std::floor(maxY / ChunkSize)), 0, BaseChunks - 1);

    // Pre-generate any missing LOD 0 chunks in parallel.
    std::vector<ChunkKey> missingBase;
    for (int cy = cy0; cy <= cy1; ++cy) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            if (!FindChunk(0, cx, cy)) missingBase.push_back({0, cx, cy});
        }
    }
    if (!missingBase.empty()) GenerateBatch(missingBase);

    std::vector<std::pair<int, int>> dirtyChunks;
    uint64_t totalCleared = 0;

    for (int cy = cy0; cy <= cy1; ++cy) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            Chunk& chunk = EnsureChunk(0, cx, cy);
            chunk.lastUsedFrame = frameIndex;
            if (chunk.kind == Kind::Empty) continue;
            uint64_t chunkCleared = 0;
            for (auto const& c : circles) {
                chunkCleared += CarveChunkCircle(chunk, 0, cx, cy, c);
                if (chunk.kind == Kind::Empty) break;
            }
            if (chunkCleared) {
                if (!chunk.modified) {
                    chunk.modified = true;
                    ++modifiedCount;
                    if (unmodifiedCount > 0) --unmodifiedCount;
                }
                ++chunk.revision;
                dirtyChunks.push_back({cx, cy});
                totalCleared += chunkCleared;
            }
        }
    }

    if (!dirtyChunks.empty()) {
        PropagateUpBatch(dirtyChunks);
    }
    return totalCleared;
}

void Terrain::SetupShakeTestTile(double tileCenterX, double tileCenterY) {
    constexpr double kClearRadius = 6.0;
    CarveCircle clear{tileCenterX, tileCenterY, kClearRadius};
    CarveCircles(std::span{&clear, size_t(1)});

    int64_t tx = int64_t(std::floor(tileCenterX));
    int64_t ty = int64_t(std::floor(tileCenterY));
    if (tx < 0 || ty < 0 || tx >= MapSize || ty >= MapSize) return;

    int cx = int(tx >> ChunkShift);
    int cy = int(ty >> ChunkShift);
    int lx = int(tx & (ChunkSize - 1));
    int ly = int(ty & (ChunkSize - 1));
    Chunk& chunk = EnsureChunk(0, cx, cy);
    if (chunk.kind == Kind::Full) SetAllOnes(chunk);
    if (!chunk.bits) {
        chunk.bits = std::make_unique<std::array<uint64_t, ChunkSize * 2>>();
        chunk.bits->fill(0);
    }
    chunk.kind = Kind::Mixed;
    (*chunk.bits)[size_t(ly) * 2 + (lx >> 6)] |= 1ULL << (lx & 63);
    if (!chunk.modified) {
        chunk.modified = true;
        ++modifiedCount;
        if (unmodifiedCount > 0) --unmodifiedCount;
    }
    ++chunk.revision;
    std::vector<std::pair<int, int>> dirty{{cx, cy}};
    PropagateUpBatch(dirty);
}

int Terrain::EraseStroke(double x0, double y0, double x1, double y1, double radius) {
    radius = std::max(0.5, radius);
    CarveCapsule cap{
        x0, y0, x1, y1, radius, radius * radius,
        std::min(x0, x1) - radius, std::min(y0, y1) - radius,
        std::max(x0, x1) + radius, std::max(y0, y1) + radius
    };
    if (cap.maxX < 0.0 || cap.maxY < 0.0 || cap.minX >= double(MapSize) || cap.minY >= double(MapSize))
        return 0;

    int touched = 0;

    if (radius > 256.0) {
        giantCarves.push_back(cap);
        for (auto& [key, chunk] : chunks) {
            int lod = int(key >> 48);
            int cx = int(key & 0xFFFFFFu);
            int cy = int((key >> 24) & 0xFFFFFFu);
            double worldW = double(ChunkWorldSize(lod));
            double wx0 = double(cx) * worldW;
            double wy0 = double(cy) * worldW;
            if (wx0 + worldW < cap.minX || wx0 > cap.maxX || wy0 + worldW < cap.minY || wy0 > cap.maxY)
                continue;
            if (CarveChunkBits(chunk, lod, cx, cy, cap)) {
                ++chunk.revision;
                ++touched;
            }
        }
        return touched;
    }

    int cx0 = std::clamp(int(std::floor(cap.minX / ChunkSize)), 0, BaseChunks - 1);
    int cy0 = std::clamp(int(std::floor(cap.minY / ChunkSize)), 0, BaseChunks - 1);
    int cx1 = std::clamp(int(std::floor(cap.maxX / ChunkSize)), 0, BaseChunks - 1);
    int cy1 = std::clamp(int(std::floor(cap.maxY / ChunkSize)), 0, BaseChunks - 1);

    std::vector<std::pair<int, int>> dirtyChunks;
    for (int cy = cy0; cy <= cy1; ++cy) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            double centerX = (double(cx) + 0.5) * ChunkSize;
            double centerY = (double(cy) + 0.5) * ChunkSize;
            double halfDiag = double(ChunkSize) * 0.7071067811865476 + 1.0;
            double d = std::sqrt(SegmentDist2(centerX, centerY, cap.ax, cap.ay, cap.bx, cap.by));
            if (d - halfDiag > cap.radius) continue;

            if (d + halfDiag <= cap.radius) {
                uint64_t key = ChunkKey{0, cx, cy}.Pack();
                auto [it, inserted] = chunks.try_emplace(key);
                auto& chunk = it->second;
                bool wasNonEmpty = inserted || chunk.kind != Kind::Empty;
                chunk.kind = Kind::Empty;
                chunk.bits.reset();
                chunk.lastUsedFrame = frameIndex;
                if (!chunk.modified) {
                    chunk.modified = true;
                    ++modifiedCount;
                    if (!inserted && unmodifiedCount > 0) --unmodifiedCount;
                }
                if (wasNonEmpty) {
                    ++chunk.revision;
                    dirtyChunks.push_back({cx, cy});
                    ++touched;
                }
                continue;
            }

            Chunk& chunk = EnsureChunk(0, cx, cy);
            chunk.lastUsedFrame = frameIndex;
            if (CarveChunkBits(chunk, 0, cx, cy, cap)) {
                if (!chunk.modified) {
                    chunk.modified = true;
                    ++modifiedCount;
                    if (unmodifiedCount > 0) --unmodifiedCount;
                }
                ++chunk.revision;
                dirtyChunks.push_back({cx, cy});
                ++touched;
            }
        }
    }

    if (!dirtyChunks.empty()) {
        PropagateUpBatch(dirtyChunks);
    }
    return touched;
}

void Terrain::TrimCache() {
    if (unmodifiedCount <= MaxUnmodifiedChunks) return;
    uint64_t cutoff = frameIndex > 60 ? frameIndex - 60 : 0;
    for (auto it = chunks.begin(); it != chunks.end() && unmodifiedCount > MaxUnmodifiedChunks / 2;) {
        int lod = int(it->first >> 48);
        if (lod < FallbackLod && !it->second.modified && it->second.lastUsedFrame < cutoff) {
            it = chunks.erase(it);
            --unmodifiedCount;
        } else {
            ++it;
        }
    }
}

} // namespace terraex2
