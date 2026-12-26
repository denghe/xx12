#include "volume.h"
#include "tables.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace cake {
using std::max;
using std::min;

namespace {
double SmoothMax(double a, double b, double k) {
    double v = max(0., k - std::abs(a - b));
    return max(a, b) + v * v * .25 / k;
}

double CaramelRunDistance(double a, double y, double hem) {
    constexpr double runs[][3] = {{-2.78, .11, .051},  {-2.38, .36, .082},  {-1.85, .21, .12},  {-1.57, .41, .08},
                                  {-1.26, .18, .068},  {-.939, .50, .067},  {-.91, .13, .12},   {-.60, .24, .057},
                                  {-.505, .175, .066}, {-.264, .043, .061}, {.132, .746, .072}, {.17, .104, .120},
                                  {.48, .325, .068},   {.73, .09, .066},    {1.055, .46, .087}, {1.35, .15, .095},
                                  {1.72, .85, .072},   {2.12, .32, .096},   {2.58, .19, .058},  {2.85, .47, .094}};
    double d = hem - y;
    for (auto [b, len, w] : runs) {
        double da = a - b;
        if (std::abs(da) > .45) continue;
        double t = clamp((hem - y) / len);
        double r = w * (.72 + .22 * cos(6.2 * t) + .65 * sq(sq(1 - t)) * (1 - t) + .185 * exp(-sq(t - .976) * 61));
        double dx = (da - .014 * sin(b * 17 + t * 4) * t + .018 * t * cos(b * 5)) * 1.46;
        double dy = max(0., hem - len - y);
        d = -SmoothMax(-d, r - sqrt(dx * dx + dy * dy), .056);
    }
    return d;
}
} // namespace

Volume::Volume()
    : mold(count), film(count), solid(count), scratch(count), flux(fluxCount * 3), incident(fluxCount * 3),
      weight(fluxCount * 3), edgeCache(6 * stride), inside(fluxCount) {
    interior.reserve(fluxCount);
}

Mesh Volume::Initial() {
    for (int z = 0; z < nx; ++z)
        for (int x = 0; x < nx; ++x) {
            double xx = x0 + x * step, zz = x0 + z * step, a = atan2(xx, zz), r = sqrt(xx * xx + zz * zz);
            double flute = cos(14 * a + .07 + sin(3 * a) * .04);
            double fluted = .083 * flute - .019 * cos(28 * a + .14) + .006 * sin(6 * a);
            double top = height + .0037 * sin(xx * 5 + zz * 4) * cos(zz * 6) + .0023 * sin(xx * 9 + zz * 11) +
                         .002 * sin(zz * 16 + xx * 5);
            double hem =
                1.468 + .021 * sin(a * 14 + 3.6) + .028 * sin(a * 5) + .02 * sin(8 * a - 1.2) + .008 * sin(33 * a);
            double delta = .002 * sin(xx * 14 + zz * 22);
            for (int y = 0, i = x + z * stride; y < ny; ++y, i += nx) {
                if (r > 1.80) {
                    mold[i] = .05f;
                    continue;
                }
                double yy = y0 + y * step, u = yy / height;
                double df = r < 1.15 ? hem - yy : CaramelRunDistance(a, yy, hem);
                double bulge = .016 * smooth(.017, -.023, df) + .013 * smooth(0, -.074, df);
                double side = r - (1.648 - .266 * u + fluted * (1.025 - u * .13) + .009 * sin(yy * 3 + 3 * a) +
                                   delta * sin(yy * 9) + bulge);
                double base = .012 - yy;
                double wall = SmoothMax(side, base, .135);
                double edge = SmoothMax(yy - top, wall, .208);
                double v = SmoothMax(edge, base, .036);
                mold[i] = float(v);
                film[i] = float(min(max(df, -v - .040), top - yy - .036));
            }
        }
    Reset();
    return BuildMesh(solid);
}

// Finite-volume diffusion with a different transport length in each color band.
// Keep the same in-place sweep order and float stores as the original Float32Arrays.
void Volume::SolveDiffusion(std::vector<float> const& field) {
    constexpr int offsets[] = {1, -1, fluxWidth, -fluxWidth, fluxStride, -fluxStride};
    constexpr double diffusionLength[] = {.187, .118, .070};
    std::fill(flux.begin(), flux.end(), 0.f);
    std::fill(inside.begin(), inside.end(), 0);
    interior.clear();
    for (int k = 1; k < fluxWidth - 1; ++k)
        for (int j = 1; j < fluxHeight - 1; ++j)
            for (int i = 1; i < fluxWidth - 1; ++i) {
                if (field[fluxSpacing * (k * stride + j * nx + i)] > .017) continue;
                int u = k * fluxStride + j * fluxWidth + i;
                inside[u] = 1;
                interior.push_back(u);
            }
    for (int u : interior) {
        int boundary = 6;
        for (int s : offsets)
            boundary -= inside[u + s];
        double light[3]{};
        if (boundary) {
            int k = u / fluxStride, j = (u % fluxStride) / fluxWidth, i = u % fluxWidth;
            int q = fluxSpacing * (k * stride + j * nx + i);
            double xx = i * fluxSpacing * step + x0, yy = j * fluxSpacing * step + y0,
                   zz = k * fluxSpacing * step + x0;
            auto grad = [&](int s) { return double(field[q + 2 * s]) - field[q - 2 * s]; };
            Vec3d n{grad(1), grad(nx), grad(stride)};
            n = n * (1 / sqrt(n.Dot(n) + 1e-8));
            double key = max(0., n.Dot({-.807, .54, -.244}));
            double soft = max(0., n.Dot({.46, .52, .72}));
            double fill = max(0., n.Dot({.75, .42, -.51}));
            double base = .21 + .15 * n.y + .10 * max(0., -n.y);
            double vis = 1;
            if (mold[q] < -.048) {
                auto nearest = [](double x) { return int(floor(x + .5)); };
                for (int s = 1; s <= 6; ++s) {
                    if (yy + .056 * s > .04 + height) break;
                    int dest = q + nearest(n.x * 3 - 4.1 * s) + nearest(n.y * 3 + 2.8 * s) * nx +
                               nearest(n.z * 3 - 1.2 * s) * stride;
                    if (dest >= 0 && dest < count && field[dest] < -.025) {
                        vis = .13;
                        break;
                    }
                }
            }
            double occl = (.57 + .43 * smooth(0, .38, yy)) * (.96 + .04 * cos(14 * atan2(xx, zz))) *
                          (.89 + .11 * smooth(-.24, -.04, mold[q]));
            double skin = smooth(.03, -.045, film[q]);
            double honey = 1 - .30 * skin, trans = 1 - .84 * skin;
            double radiance = key * 1.51 * vis + soft * .235 + base;
            light[0] = occl * (radiance + fill * .82 + .16) * honey;
            light[1] = occl * (radiance * .955 + fill * .55 + .11) * (.33 * honey + .67 * trans);
            light[2] = occl * (radiance * .89 + fill * .3 + .05) * trans;
        }
        for (int c = 0; c < 3; ++c) {
            int p = u * 3 + c;
            double K = fluxSpacing * step / diffusionLength[c], w = .84 * K;
            weight[p] = float(1 / (6 - boundary + boundary * w + K * K));
            incident[p] = float(light[c] * boundary * w);
            flux[p] = float(light[c] * .5);
        }
    }
    constexpr int dx = 3, dy = fluxWidth * 3, dz = fluxStride * 3;
    for (int t = 0; t < 22; ++t)
        for (int u : interior) {
            for (int a = u * 3; a < u * 3 + 3; ++a) {
                double v =
                    double(flux[a + dx]) + flux[a - dx] + flux[a + dy] + flux[a - dy] + flux[a + dz] + flux[a - dz];
                flux[a] = float(flux[a] + 1.24 * ((v + incident[a]) * weight[a] - flux[a]));
            }
        }
    // Extend irradiance one cell beyond the interface for trilinear sampling.
    for (int u = fluxStride + fluxWidth + 1; u < fluxCount - fluxStride - fluxWidth - 1; ++u)
        if (!inside[u]) {
            Vec3d sum{};
            int n = 0;
            for (int s : offsets)
                if (inside[u + s]) {
                    int a = 3 * (u + s);
                    sum += Vec3d{flux[a], flux[a + 1], flux[a + 2]};
                    ++n;
                }
            if (n) {
                flux[3 * u] = float(sum.x / n);
                flux[3 * u + 1] = float(sum.y / n);
                flux[3 * u + 2] = float(sum.z / n);
            }
        }
}

Vec3d Volume::ReadFlux(Vec3d p) const {
    p = p * (1. / fluxSpacing);
    int i = int(p.x), j = int(p.y), k = int(p.z);
    double a = p.x - i, b = p.y - j, h = p.z - k;
    auto at = [&](int q) -> Vec3d { return {flux[3 * q], flux[3 * q + 1], flux[3 * q + 2]}; };
    auto plane = [&](int q) {
        return mix(mix(at(q), at(q + 1), a), mix(at(q + fluxWidth), at(q + fluxWidth + 1), a), b);
    };
    int q = i + j * fluxWidth + k * fluxStride;
    return mix(plane(q), plane(q + fluxStride), h);
}

Mesh Volume::BuildMesh(std::vector<float> const& field) {
    constexpr Vec3d delta[] = {{}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};
    constexpr int edgeCorner[] = {0, 1, 3, 0, 4, 5, 7, 4, 0, 1, 2, 3},
                  edgeAxis[] = {0, 1, 0, 1, 0, 1, 0, 1, 2, 2, 2, 2};
    constexpr int corner[] = {0, 1, 1 + nx, nx, stride, stride + 1, stride + nx + 1, stride + nx},
                  shift[] = {1, nx, stride};
    constexpr Vec3d axes[] = {{1, 0, 0}, up, {0, 0, 1}};
    SolveDiffusion(field);
    Mesh mesh;
    mesh.vertices.reserve(&field == &solid ? 110000 : 12000);
    mesh.indices.reserve(mesh.vertices.capacity() * 6);
    uint32_t edge[12]{};
    // Only two Z slices are needed to share marching-cubes edge vertices.
    std::fill(edgeCache.begin(), edgeCache.end(), -1);
    for (int k = 1; k < nx - 2; ++k) {
        std::fill_n(edgeCache.begin() + ((k + 1) % 2) * 3 * stride, 3 * stride, -1);
        for (int j = 1; j < ny - 2; ++j)
            for (int i = 1, q = 1 + j * nx + k * stride; i < nx - 2; ++i, ++q) {
                int cube = 0;
                for (int c = 0; c < 8; ++c)
                    cube |= int(field[q + corner[c]] < 0) << c;
                int mask = tables::edgeTable[cube];
                if (!mask) continue;
                for (int e = 0; e < 12; ++e) {
                    if (!(mask & (1 << e))) continue;
                    int b = edgeCorner[e], dir = edgeAxis[e], v = q + corner[b], w = v + shift[dir];
                    int& id = edgeCache[(v % (2 * stride)) * 3 + dir];
                    if (id < 0) {
                        double t = field[v] / (double(field[v]) - field[w]);
                        Vec3d p = Vec3d{double(i), double(j), double(k)} + delta[b] + axes[dir] * t;
                        auto grad = [&](int s) {
                            return (1 - t) * (double(field[v + s]) - field[v - s]) +
                                   t * (double(field[w + s]) - field[w - s]);
                        };
                        Vec3d n{grad(1), grad(nx), grad(stride)};
                        n = n * (1 / sqrt(n.Dot(n) + 1e-12));
                        id = int(mesh.vertices.size());
                        double depth = -(mold[v] * (1 - t) + mold[w] * t);
                        mesh.vertices.emplace_back(Vec3d{x0, y0, x0} + p * step, n, film[v] * (1 - t) + film[w] * t,
                                                   depth, ReadFlux(p - n * .10));
                    }
                    edge[e] = id;
                }
                auto tri = tables::triTable + cube * 16;
                for (; *tri != -1; tri += 3) {
                    mesh.indices.push_back(edge[tri[0]]);
                    mesh.indices.push_back(edge[tri[2]]);
                    mesh.indices.push_back(edge[tri[1]]);
                }
            }
    }
    mesh.BuildPickBounds();
    return mesh;
}

Vec3d CutCenter(Vec3d p) {
    if (std::hypot(p.x, p.z) > 1.18) {
        p.x *= .927;
        p.z *= .927;
    }
    p.y = clamp(p.y + .02, .26, height - .055);
    return p;
}

std::optional<Cut> Volume::Carve(Vec3d p, Vec3d along) {
    auto [cx, cy, cz] = CutCenter(p);
    constexpr double rx = .55, ry = .51, rz = .428;
    std::fill(scratch.begin(), scratch.end(), .75f);
    auto first = [](double v, double m) { return max(1, int(floor((v - .74 - m) / step))); };
    auto last = [](double v) { return min(nx - 2, int(ceil((v + .74 - x0) / step))); };
    int i0 = first(cx, x0), i1 = last(cx), j0 = first(cy, y0), k0 = first(cz, x0), k1 = last(cz);
    double open = smooth(.62, 1.02, cy);
    // Keep the volume unchanged until the cut has passed the minimum-size test.
    // This also preserves the worker's state when a repeated scoop is rejected.
    edits.clear();
    int amount = 0;
    for (int k = k0; k <= k1; ++k)
        for (int i = i0; i <= i1; ++i) {
            double x = x0 + i * step - cx, z = x0 + k * step - cz;
            double u = (x * along.x + z * along.z) / rx, v = (z * along.x - x * along.z) / rz;
            for (int j = j0, q = i + k * stride + j * nx; j <= ny - 2; ++j, q += nx) {
                double y = y0 + j * step - cy;
                double w = (y - .069 * u) / ry;
                double flare = open * smooth(-.15, .96, w);
                if (w > 0) w *= 1 - .755 * open;
                double tear = .0039 * sin(x * 41 + z * 21) * sin(y * 37 - z * 27) +
                              .006 * sin(z * 25 + x * 13 + y * 11) * sin(x * 23 - y * 15);
                double s = u * (1 - .031 * flare) - .093 * flare, zcut = v * (1. + .045 * flare);
                double cutter = (sqrt(s * s + zcut * zcut + w * w) - 1) * rz + tear;
                if (cutter > .14) continue;
                double prev = solid[q];
                scratch[q] = float(SmoothMax(prev, cutter, .027));
                float next = float(SmoothMax(prev, -cutter, .032));
                if (next != solid[q]) edits.push_back({q, next});
                if (scratch[q] < 0) ++amount;
            }
        }
    if (amount < 15) return {};
    Mesh piece = BuildMesh(scratch);
    for (auto [index, value] : edits)
        solid[index] = value;
    return Cut{BuildMesh(solid), std::move(piece)};
}
} // namespace cake
