#include "tiles.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace terraex {
using namespace xx::literals;
namespace {

constexpr float eps = 0.085f;                     // closing / fillet radius, in cells
constexpr float bridgeR = CircleRadius + eps;     // dilation radius of every base feature
constexpr int ss = 2;                             // working pixels per final pixel
constexpr int F = TileAtlas::tile;                // 48
constexpr int W = F * ss;                         // 96 working pixels per cell
constexpr int pad = 24;                           // 0.25 cell margin for the closing kernel
constexpr int N = W + 2 * pad;                    // 144
constexpr int PIX = N * N;

struct ZonePair { int a, b; };
constexpr ZonePair adjPairs[]{
    {7, 8}, {8, 9}, {4, 5}, {5, 6}, {1, 2}, {2, 3},
    {7, 4}, {4, 1}, {8, 5}, {5, 2}, {9, 6}, {6, 3}
};
// Every diagonal pair of 8-neighbouring circles gets the same tangent capsule
// whenever both ends exist, so rotated or mirrored combinations stay identical.
constexpr ZonePair diagPairs[]{
    {7, 5}, {8, 4}, {8, 6}, {9, 5}, {4, 2}, {5, 1}, {5, 3}, {6, 2}
};

float SegmentDistance2(float x, float y, xx::XY a, xx::XY b) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float t = std::clamp(((x - a.x) * dx + (y - a.y) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    float qx = a.x + t * dx, qy = a.y + t * dy;
    return (x - qx) * (x - qx) + (y - qy) * (y - qy);
}

float Hash(int x, int y, int mask, uint32_t seed) {
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(mask) * 83492791u ^ seed;
    return float(h & 0xffffu) / 65535.f;
}

uint8_t ClampByte(int v) { return uint8_t(std::clamp(v, 0, 255)); }

xx::RGBA8 RockColor(int depth, float noise, float fleck) {
    if (depth <= 1) return 0x0c111a_rgb;
    if (depth <= 3) return 0xa8b8c4_rgb;
    if (depth <= 5) return 0x768692_rgb;
    if (depth >= 7 && fleck > 0.985f) return 0x222b38_rgb;
    if (depth >= 7 && fleck < 0.02f) return 0x566574_rgb;
    int delta = int((noise - .5f) * 12.f);
    return {ClampByte(56 + delta), ClampByte(68 + delta), ClampByte(83 + delta), 255};
}

xx::RGBA8 CaveColor(int depth, float fleck) {
    if (depth <= 4) return 0x2b2c31_rgb;
    if (depth <= 12) return 0x171a20_rgb;
    if (fleck > 0.985f) return 0x10141a_rgb;
    return 0x07090d_rgb;
}

void ComputeDepth(std::array<float, F * F> const& coverage, std::array<uint8_t, F * F>& depth) {
    depth.fill(0);
    std::array<uint8_t, F * F> cur{}, next{};
    for (int i = 0; i < F * F; ++i) cur[i] = coverage[i] >= 0.5f;
    for (uint8_t layer = 1;; ++layer) {
        bool any = false, nextAny = false;
        next.fill(0);
        for (int y = 0; y < F; ++y) for (int x = 0; x < F; ++x) {
            int i = y * F + x;
            if (!cur[i]) continue;
            any = true;
            depth[i] = layer;
            if (x > 0 && x + 1 < F && y > 0 && y + 1 < F &&
                cur[i - 1] && cur[i + 1] && cur[i - F] && cur[i + F]) {
                next[i] = 1;
                nextAny = true;
            }
        }
        if (!any || !nextAny) break;
        cur = next;
    }
}

// Polygon used only by the 16 cave backdrop frames (kept from the old asteroid outline).
struct Pt { float x, y; };
constexpr Pt rotatePoint(Pt p, int turns) {
    for (int i = 0; i < turns; ++i) p = {1 - p.y, p.x};
    return p;
}

int BuildCavePolygon(int mask, std::array<Pt, 8>& points, std::array<Pt, 8>& normals) {
    std::array<Pt, 8> base{};
    int count = 0, turns = 0;
    if (!mask) {
        base = {{{.25f, 0}, {.75f, 0}, {1, .25f}, {1, .75f}, {.75f, 1}, {.25f, 1}, {0, .75f}, {0, .25f}}};
        count = 8;
    } else {
        bool diagonal = false;
        for (int i = 0; i < 4; ++i) {
            if (mask == (Up << i)) {
                base = {{{0, 0}, {1, 0}, {1, .625f}, {.625f, 1}, {.375f, 1}, {0, .625f}}};
                count = 6; turns = i; diagonal = true; break;
            }
            if (mask == ((1 << i) | (1 << ((i + 1) % 4)))) {
                base = {{{0, 0}, {1, 0}, {1, 1}}};
                count = 3; turns = i; diagonal = true; break;
            }
        }
        if (!diagonal) {
            base = {{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
            count = 4;
        }
    }
    for (int i = 0; i < count; ++i) points[i] = rotatePoint(base[i], turns);
    for (int i = 0; i < count; ++i) {
        auto a = points[i], b = points[(i + 1) % count];
        float dx = b.x - a.x, dy = b.y - a.y;
        float inv = 1.f / std::sqrt(dx * dx + dy * dy);
        normals[i] = {dy * inv, -dx * inv};
    }
    return count;
}

bool InsidePolygon(std::array<Pt, 8> const& points, std::array<Pt, 8> const& normals, int count, float x, float y) {
    for (int i = 0; i < count; ++i) {
        float dx = x - points[i].x, dy = y - points[i].y;
        if (dx * normals[i].x + dy * normals[i].y > 1e-5f) return false;
    }
    return true;
}

} // namespace

TileAtlas::TileAtlas() {
    rock.assign(size_t(width) * height, xx::RGBA8{});
    ore.assign(size_t(width) * height, xx::RGBA8{});
    cave.assign(size_t(caveWidth) * caveHeight, xx::RGBA8{});

    // 29 dilated base features: 9 circles + 12 orthogonal capsules + 8 diagonal capsules.
    std::vector<std::vector<uint8_t>> feature;
    feature.reserve(29);
    auto addFeature = [&](auto&& test) {
        feature.emplace_back(PIX);
        auto& bits = feature.back();
        for (int j = 0; j < N; ++j) for (int i = 0; i < N; ++i) {
            float x = (i - pad + .5f) / W, y = (j - pad + .5f) / W;
            bits[j * N + i] = test(x, y) ? 1 : 0;
        }
    };
    for (int zone = 1; zone <= 9; ++zone) {
        auto c = ZoneCenter(zone);
        addFeature([c](float x, float y) {
            float dx = x - c.x, dy = y - c.y;
            return dx * dx + dy * dy <= bridgeR * bridgeR;
        });
    }
    for (auto pair : adjPairs) {
        auto a = ZoneCenter(pair.a), b = ZoneCenter(pair.b);
        addFeature([a, b](float x, float y) { return SegmentDistance2(x, y, a, b) <= bridgeR * bridgeR; });
    }
    for (auto pair : diagPairs) {
        auto a = ZoneCenter(pair.a), b = ZoneCenter(pair.b);
        addFeature([a, b](float x, float y) { return SegmentDistance2(x, y, a, b) <= bridgeR * bridgeR; });
    }

    std::vector<uint8_t> dilated(PIX);
    std::vector<float> dist(PIX);
    std::array<float, F * F> coverage{};
    std::array<uint8_t, F * F> depth{};
    std::array<xx::RGBA8, F * F> frameRock{}, frameOre{};
    const float erodeRadius = eps * W;
    constexpr float diag = 1.41421356f;

    for (int mask = 0; mask < 512; ++mask) {
        frameRock.fill(xx::RGBA8{});
        frameOre.fill(xx::RGBA8{});
        if (mask) {
            std::fill(dilated.begin(), dilated.end(), 0);
            auto add = [&](int index) {
                auto const& src = feature[index];
                for (int p = 0; p < PIX; ++p) dilated[p] |= src[p];
            };
            for (int zone = 1; zone <= 9; ++zone)
                if (mask & (1 << (zone - 1))) add(zone - 1);
            for (int i = 0; i < int(std::size(adjPairs)); ++i) {
                auto pair = adjPairs[i];
                if ((mask & (1 << (pair.a - 1))) && (mask & (1 << (pair.b - 1)))) add(9 + i);
            }
            for (int i = 0; i < int(std::size(diagPairs)); ++i) {
                auto pair = diagPairs[i];
                if ((mask & (1 << (pair.a - 1))) && (mask & (1 << (pair.b - 1)))) add(21 + i);
            }

            // Chamfer distance to the complement, then erode by the closing radius.
            for (int p = 0; p < PIX; ++p) dist[p] = dilated[p] ? 1e6f : 0.f;
            for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
                int i = y * N + x;
                if (!dilated[i]) continue;
                float v = dist[i];
                if (x > 0) v = std::min(v, dist[i - 1] + 1.f);
                if (y > 0) {
                    v = std::min(v, dist[i - N] + 1.f);
                    if (x > 0) v = std::min(v, dist[i - N - 1] + diag);
                    if (x + 1 < N) v = std::min(v, dist[i - N + 1] + diag);
                }
                dist[i] = v;
            }
            for (int y = N - 1; y >= 0; --y) for (int x = N - 1; x >= 0; --x) {
                int i = y * N + x;
                if (!dilated[i]) continue;
                float v = dist[i];
                if (x + 1 < N) v = std::min(v, dist[i + 1] + 1.f);
                if (y + 1 < N) {
                    v = std::min(v, dist[i + N] + 1.f);
                    if (x > 0) v = std::min(v, dist[i + N - 1] + diag);
                    if (x + 1 < N) v = std::min(v, dist[i + N + 1] + diag);
                }
                dist[i] = v;
            }
            for (int fy = 0; fy < F; ++fy) for (int fx = 0; fx < F; ++fx) {
                int inside = 0;
                for (int dy = 0; dy < ss; ++dy) for (int dx = 0; dx < ss; ++dx) {
                    int i = (pad + fy * ss + dy) * N + pad + fx * ss + dx;
                    if (dist[i] > erodeRadius) ++inside;
                }
                coverage[fy * F + fx] = float(inside) / float(ss * ss);
            }
            ComputeDepth(coverage, depth);
            for (int fy = 0; fy < F; ++fy) for (int fx = 0; fx < F; ++fx) {
                int i = fy * F + fx;
                float alpha = coverage[i];
                if (alpha <= 0.f) continue;
                int dp = depth[i];
                float noise = Hash(fx, fy, mask, 0x9e3779b9u);
                float fleck = Hash(fx, fy, mask, 0x51ed270bu);
                auto color = RockColor(dp, noise, fleck);
                color.a = ClampByte(int(alpha * 255.f + .5f));
                frameRock[i] = color;
                if (dp >= 6) {
                    if (fleck > 0.988f) frameOre[i] = 0xfff6da_rgb;
                    else if (fleck > 0.972f) frameOre[i] = 0xbababa_rgb;
                    else if (fleck > 0.956f) frameOre[i] = 0x686868_rgb;
                }
            }
        }
        int fx0 = mask % cols * stride + extrude;
        int fy0 = mask / cols * stride + extrude;
        for (int j = -extrude; j <= F - 1 + extrude; ++j) for (int i = -extrude; i <= F - 1 + extrude; ++i) {
            int x = std::clamp(i, 0, F - 1), y = std::clamp(j, 0, F - 1);
            size_t dst = size_t(fy0 + j) * width + (fx0 + i);
            rock[dst] = frameRock[y * F + x];
            ore[dst] = frameOre[y * F + x];
        }
    }

    // 16 cave backdrop frames: 4-bit asteroid neighbour mask.
    for (int mask = 0; mask < 16; ++mask) {
        std::array<Pt, 8> points{}, normals{};
        int count = BuildCavePolygon(mask, points, normals);
        std::array<uint8_t, W * W> inside{};
        for (int v = 0; v < W; ++v) for (int u = 0; u < W; ++u)
            inside[v * W + u] = InsidePolygon(points, normals, count, (u + .5f) / W, (v + .5f) / W) ? 1 : 0;
        for (int fy = 0; fy < F; ++fy) for (int fx = 0; fx < F; ++fx) {
            int sum = 0;
            for (int dy = 0; dy < ss; ++dy) for (int dx = 0; dx < ss; ++dx)
                sum += inside[(fy * ss + dy) * W + fx * ss + dx];
            coverage[fy * F + fx] = float(sum) / float(ss * ss);
        }
        ComputeDepth(coverage, depth);
        frameRock.fill(xx::RGBA8{}); // reuse buffer as cave frame
        for (int fy = 0; fy < F; ++fy) for (int fx = 0; fx < F; ++fx) {
            int i = fy * F + fx;
            float alpha = coverage[i];
            if (alpha <= 0.f) continue;
            float fleck = Hash(fx, fy, mask, 0x7f4a7c15u);
            auto color = CaveColor(depth[i], fleck);
            color.a = ClampByte(int(alpha * 255.f + .5f));
            frameRock[i] = color;
        }
        int fx0 = mask % caveCols * stride + extrude;
        int fy0 = mask / caveCols * stride + extrude;
        for (int j = -extrude; j <= F - 1 + extrude; ++j) for (int i = -extrude; i <= F - 1 + extrude; ++i) {
            int x = std::clamp(i, 0, F - 1), y = std::clamp(j, 0, F - 1);
            size_t dst = size_t(fy0 + j) * caveWidth + (fx0 + i);
            cave[dst] = frameRock[y * F + x];
        }
    }
}

} // namespace terraex
