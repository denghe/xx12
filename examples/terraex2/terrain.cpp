#include "terrain.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace terraex2 {
namespace {

struct Asteroid {
    float cx, cy;
    float baseR;
    float maxR;
    float minR;
    float noiseAmp;
    float noiseFreq;
    uint32_t seed;
    bool primary;
};

inline uint32_t HashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

inline float Hash2D(int ix, int iy, uint32_t seed) {
    uint32_t h = uint32_t(ix) * 374761393u ^ uint32_t(iy) * 668265263u ^ seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) * (1.f / 16777215.f);
}

inline float ValueNoise2D(float x, float y, uint32_t seed) {
    int ix = int(std::floor(x));
    int iy = int(std::floor(y));
    float fx = x - float(ix);
    float fy = y - float(iy);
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

inline float Ridged2D(float x, float y, uint32_t seed) {
    float n = ValueNoise2D(x, y, seed);
    return std::abs(n * 2.f - 1.f);
}

std::vector<Asteroid> const& BuildAsteroids(uint32_t seed) {
    static uint32_t cachedSeed = 0;
    static std::vector<Asteroid> list;
    if (!list.empty() && cachedSeed == seed) return list;
    cachedSeed = seed;
    list.clear();
    list.reserve(30);

    // Primary giant super-asteroid in the center of the 131,072 x 131,072 world.
    list.push_back({65536.f, 65536.f, 43000.f, 54500.f, 30000.f, 10500.f, 1.f / 13500.f, seed ^ 0xA1B2C3D4u, true});

    // Satellite asteroids scattered around the outer belt.
    constexpr float TwoPi = 6.283185307f;
    for (int i = 0; i < 28; ++i) {
        uint32_t s = HashU32(seed + uint32_t(i + 1) * 0x9e3779b9u);
        float angle = (float(i) + 0.15f + 0.7f * (float(s & 0xFFFFu) / 65535.f)) * (TwoPi / 28.f);
        float ring = 51500.f + 11000.f * (float((s >> 16) & 0xFFFFu) / 65535.f);
        float cx = 65536.f + std::cos(angle) * ring;
        float cy = 65536.f + std::sin(angle) * ring;
        uint32_t s2 = HashU32(s ^ 0x517cc1b7u);
        float r = 1800.f + 5600.f * (float(s2 & 0xFFFFu) / 65535.f);
        float amp = r * 0.28f;
        float margin = r + amp + 200.f;
        cx = std::clamp(cx, margin, float(Terrain::MapSize) - margin);
        cy = std::clamp(cy, margin, float(Terrain::MapSize) - margin);
        list.push_back({cx, cy, r, r + amp, std::max(0.f, r - amp), amp, 1.f / std::max(600.f, r * 0.65f), s2, false});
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

inline bool InsideHomeCarve(float wx, float wy) {
    // Sculpted starting cavern right at HomePos so the initial view is immediately dramatic.
    float dx = wx - (65536.f + 35200.f);
    float dy = wy - (65536.f - 4800.f);
    if (std::abs(dx) > 520.f || std::abs(dy) > 360.f) return false;
    if (dx * dx + dy * dy <= 72.f * 72.f) return true;
    if (SegmentDist2(dx, dy, -190.0, 95.0, 40.0, -55.0) <= 52.0 * 52.0) return true;
    if (SegmentDist2(dx, dy, 40.0, -55.0, 480.0, -140.0) <= 68.0 * 68.0) return true;
    if (SegmentDist2(dx, dy, -40.0, 25.0, 145.0, 145.0) <= 22.0 * 22.0) return true;
    return false;
}

inline bool InsideFissure(float wx, float wy, float step, uint32_t seed) {
    // Multi-scale ridged channels, Nyquist band-limited by LOD step to avoid sub-pixel aliasing.
    float n1 = Ridged2D(wx * (1.f / 6800.f) + 11.3f, wy * (1.f / 6800.f) - 4.7f, seed ^ 0x101u);
    if (n1 < 0.068f) return true;
    if (step <= 32.f) {
        float n2 = Ridged2D(wx * (1.f / 1450.f) - 7.1f, wy * (1.f / 1450.f) + 19.4f, seed ^ 0x202u);
        if (n2 < 0.055f) return true;
    }
    if (step <= 4.f) {
        float n3 = Ridged2D(wx * (1.f / 260.f) + 3.2f, wy * (1.f / 260.f) + 8.9f, seed ^ 0x303u);
        if (n3 < 0.050f) return true;
    }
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

inline void ClearBitRange(uint64_t& w, int a, int b) {
    uint64_t mask = (~0ULL >> (63 - (b - a))) << a;
    w &= ~mask;
}

inline void SetAllOnes(Terrain::Chunk& chunk) {
    if (!chunk.bits) chunk.bits = std::make_unique<std::array<uint64_t, Terrain::ChunkSize * 2>>();
    chunk.bits->fill(~0ULL);
    chunk.kind = Terrain::Kind::Mixed;
}

} // namespace

void Terrain::Reset(uint32_t seed) {
    worldSeed = seed;
    chunks.clear();
    giantCarves.clear();
    modifiedCount = 0;
    unmodifiedCount = 0;
    frameIndex = 0;
    BuildAsteroids(worldSeed);
}

Terrain::Chunk const* Terrain::FindChunk(int lod, int cx, int cy) const {
    int n = ChunksPerAxis(lod);
    if (unsigned(lod) > unsigned(MaxLod) || unsigned(cx) >= unsigned(n) || unsigned(cy) >= unsigned(n))
        return nullptr;
    auto it = chunks.find(ChunkKey{uint8_t(lod), cx, cy}.Pack());
    return it == chunks.end() ? nullptr : &it->second;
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

void Terrain::GenerateChunk(Chunk& out, int lod, int cx, int cy) const {
    auto const& asteroids = BuildAsteroids(worldSeed);
    double step = double(CellSize(lod));
    double worldW = double(ChunkWorldSize(lod));
    double x0 = double(cx) * worldW;
    double y0 = double(cy) * worldW;
    double centerX = x0 + worldW * 0.5;
    double centerY = y0 + worldW * 0.5;
    double halfDiag = worldW * 0.7071067811865476 + step;

    // 1. Check giant carves for whole-chunk instant empty culling.
    std::vector<CarveCapsule const*> activeCarves;
    for (auto const& cap : giantCarves) {
        if (x0 + worldW < cap.minX || x0 > cap.maxX || y0 + worldW < cap.minY || y0 > cap.maxY)
            continue;
        double d2 = SegmentDist2(centerX, centerY, cap.ax, cap.ay, cap.bx, cap.by);
        double d = std::sqrt(d2);
        if (d + halfDiag <= cap.radius) {
            out.kind = Kind::Empty;
            out.bits.reset();
            return;
        }
        if (d - halfDiag <= cap.radius) activeCarves.push_back(&cap);
    }

    // 2. Filter asteroids whose outer bound intersects this chunk.
    std::vector<Asteroid const*> activeAst;
    bool definitelyInsidePrimary = false;
    for (auto const& a : asteroids) {
        double dx = centerX - a.cx, dy = centerY - a.cy;
        double d = std::sqrt(dx * dx + dy * dy);
        if (d > double(a.maxR) + halfDiag) continue;
        activeAst.push_back(&a);
        if (d + halfDiag < double(a.minR)) definitelyInsidePrimary = true;
    }
    if (activeAst.empty()) {
        out.kind = Kind::Empty;
        out.bits.reset();
        return;
    }

    bool checkHome = std::abs(centerX - (65536.0 + 35200.0)) < halfDiag + 550.0 &&
                     std::abs(centerY - (65536.0 - 4800.0)) < halfDiag + 400.0;

    std::array<uint64_t, ChunkSize * 2> temp{};
    uint64_t anyOne = 0;
    uint64_t allOne = ~0ULL;

    for (int y = 0; y < ChunkSize; ++y) {
        float wy = float(y0 + (double(y) + 0.5) * step);
        uint64_t w0 = 0, w1 = 0;
        for (int x = 0; x < ChunkSize; ++x) {
            float wx = float(x0 + (double(x) + 0.5) * step);
            bool solid = definitelyInsidePrimary;
            if (!solid) {
                for (auto const* a : activeAst) {
                    float dx = wx - a->cx, dy = wy - a->cy;
                    float d2 = dx * dx + dy * dy;
                    if (d2 > a->maxR * a->maxR) continue;
                    if (d2 < a->minR * a->minR) { solid = true; break; }
                    float n1 = ValueNoise2D(wx * a->noiseFreq, wy * a->noiseFreq, a->seed);
                    float n2 = ValueNoise2D(wx * a->noiseFreq * 2.7f + 13.f, wy * a->noiseFreq * 2.7f - 9.f, a->seed ^ 0x5555u);
                    float r = a->baseR + a->noiseAmp * ((n1 - 0.5f) * 1.45f + (n2 - 0.5f) * 0.55f);
                    if (d2 < r * r) { solid = true; break; }
                }
            }
            if (solid) {
                if ((checkHome && InsideHomeCarve(wx, wy)) || InsideFissure(wx, wy, float(step), worldSeed)) {
                    solid = false;
                } else if (!activeCarves.empty()) {
                    for (auto const* cap : activeCarves) {
                        if (SegmentDist2(wx, wy, cap->ax, cap->ay, cap->bx, cap->by) <= cap->radius2) {
                            solid = false;
                            break;
                        }
                    }
                }
            }
            if (solid) {
                if (x < 64) w0 |= (1ULL << x);
                else w1 |= (1ULL << (x - 64));
            }
        }
        temp[size_t(y) * 2 + 0] = w0;
        temp[size_t(y) * 2 + 1] = w1;
        anyOne |= (w0 | w1);
        allOne &= (w0 & w1);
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

    double d2 = SegmentDist2(centerX, centerY, cap.ax, cap.ay, cap.bx, cap.by);
    double d = std::sqrt(d2);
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

    // Fast path for a single circle (ax == bx && ay == by): clear exact horizontal chord per row.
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

void Terrain::PropagateUp(int cx0, int cy0) {
    int cx = cx0, cy = cy0;
    for (int lod = 0; lod < MaxLod; ++lod) {
        Chunk const& child = EnsureChunk(lod, cx, cy);
        int pcx = cx >> 1, pcy = cy >> 1;
        int qx = cx & 1, qy = cy & 1;
        Chunk& parent = EnsureChunk(lod + 1, pcx, pcy);
        if (!parent.modified) {
            parent.modified = true;
            ++modifiedCount;
            if (unmodifiedCount > 0) --unmodifiedCount;
        }

        // Fast-path when parent is already uniform and matches child.
        if (parent.kind == child.kind && child.kind != Kind::Mixed) {
            ++parent.revision;
            cx = pcx; cy = pcy;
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
            constexpr uint64_t maskEven = 0x5555555555555555ULL;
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
                    // >= 2 of 4 bits set
                    uint64_t m = (a & b) | (c & d) | ((a | b) & (c | d));
                    return CompactEvenBits(m);
                };
                uint64_t packed = uint64_t(maj(r0Lo, r1Lo)) | (uint64_t(maj(r0Hi, r1Hi)) << 32);
                pbits[size_t(rowBase + y) * 2 + qx] = packed;
            }
        }
        UpdateChunkKind(parent);
        ++parent.revision;
        parent.lastUsedFrame = frameIndex;
        cx = pcx; cy = pcy;
    }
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

    // Large cosmic strokes (> 256 points radius): record capsule for lazy generation
    // and carve all currently cached chunks across all LODs immediately.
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

    // Standard / fine close-up strokes: edit LOD 0 directly and propagate up LOD 1..MaxLod.
    int cx0 = std::clamp(int(std::floor(cap.minX / ChunkSize)), 0, BaseChunks - 1);
    int cy0 = std::clamp(int(std::floor(cap.minY / ChunkSize)), 0, BaseChunks - 1);
    int cx1 = std::clamp(int(std::floor(cap.maxX / ChunkSize)), 0, BaseChunks - 1);
    int cy1 = std::clamp(int(std::floor(cap.maxY / ChunkSize)), 0, BaseChunks - 1);

    for (int cy = cy0; cy <= cy1; ++cy) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            double centerX = (double(cx) + 0.5) * ChunkSize;
            double centerY = (double(cy) + 0.5) * ChunkSize;
            double halfDiag = double(ChunkSize) * 0.7071067811865476 + 1.0;
            double d = std::sqrt(SegmentDist2(centerX, centerY, cap.ax, cap.ay, cap.bx, cap.by));
            if (d - halfDiag > cap.radius) continue;

            // If fully enclosed by brush, set Empty directly without procedural generation!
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
                    PropagateUp(cx, cy);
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
                PropagateUp(cx, cy);
                ++touched;
            }
        }
    }
    return touched;
}

void Terrain::TrimCache() {
    if (unmodifiedCount <= MaxUnmodifiedChunks) return;
    // Evict unmodified chunks not used in the last 60 frames.
    uint64_t cutoff = frameIndex > 60 ? frameIndex - 60 : 0;
    for (auto it = chunks.begin(); it != chunks.end() && unmodifiedCount > MaxUnmodifiedChunks / 2;) {
        if (!it->second.modified && it->second.lastUsedFrame < cutoff) {
            it = chunks.erase(it);
            --unmodifiedCount;
        } else {
            ++it;
        }
    }
}

} // namespace terraex2
