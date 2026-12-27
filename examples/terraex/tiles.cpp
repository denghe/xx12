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
    (void)depth;
    return 0x000000_rgb; // uniform black cave: colors come from lighting/glows only
}

void ComputeDepth(float const* coverage, std::array<uint8_t, EXT * EXT>& depth) {
    depth.fill(0);
    std::array<uint8_t, EXT * EXT> cur{}, next{};
    for (int i = 0; i < EXT * EXT; ++i) cur[i] = coverage[i] >= 0.5f;
    // Coverage touching the extended-region border is treated as continuing
    // outward (not as a shape boundary), otherwise full / mostly-full frames
    // get artificial ring depths that turn into hollow square outlines.
    for (int layer = 1; layer < 64; ++layer) {
        bool any = false, nextAny = false, same = true;
        next.fill(0);
        for (int y = 0; y < EXT; ++y) for (int x = 0; x < EXT; ++x) {
            int i = y * EXT + x;
            if (!cur[i]) continue;
            any = true;
            depth[i] = uint8_t(layer);
            bool keep = (x == 0 || cur[i - 1]) && (x + 1 == EXT || cur[i + 1]) &&
                        (y == 0 || cur[i - EXT]) && (y + 1 == EXT || cur[i + EXT]);
            if (keep) {
                next[i] = 1;
                nextAny = true;
            } else same = false;
        }
        if (!any || !nextAny) break;
        if (same) {
            for (int i = 0; i < EXT * EXT; ++i) if (cur[i]) depth[i] = 63;
            break;
        }
        cur = next;
    }
}

constexpr int edgeSize = TileAtlas::edgePixels;
constexpr int edgeStep = F / edgeSize;
struct BevelPixel { uint8_t depth, lipOffset; };

// Sample the closed field on an 8x8 grid, keeping the neighbour margin so
// the bevel sees the same silhouette on both sides of a zone boundary.
auto RockBevel(std::array<uint8_t, EXT * EXT> const& depth) {
    constexpr int radius = 4;
    constexpr int size = EXT / edgeStep, border = OWN / edgeStep;
    static_assert(F % edgeSize == 0 && edgeStep % 2 == 0 && border >= radius);
    std::array<bool, size * size> inside{};
    auto toSeam = [](int i) {
        int offset = (i + edgeSize - border) % edgeSize;
        return std::min(offset, edgeSize - 1 - offset);
    };
    for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
        int p = (y * edgeStep + edgeStep / 2 - 1) * EXT + x * edgeStep + edgeStep / 2 - 1;
        int d = (depth[p] + depth[p + 1] + depth[p + EXT] + depth[p + EXT + 1] + 2) / 4;
        // Recess only the exposed lip near zone corners. Two adjoining
        // shoulders form one broad shallow notch; 45-degree runs stay intact.
        bool shoulder = toSeam(x) + toSeam(y) <= 1;
        inside[y * size + x] = d > (shoulder ? edgeStep : 0);
    }

    // Distance to the *stepped* contour keeps the highlights on the new lip.
    std::array<BevelPixel, edgeSize * edgeSize> bevel{};
    for (int y = 0; y < edgeSize; ++y) for (int x = 0; x < edgeSize; ++x) {
        int p = (y + border) * size + x + border;
        if (!inside[p]) continue;
        int dist2 = (radius + 1) * (radius + 1);
        int ox = 0, oy = 0;
        for (int dy = -radius; dy <= radius; ++dy) for (int dx = -radius; dx <= radius; ++dx) {
            int d2 = dx * dx + dy * dy;
            if (d2 >= dist2 || inside[p + dy * size + dx]) continue;
            dist2 = d2;
            ox = dx;
            oy = dy;
        }
        // One step back from the nearest empty pixel lands on exposed rock.
        // Store that lip's offset so cracks start there, even across zones.
        if (std::abs(ox) > std::abs(oy)) ox -= std::clamp(ox, -1, 1);
        else oy -= std::clamp(oy, -1, 1);
        float inset = std::sqrt(float(dist2)) - 1.f;
        auto& b = bevel[y * edgeSize + x];
        b.depth = 1 + uint8_t(inset * (254.f / radius) + .5f);
        b.lipOffset = uint8_t((oy + 8) * 16 + ox + 8);
    }
    return bevel;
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
        }
        double sumA = 0, sumR = 0, sumG = 0, sumB = 0, sumCA = 0, sumCR = 0, sumCG = 0, sumCB = 0;
        for (int variant = 0; variant < TileAtlas::variants; ++variant) {
            frameRock.fill(xx::RGBA8{});
            frameCave.fill(xx::RGBA8{});
            if (state) {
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
                auto bevel = RockBevel(depthExt);
                for (int fy = 0; fy < F; ++fy) for (int fx = 0; fx < F; ++fx) {
                    int ext = (OWN + fy) * EXT + OWN + fx;
                    float alpha = covExt[ext];
                    uint8_t a = ClampByte(int(alpha * 255.f + .5f));
                    int dp = depthExt[ext];
                    xx::RGBA8 rc{};
                    rc.r = state == 511 ? uint8_t(255) : uint8_t(std::min(dp, 254));
                    auto b = bevel[(fy / edgeStep) * edgeSize + fx / edgeStep];
                    rc.g = b.depth;
                    rc.b = b.lipOffset;
                    rc.a = a;
                    frameRock[fy * F + fx] = rc;
                    auto cc = CaveColor(dp); cc.a = a;
                    frameCave[fy * F + fx] = cc;
                }
                auto rockPreview = [state](int dp) -> xx::RGBA8 {
                    if (state == 511) return xx::RGBA8{0x1e242d_rgb};
                    if (dp <= 4) return xx::RGBA8{0x05080d_rgb};
                    if (dp <= 23) return xx::RGBA8{0xcfd9df_rgb};
                    if (dp <= 35) return xx::RGBA8{0x99a4ac_rgb};
                    if (dp <= 48) return xx::RGBA8{0x5c666e_rgb};
                    return xx::RGBA8{0x1e242d_rgb};
                };
                for (int i = 0; i < F * F; ++i) {
                    double a = frameRock[i].a / 255.0;
                    auto col = rockPreview(frameRock[i].r == 255 ? 999 : int(frameRock[i].r));
                    sumA += a; sumR += col.r * a; sumG += col.g * a; sumB += col.b * a;
                    sumCA += a; sumCR += frameCave[i].r * a; sumCG += frameCave[i].g * a; sumCB += frameCave[i].b * a;
                }
            }
            int frame = variant * 512 + state;
            int fx0 = frame % cols * stride + extrude;
            int fy0 = frame / cols * stride + extrude;
            for (int j = -extrude; j <= F - 1 + extrude; ++j) for (int i = -extrude; i <= F - 1 + extrude; ++i) {
                int x = std::clamp(i, 0, F - 1), y = std::clamp(j, 0, F - 1);
                size_t dst = size_t(fy0 + j) * width + (fx0 + i);
                rock[dst] = frameRock[y * F + x];
                cave[dst] = frameCave[y * F + x];
            }
        }
        auto avg = [](double sumA, double r, double g, double b) -> xx::RGBA8 {
            if (sumA <= 0) return {};
            return {ClampByte(int(r / sumA + .5)), ClampByte(int(g / sumA + .5)), ClampByte(int(b / sumA + .5)),
                    ClampByte(int(sumA / (F * F * TileAtlas::variants) * 255.0 + .5))};
        };
        rockLookup[state] = avg(sumA, sumR, sumG, sumB);
        caveLookup[state] = avg(sumCA, sumCR, sumCG, sumCB);
    }
}

} // namespace terraex
