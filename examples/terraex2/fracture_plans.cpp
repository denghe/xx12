#include "fracture_plans.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <numbers>

namespace terraex2 {

namespace {

constexpr float kTau = float(2.0 * std::numbers::pi);

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0xA341316Cu) {}
    uint32_t NextU32() {
        uint32_t x = s;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        s = x;
        return x;
    }
    float NextF() {
        return float(NextU32() & 0x00FFFFFFu) * (1.0f / 16777216.0f);
    }
    float Range(float lo, float hi) {
        return lo + (hi - lo) * NextF();
    }
};

struct Pt {
    float x{}, y{};
};

struct ClipVert {
    float x{}, y{};
    int owner{-1}; // neighbor seed index owning outgoing edge; -1 = outer tile border
};

void GenerateSeeds(int planIdx, int count, Rng& rng, std::vector<Pt>& seeds, Pt& impactFocus) {
    seeds.clear();
    seeds.reserve(size_t(count));

    const float minDist = 0.22f / std::sqrt(float(std::max(1, count)));
    auto tooClose = [&](float x, float y, float spacingScale) -> bool {
        float lim = minDist * spacingScale;
        float lim2 = lim * lim;
        for (auto const& q : seeds) {
            float dx = x - q.x, dy = y - q.y;
            if (dx * dx + dy * dy < lim2) return true;
        }
        return false;
    };
    auto tryAdd = [&](float x, float y, float spacingScale = 1.0f) -> bool {
        if (x < 0.008f || x > 0.992f || y < 0.008f || y > 0.992f) return false;
        if (tooClose(x, y, spacingScale)) return false;
        seeds.push_back({x, y});
        return true;
    };

    // Pack a dense hub of tiny grains; the surrounding anchors stay far apart
    // so the Voronoi partition mixes huge slabs with pulverized crumbs.
    constexpr float kClusterSpacing = 0.16f;
    auto addCluster = [&](Pt center, int want, float spacingScale, float power) {
        if (want <= 0) return;
        float spacing = minDist * spacingScale;
        float radius = std::min(0.24f, std::max(0.025f, spacing * std::sqrt(float(want)) * 1.35f));
        int placed = 0, tries = 0;
        while (placed < want && tries < want * 64) {
            ++tries;
            float ang = rng.Range(0.f, kTau);
            float rad = std::pow(rng.NextF(), power) * radius;
            if (tryAdd(center.x + std::cos(ang) * rad, center.y + std::sin(ang) * rad, spacingScale)) ++placed;
        }
    };
    auto addSparseAnchors = [&](int want, float spacingScale) {
        int placed = 0, tries = 0;
        while (placed < want && tries < want * 128) {
            ++tries;
            float scale = (tries > want * 64) ? spacingScale * 0.55f : spacingScale;
            float x = rng.Range(0.02f, 0.98f);
            float y = rng.Range(0.02f, 0.98f);
            if (tryAdd(x, y, scale)) ++placed;
        }
    };

    int sparseCount = std::clamp(int(std::lround(count * 0.28)), 3, 14);
    if (sparseCount > count - 4) sparseCount = std::max(1, count - 4);
    int clusterCount = count - sparseCount;

    const int archetype = planIdx & 3;
    if (archetype == 0) {
        // Archetype 0: Radial impact — one pulverized hub with huge outer slabs.
        float edgePick = rng.NextF();
        if (edgePick < 0.35f) impactFocus = {rng.Range(0.22f, 0.78f), rng.Range(0.16f, 0.34f)};
        else if (edgePick < 0.65f) impactFocus = {rng.Range(0.18f, 0.38f), rng.Range(0.22f, 0.78f)};
        else impactFocus = {rng.Range(0.28f, 0.72f), rng.Range(0.28f, 0.72f)};
        addCluster(impactFocus, clusterCount, kClusterSpacing, 1.35f);
        addSparseAnchors(sparseCount, 1.85f);
    } else if (archetype == 1) {
        // Archetype 1: Basalt mosaic — big widely-spaced blocks plus a crushed pocket.
        impactFocus = {rng.Range(0.25f, 0.75f), rng.Range(0.25f, 0.75f)};
        addSparseAnchors(sparseCount, 2.15f);
        Pt pocket{rng.Range(0.20f, 0.80f), rng.Range(0.20f, 0.80f)};
        addCluster(pocket, clusterCount, kClusterSpacing, 1.2f);
        if (int(seeds.size()) < count)
            addCluster(pocket, count - int(seeds.size()), kClusterSpacing * 0.85f, 1.0f);
    } else if (archetype == 2) {
        // Archetype 2: Shear fault — a dense crushed knot on the fault, giant slabs at its sides.
        impactFocus = {rng.Range(0.20f, 0.80f), rng.Range(0.20f, 0.80f)};
        float theta = rng.Range(0.f, kTau);
        float ca = std::cos(theta), sa = std::sin(theta);
        auto faultPoint = [&]() {
            float t = rng.Range(-0.34f, 0.34f);
            float n = rng.Range(-0.035f, 0.035f);
            return Pt{
                std::clamp(0.5f + ca * t - sa * n, 0.12f, 0.88f),
                std::clamp(0.5f + sa * t + ca * n, 0.12f, 0.88f)
            };
        };
        int mainCount = (clusterCount >= 8) ? std::max(6, int(std::lround(clusterCount * 0.80))) : clusterCount;
        addCluster(faultPoint(), mainCount, kClusterSpacing, 1.25f);
        if (clusterCount > mainCount) addCluster(faultPoint(), clusterCount - mainCount, kClusterSpacing * 1.3f, 1.1f);
        addSparseAnchors(sparseCount, 2.0f);
    } else {
        // Archetype 3: Multi-focus crumble — one dense rubble hub + a few minor hubs + giant slabs.
        int hubs = 2 + int(rng.NextU32() & 1u);
        Pt hubPts[3]{};
        for (int h = 0; h < hubs; ++h) hubPts[h] = {rng.Range(0.20f, 0.80f), rng.Range(0.20f, 0.80f)};
        impactFocus = hubPts[0];
        int mainCount = (clusterCount >= 8) ? std::max(6, int(std::lround(clusterCount * 0.78))) : clusterCount;
        addCluster(hubPts[0], mainCount, kClusterSpacing, 1.25f);
        int remaining = clusterCount - mainCount;
        for (int h = 1; h < hubs && remaining > 0; ++h) {
            int want = (h + 1 == hubs) ? remaining : std::max(1, remaining / (hubs - h));
            addCluster(hubPts[h], want, kClusterSpacing * 1.25f, 1.1f);
            remaining -= want;
        }
        addSparseAnchors(sparseCount, 1.95f);
    }

    // Guaranteed fallback fill if rejection sampling came up short.
    int guard = 0;
    while (int(seeds.size()) < count && guard < count * 256) {
        ++guard;
        float x = rng.Range(0.01f, 0.99f);
        float y = rng.Range(0.01f, 0.99f);
        float scale = guard > count * 128 ? 0.05f : kClusterSpacing;
        if (!tooClose(x, y, scale) || guard > count * 200) {
            seeds.push_back({x, y});
        }
    }
}

void ClipPolygonBySeed(std::vector<ClipVert>& poly, std::vector<ClipVert>& nextPoly, Pt si, Pt sj, int j) {
    double nx = double(si.x) - double(sj.x); // inward toward seed i
    double ny = double(si.y) - double(sj.y);
    double d2 = nx * nx + ny * ny;
    if (d2 < 1e-14) return;

    double mx = (double(si.x) + double(sj.x)) * 0.5;
    double my = (double(si.y) + double(sj.y)) * 0.5;
    auto side = [&](ClipVert const& v) { return (double(v.x) - mx) * nx + (double(v.y) - my) * ny; };
    auto intersect = [&](ClipVert a, ClipVert b, double da, double db, int owner) -> ClipVert {
        double denom = da - db;
        double t = std::abs(denom) > 1e-15 ? std::clamp(da / denom, 0.0, 1.0) : 0.5;
        return {
            float(double(a.x) + (double(b.x) - double(a.x)) * t),
            float(double(a.y) + (double(b.y) - double(a.y)) * t),
            owner
        };
    };

    nextPoly.clear();
    size_t m = poly.size();
    for (size_t k = 0; k < m; ++k) {
        ClipVert a = poly[k];
        ClipVert b = poly[(k + 1) % m];
        double da = side(a);
        double db = side(b);
        bool inA = da >= -1e-9;
        bool inB = db >= -1e-9;
        if (inA && inB) {
            nextPoly.push_back(a);
        } else if (inA && !inB) {
            nextPoly.push_back(a);
            nextPoly.push_back(intersect(a, b, da, db, j));
        } else if (!inA && inB) {
            nextPoly.push_back(intersect(a, b, da, db, a.owner));
        }
    }

    // Deduplicate consecutive coincident vertices while preserving edge owner tags.
    poly.clear();
    for (size_t k = 0; k < nextPoly.size(); ++k) {
        ClipVert cur = nextPoly[k];
        if (!poly.empty()) {
            float dx = cur.x - poly.back().x;
            float dy = cur.y - poly.back().y;
            if (dx * dx + dy * dy < 1e-12f) {
                poly.back().owner = cur.owner;
                continue;
            }
        }
        poly.push_back(cur);
    }
    if (poly.size() >= 2) {
        float dx = poly.front().x - poly.back().x;
        float dy = poly.front().y - poly.back().y;
        if (dx * dx + dy * dy < 1e-12f) {
            poly.pop_back();
        }
    }
}

float ComputeMaxRadius(std::vector<ClipVert> const& poly, Pt si) {
    float maxR2 = 0.f;
    for (auto const& v : poly) {
        float dx = v.x - si.x;
        float dy = v.y - si.y;
        maxR2 = std::max(maxR2, dx * dx + dy * dy);
    }
    return std::sqrt(maxR2);
}

} // namespace

FracturePlanSet BuildFracturePlans(int shardCount) {
    auto t0 = std::chrono::steady_clock::now();

    FracturePlanSet out{};
    out.requestedShards = std::clamp(shardCount, Ship::MinFractureShards, Ship::MaxFractureShards);
    out.minPlanArea = std::numeric_limits<float>::max();
    out.maxPlanArea = 0.0f;

    const int n = out.requestedShards;
    out.shards.reserve(size_t(n) * Ship::FracturePlanCount);
    out.verts.reserve(size_t(n) * 18u * Ship::FracturePlanCount);

    std::vector<Pt> seeds;
    std::vector<ClipVert> poly, nextPoly;
    poly.reserve(32);
    nextPoly.reserve(32);

    const int gridDim = std::clamp(int(std::ceil(std::sqrt(float(n)))), 4, 24);
    const float cellW = 1.0f / float(gridDim);
    std::vector<std::vector<int>> grid(size_t(gridDim * gridDim));

    for (int p = 0; p < Ship::FracturePlanCount; ++p) {
        Rng rng(0x51F7C3A1u ^ uint32_t(p * 0x9E3779B9u) ^ uint32_t(n * 0x85EBCA6Bu));
        Pt imp{0.5f, 0.5f};
        GenerateSeeds(p, n, rng, seeds, imp);
        const int numSeeds = int(seeds.size());

        // Populate spatial grid for exact radius-bounded neighbor clipping.
        for (auto& bucket : grid) bucket.clear();
        for (int i = 0; i < numSeeds; ++i) {
            int gx = std::clamp(int(seeds[size_t(i)].x * float(gridDim)), 0, gridDim - 1);
            int gy = std::clamp(int(seeds[size_t(i)].y * float(gridDim)), 0, gridDim - 1);
            grid[size_t(gy * gridDim + gx)].push_back(i);
        }

        FracturePlanRange range{};
        range.firstVert = uint32_t(out.verts.size());
        range.firstShard = uint32_t(out.shards.size());
        float areaSum = 0.f;

        for (int i = 0; i < numSeeds; ++i) {
            poly.assign({
                {0.f, 0.f, -1},
                {1.f, 0.f, -1},
                {1.f, 1.f, -1},
                {0.f, 1.f, -1},
            });

            Pt si = seeds[size_t(i)];
            int gx0 = std::clamp(int(si.x * float(gridDim)), 0, gridDim - 1);
            int gy0 = std::clamp(int(si.y * float(gridDim)), 0, gridDim - 1);
            float maxR = ComputeMaxRadius(poly, si);

            for (int ring = 0; ring < gridDim && poly.size() >= 3; ++ring) {
                if (ring > 0) {
                    // Any seed outside rings 0..ring-1 is at least dMin from si.
                    // By triangle inequality, if dMin >= 2 * maxR, it cannot clip poly.
                    float xLo = float(gx0 - (ring - 1)) * cellW;
                    float xHi = float(gx0 + ring) * cellW;
                    float yLo = float(gy0 - (ring - 1)) * cellW;
                    float yHi = float(gy0 + ring) * cellW;
                    float dMin = std::min({si.x - xLo, xHi - si.x, si.y - yLo, yHi - si.y});
                    if (dMin > 2.0f * maxR + 1e-4f) break;
                }

                int minGx = std::max(0, gx0 - ring);
                int maxGx = std::min(gridDim - 1, gx0 + ring);
                int minGy = std::max(0, gy0 - ring);
                int maxGy = std::min(gridDim - 1, gy0 + ring);
                bool clippedAny = false;

                for (int gy = minGy; gy <= maxGy && poly.size() >= 3; ++gy) {
                    for (int gx = minGx; gx <= maxGx && poly.size() >= 3; ++gx) {
                        if (ring > 0 && gx != minGx && gx != maxGx && gy != minGy && gy != maxGy) {
                            continue; // interior cell already processed in earlier ring
                        }
                        auto const& bucket = grid[size_t(gy * gridDim + gx)];
                        for (int j : bucket) {
                            if (j == i) continue;
                            Pt sj = seeds[size_t(j)];
                            float dx = sj.x - si.x, dy = sj.y - si.y;
                            if (dx * dx + dy * dy > (2.0f * maxR + 1e-4f) * (2.0f * maxR + 1e-4f)) continue;
                            ClipPolygonBySeed(poly, nextPoly, si, sj, j);
                            clippedAny = true;
                            if (poly.size() < 3) break;
                        }
                    }
                }
                if (clippedAny && poly.size() >= 3) {
                    maxR = ComputeMaxRadius(poly, si);
                }
            }

            if (poly.size() < 3) continue;

            // Exact signed area & area-weighted centroid (strictly inside convex poly).
            double signed2A = 0.0;
            double wx = 0.0, wy = 0.0;
            size_t m = poly.size();
            for (size_t k = 0; k < m; ++k) {
                auto const& a = poly[k];
                auto const& b = poly[(k + 1) % m];
                double cross = double(a.x) * double(b.y) - double(b.x) * double(a.y);
                signed2A += cross;
                wx += (double(a.x) + double(b.x)) * cross;
                wy += (double(a.y) + double(b.y)) * cross;
            }
            float absArea = float(0.5 * std::abs(signed2A));
            if (absArea < 1e-7f) continue;

            float cx = float(wx / (3.0 * signed2A));
            float cy = float(wy / (3.0 * signed2A));
            cx = std::clamp(cx, 0.f, 1.f);
            cy = std::clamp(cy, 0.f, 1.f);

            uint32_t shardIdx = uint32_t(out.shards.size());
            uint32_t addedVerts = 0u;
            for (size_t k = 0; k < m; ++k) {
                ClipVert a = poly[k];
                ClipVert b = poly[(k + 1) % m];
                float sx = b.x - a.x, sy = b.y - a.y;
                float slen = std::hypot(sx, sy);
                if (slen < 1e-5f) continue;
                float cross = std::abs(sx * (cy - a.y) - sy * (cx - a.x));
                float alt = cross / slen;
                float crackFlag = (a.owner >= 0) ? 1.0f : 0.0f;
                out.verts.push_back({0.f, 0.f, cx, cy, alt, crackFlag, shardIdx});
                out.verts.push_back({a.x - cx, a.y - cy, a.x, a.y, 0.f, crackFlag, shardIdx});
                out.verts.push_back({b.x - cx, b.y - cy, b.x, b.y, 0.f, crackFlag, shardIdx});
                addedVerts += 3u;
            }
            if (addedVerts < 3u) continue;

            float rx = cx - imp.x;
            float ry = cy - imp.y;
            float rlen = std::hypot(rx, ry);
            if (rlen < 1e-4f) {
                float ang = rng.Range(0.f, kTau);
                rx = std::cos(ang);
                ry = std::sin(ang);
                rlen = 0.05f;
            } else {
                rx /= rlen;
                ry /= rlen;
            }

            FractureShardMeta meta{};
            meta.cx = cx;
            meta.cy = cy;
            meta.dirX = rx;
            meta.dirY = ry;
            meta.radialDist = rlen;
            meta.rotSeed = rng.Range(-1.0f, 1.0f);
            meta.shade = std::clamp(0.95f + (-(cx - 0.5f) - (cy - 0.5f)) * 0.11f + rng.Range(-0.04f, 0.04f), 0.86f, 1.05f);
            meta.lifeMul = rng.Range(0.76f, 1.12f);
            out.shards.push_back(meta);
            areaSum += absArea;
        }

        range.vertCount = uint32_t(out.verts.size()) - range.firstVert;
        range.shardCount = uint32_t(out.shards.size()) - range.firstShard;
        range.areaSum = areaSum;
        out.plans[size_t(p)] = range;
        out.minPlanArea = std::min(out.minPlanArea, areaSum);
        out.maxPlanArea = std::max(out.maxPlanArea, areaSum);
    }

    auto t1 = std::chrono::steady_clock::now();
    out.buildMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return out;
}

} // namespace terraex2
