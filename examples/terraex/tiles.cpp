#include "tiles.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace terraex {
using namespace xx::literals;
namespace {

// Zone frames are 1/3-cell sub-squares. A keypad circle fills its sub-square as
// an inscribed disc (radius 0.5 subcell). Present discs and capsules between
// 8-neighbouring lattice sites are dilated by the closing radius and eroded back.
// A zone's image depends only on the 9 lattice sites in its 3x3 window, so the
// 9 sub-quads per tile compose pixel-exactly across tile and chunk boundaries.
constexpr float eps = 0.255f;                    // 0.085 cell in subcell units
constexpr float baseR = 0.5f;
constexpr float bridgeR = baseR + eps;
constexpr int F = TileAtlas::tile;               // 32 final pixels per subcell
constexpr int ss = 2;
constexpr int W = F * ss;                        // 64 working pixels per subcell
constexpr int pad = 32;                          // 16 final pixels of context margin
constexpr int N = W + 2 * pad;                   // 128
constexpr int PIX = N * N;
constexpr int EXT = N / ss;                      // 64 extended final pixels
constexpr int OWN = pad / ss;                    // own sub-square starts at (16,16)

struct Site { float x, y; };
constexpr Site sites[9]{
    {-0.5f, -0.5f}, {0.5f, -0.5f}, {1.5f, -0.5f},
    {-0.5f,  0.5f}, {0.5f,  0.5f}, {1.5f,  0.5f},
    {-0.5f,  1.5f}, {0.5f,  1.5f}, {1.5f,  1.5f}
};
constexpr int edges[20][2]{
    {0, 1}, {1, 2}, {3, 4}, {4, 5}, {6, 7}, {7, 8},
    {0, 3}, {3, 6}, {1, 4}, {4, 7}, {2, 5}, {5, 8},
    {0, 4}, {1, 3}, {1, 5}, {2, 4}, {3, 7}, {4, 6}, {4, 8}, {5, 7}
};

float SegmentDistance2(float x, float y, Site a, Site b) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float t = std::clamp(((x - a.x) * dx + (y - a.y) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    float qx = a.x + t * dx, qy = a.y + t * dy;
    return (x - qx) * (x - qx) + (y - qy) * (y - qy);
}

uint8_t ClampByte(int v) { return uint8_t(std::clamp(v, 0, 255)); }

// Flat bodies: zone frames are reused at different lattice offsets, so any
// per-frame noise/flecks would turn into visible 1/3-cell patchwork.
xx::RGBA8 RockColor(int depth) {
    if (depth <= 1) return 0x05080d_rgb;
    if (depth <= 7) return 0xcfd9df_rgb;
    if (depth <= 14) return 0x6d7a87_rgb;
    return 0x1e242d_rgb;
}

xx::RGBA8 CaveColor(int depth) {
    if (depth <= 2) return 0x20222a_rgb;
    if (depth <= 6) return 0x11141a_rgb;
    return 0x06080c_rgb;
}

void ComputeDepth(float const* coverage, std::array<uint8_t, EXT * EXT>& depth) {
    depth.fill(0);
    std::array<uint8_t, EXT * EXT> cur{}, next{};
    for (int i = 0; i < EXT * EXT; ++i) cur[i] = coverage[i] >= 0.5f;
    for (uint8_t layer = 1;; ++layer) {
        bool any = false, nextAny = false;
        next.fill(0);
        for (int y = 0; y < EXT; ++y) for (int x = 0; x < EXT; ++x) {
            int i = y * EXT + x;
            if (!cur[i]) continue;
            any = true;
            depth[i] = layer;
            if (x > 0 && x + 1 < EXT && y > 0 && y + 1 < EXT &&
                cur[i - 1] && cur[i + 1] && cur[i - EXT] && cur[i + EXT]) {
                next[i] = 1;
                nextAny = true;
            }
        }
        if (!any || !nextAny) break;
        cur = next;
    }
}

} // namespace

TileAtlas::TileAtlas() {
    rock.assign(size_t(width) * height, xx::RGBA8{});
    cave.assign(size_t(width) * height, xx::RGBA8{});

    // 29 dilated base features: 9 site discs + 20 capsules of the 3x3 lattice.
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
    for (auto s : sites)
        addFeature([s](float x, float y) {
            float dx = x - s.x, dy = y - s.y;
            return dx * dx + dy * dy <= bridgeR * bridgeR;
        });
    for (auto& e : edges) {
        Site a = sites[e[0]], b = sites[e[1]];
        addFeature([a, b](float x, float y) { return SegmentDistance2(x, y, a, b) <= bridgeR * bridgeR; });
    }

    std::vector<uint8_t> dilated(PIX);
    std::vector<float> dist(PIX);
    std::array<float, EXT * EXT> covExt{};
    std::array<uint8_t, EXT * EXT> depthExt{};
    std::array<xx::RGBA8, F * F> frameRock{}, frameCave{};
    const float erodeRadius = eps * W;
    constexpr float diag = 1.41421356f;

    for (int state = 0; state < 512; ++state) {
        frameRock.fill(xx::RGBA8{});
        frameCave.fill(xx::RGBA8{});
        if (state) {
            std::fill(dilated.begin(), dilated.end(), 0);
            auto add = [&](int index) {
                auto const& src = feature[index];
                for (int p = 0; p < PIX; ++p) dilated[p] |= src[p];
            };
            for (int i = 0; i < 9; ++i)
                if (state & (1 << i)) add(i);
            for (int e = 0; e < 20; ++e)
                if ((state & (1 << edges[e][0])) && (state & (1 << edges[e][1]))) add(9 + e);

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
            covExt.fill(0.f);
            for (int ey = 0; ey < EXT; ++ey) for (int ex = 0; ex < EXT; ++ex) {
                int inside = 0;
                for (int dy = 0; dy < ss; ++dy) for (int dx = 0; dx < ss; ++dx) {
                    int i = (ey * ss + dy) * N + ex * ss + dx;
                    if (dist[i] > erodeRadius) ++inside;
                }
                covExt[ey * EXT + ex] = float(inside) / float(ss * ss);
            }
            ComputeDepth(covExt.data(), depthExt);
            for (int fy = 0; fy < F; ++fy) for (int fx = 0; fx < F; ++fx) {
                int ext = (OWN + fy) * EXT + OWN + fx;
                float alpha = covExt[ext];
                if (alpha <= 0.f) continue;
                uint8_t a = ClampByte(int(alpha * 255.f + .5f));
                int dp = depthExt[ext];
                auto rc = RockColor(dp); rc.a = a;
                frameRock[fy * F + fx] = rc;
                auto cc = CaveColor(dp); cc.a = a;
                frameCave[fy * F + fx] = cc;
            }
        }
        double ra = 0, rr = 0, rg = 0, rb = 0, ca = 0, cr = 0, cg = 0, cb = 0;
        for (int i = 0; i < F * F; ++i) {
            double a = frameRock[i].a / 255.0;
            ra += a; rr += frameRock[i].r * a; rg += frameRock[i].g * a; rb += frameRock[i].b * a;
            ca += a; cr += frameCave[i].r * a; cg += frameCave[i].g * a; cb += frameCave[i].b * a;
        }
        auto avg = [](double sumA, double r, double g, double b) -> xx::RGBA8 {
            if (sumA <= 0) return {};
            return {ClampByte(int(r / sumA + .5)), ClampByte(int(g / sumA + .5)), ClampByte(int(b / sumA + .5)),
                    ClampByte(int(sumA / (F * F) * 255.0 + .5))};
        };
        rockLookup[state] = avg(ra, rr, rg, rb);
        caveLookup[state] = avg(ca, cr, cg, cb);
        int fx0 = state % cols * stride + extrude;
        int fy0 = state / cols * stride + extrude;
        for (int j = -extrude; j <= F - 1 + extrude; ++j) for (int i = -extrude; i <= F - 1 + extrude; ++i) {
            int x = std::clamp(i, 0, F - 1), y = std::clamp(j, 0, F - 1);
            size_t dst = size_t(fy0 + j) * width + (fx0 + i);
            rock[dst] = frameRock[y * F + x];
            cave[dst] = frameCave[y * F + x];
        }
    }
}

} // namespace terraex
