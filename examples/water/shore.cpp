#include "coast.h"
#include "random.h"
#include <numbers>

namespace water {
using namespace std;
static double mix(double a, double b, double t) {
    return a + (b - a) * t;
}

static double baseHeight(double x, double z, bool inlet) {
    double u =
        abs(x + .12 * sin(z * 2.4) + .042 * sin(z * 5.5)) - .55 + .05 * cos(z * 4.) + .025 * sin(x * 24. + z * 17.);
    double dist = min(u, 3.89 - abs(z) + .22 * cos(x * 3.2));
    double shore = sin(x * 4.7 + z * .3) * .071 + sin(x * 9.35 + z * 1.04) * .038;
    dist = min(dist, 3.82 - abs(z) + shore + .245 * cos(x * 3.2));
    dist = min(dist, 3.99 - abs(x) + .135 * sin(4.5 * z) + .08 * cos(8.3 * z));
    double h = mix(-.57, .0, smoothstep(-.42, .14, dist));
    if (!inlet) {
        double connection = 1. - smoothstep(.31, .60, abs(abs(z) - pitch));
        h = mix(h, max(h, -.149), connection);
    }
    return h + .01 * sin(x * 12. + z * 6.) + .009 * cos(z * 14. - x * 4.) + .006 * sin(z * 32. + x * 41.);
}

double Shore::height(double x, double z, bool inlet) {
    if (inlet) {
        double bank = abs(x + .089 * sin(2.6 * z) + .054 * cos(5. * z));
        double bed = baseHeight(x, z, true);
        double shoal = -.53 * pow(1. - smoothstep(.08, .81, bank), 1.48);
        shoal += .014 * sin(12. * x + 4. * z) + .012 * cos(9. * z - 7. * x);
        // A shallow, corrugated shelf where the channel meets the sand.
        shoal += .031 * sin(29. * bank + 1.5 * sin(z * 5.)) * smoothstep(.3, .48, bank) *
                 (1. - smoothstep(.51, .71, bank));
        double edge = (1. - smoothstep(.64, .84, bank)) * (1. - smoothstep(2.25, 3.54, abs(z)));
        return mix(bed, shoal, edge);
    }
    // Break up the straight banks, keeping both crossing centres level.
    double bend = .055 * sin(6. * x) + .032 * sin(11. * x + z);
    double margin = smoothstep(.14, .35, abs(abs(z) - pitch)) * (1. - smoothstep(.6, .93, abs(x)));
    double h = baseHeight(x, z + margin * bend, false);
    // A sloping beach on the perimeter, with a gap for the inlet.
    // Match the rounded bank in grit.hlsli. The irregularities here
    // divert the incoming sheet of water around small ridges in the sand.
    V2 q{float(abs(x) - 2.54), float(abs(z) - 2.26)};
    double coast = double(hypotf(max(q.x, 0.f), max(q.y, 0.f))) + min(double(max(q.x, q.y)), 0.) - .84;
    if (coast > -.3) {
        double reach = coast + .096 * sin(3.1 * x + 2.7 * z) + .04 * cos(7. * x - 5. * z);
        double slope = -.278 * max(0., reach) - .32 * smoothstep(1.07, 1.84, reach);
        slope += .037 * sin(3.4 * x - 1.38 * z) * sin(5.3 * z + 1.9 * x) * smoothstep(-.08, .45, coast);
        slope += .009 * sin(10. * x + 4. * z) + .006 * cos(13. * z - 6. * x);
        // Small bars parallel to shore. Break them to form natural outlets.
        double bar = smoothstep(.015, .31, coast) * (1. - smoothstep(.70, 1.11, coast));
        slope += bar * .060 * sin(12.6 * reach + .76 * sin(x * 3.8 + z * 4.5)) *
                 smoothstep(-.91, .54, sin(3.8 * x - 2.2 * z));
        double mouth = smoothstep(.19, .73, abs(x + .085 * sin(4. * z)));
        h = mix(h, mix(min(-.54, slope), slope, mouth), smoothstep(-.3, .08, coast));
        if (coast > .57) return h;
    }
    double edge = .04 * sin(8. * z) + .026 * cos(13. * z);
    double west = (1. - smoothstep(.34, .61, abs(x + 1. + edge))) * (1. - smoothstep(.23, .57, coast));
    // Round the ends of the low sandbar so a spring tide follows a beach,
    // while the lower crossing stays below the normal high-water mark.
    double delta = 1. - smoothstep(.37, .72, abs(z - pitch + bend) + .18 * smoothstep(.17, .51, abs(x + 1.)));
    return mix(h, min(h, mix(-.088, -.167, delta)), west);
}

static double grainHeight(double x, double z) {
    // Loose chips on the dynamic beach are drawn by the sand shader. Bury
    // the static grains there so that they cannot hover above eroded sand.
    V2 q{float(abs(x) - 2.54), float(abs(z) - 2.26)};
    double coast = double(hypotf(max(q.x, 0.f), max(q.y, 0.f))) - .84;
    return Shore::height(x, z, false) - .045 * smoothstep(.015, .19, coast);
}

void Shore::build(bool inlet) {
    land.reserve(grid * grid);
    for (int i = 0; i < grid; i++)
        for (int j = 0; j < grid; j++) {
            double x = (i - 82.5) * .065, z = (j - 82.5) * .065;
            land.emplace_back(float(x), float(height(x, z, inlet)), float(z));
        }
    Random rng(87100);
    auto pebble = [&](V3 p, double d) {
        V3 scale{float(d), float(d * rng.range(.49f, .83f)), float(d * .84)};
        rocks.push_back({p, scale, rng.range(0, numbers::pi_v<float>)});
    };
    if (inlet) {
        for (int i = 0; i < 26; i++) {
            V3 a{rng.range(-2.21f, -1.47f), 0, rng.range(.74f, 1.28f)};
            pebble(a, rng.range(.065f, .21f));
            V3 b{rng.range(.51f, 1.47f), 0, rng.range(.87f, 1.42f)};
            pebble(b, rng.range(.08f, .21f));
            V3 c{rng.range(-.25f, .34f), -.455f, rng.range(-1.8f, -.65f)};
            pebble(c, rng.range(.07f, .187f));
        }
    } else {
        for (int i = 0; i < 46; i++) {
            V3 p{rng.range(-.4f, .4f), -.46f, rng.range(-3.82f, 3.82f)};
            if (abs(abs(p.z) - pitch) < .65) continue;
            pebble(p, rng.range(.06f, .163f));
        }
        constexpr V2 patches[] = {{-3.16f, -2.78f}, {3.33f, -2.88f},  {-3.28f, 2.85f}, {3.35f, 2.92f},
                                  {4.1f, -.96f},    {-1.49f, -3.96f}, {-4.12f, 1.42f}, {.92f, 3.62f}};
        for (auto patch : patches)
            for (int i = 0; i < 17; i++) {
                double r = .17 + .57 * sqrt(i / 17.);
                double x = patch.x + r * cos(i * 2.4), z = patch.y + r * sin(i * 2.4) * .81;
                if (abs(x) < 3.59 && abs(z) < 3.21 && (abs(x) < 2.64 || abs(z) < 2.18)) continue;
                double d = rng.range(.115f, .42f) * (1. - .72 * i / 17.);
                pebble({float(x), float(max(-.44, height(x, z, false)) - .08 * d), float(z)}, d);
            }
        pebble({3.76f, -.07f, .93f}, .14);
        pebble({-3.78f, -.12f, -1.84f}, .14);
        pebble({1.34f, -.15f, -3.64f}, .14);
    }

    constexpr unsigned tones[2][6] = {{0xd48949, 0x916345, 0xe7bf8d, 0xfcf4cb, 0xffdfae, 0xd5aa76},
                                      {0xdaa369, 0xe5b788, 0xffeabb, 0xf2d49e, 0xae7146, 0xfff4d3}};
    Random shells(987);
    auto& grainsRng = inlet ? shells : rng;
    grains.resize(inlet ? 5800 : 13100);
    for (size_t j = 0; j < grains.size(); j++) {
        auto x = inlet ? grainsRng.range(-2.59f, -.52f) : grainsRng.range(-3.9f, 3.9f);
        auto z = inlet ? grainsRng.range(-.87f, 1.22f) : grainsRng.range(-3.84f, 3.84f);
        double r = inlet ? .0022 + pow(grainsRng.unit(), 7.) * .009 : .003 + pow(grainsRng.unit(), 5.) * .013;
        float y = float(inlet ? height(x, z, true) + .001 : grainHeight(x, z));
        grains[j] = {{x, y, z},
                     {float(r), float(r * (inlet ? .72 : .62)), float(r * (inlet ? .81 : .83))},
                     float(j * (inlet ? 2.4 : .63)),
                     color(tones[inlet][j % 6])};
    }
    rngState = rng.state;
    makeChart();
}

// Flood from every ocean edge. Alternate sweep direction until all basins
// have the lowest escape level reachable through four-connected neighbours.
vector<float> Shore::spillLevels(vector<float> const& h, int n) {
    auto spill = h;
    for (int y = 1; y < n - 1; y++)
        for (int x = 1; x < n - 1; x++) spill[y * n + x] = 1.f;
    bool changed;
    do {
        changed = false;
        for (int step : {1, -1}) {
            int first = step == 1 ? 1 : n - 2, last = step == 1 ? n - 1 : 0;
            for (int y = first; y != last; y += step)
                for (int x = first; x != last; x += step) {
                    int k = y * n + x;
                    if (spill[k] <= h[k]) continue;
                    float outlet = min(spill[k - step], spill[k - n * step]);
                    if (outlet < spill[k]) {
                        spill[k] = max(h[k], outlet);
                        changed = true;
                    }
                }
        }
    } while (changed);
    return spill;
}

void Shore::makeChart() {
    vector<float> h(land.size());
    float step = (land.back().x - land.front().x) / (grid - 1);
    extent = grid * step;
    for (int j = 0; j < grid; j++)
        for (int i = 0; i < grid; i++) h[j * grid + i] = land[i * grid + j].y;
    for (auto const& rock : rocks) {
        auto [p, s, yaw] = rock;
        float x = p.x / step + 82.5f, z = p.z / step + 82.5f;
        int r = int(ceil(s.x / step)) + 1;
        for (int j = max(0, int(z) - r); j < min(grid, int(z) + r + 1); j++) {
            for (int i = max(0, int(x) - r); i < min(grid, int(x) + r + 1); i++) {
                float dx = (i - x) * step / s.x, dz = (j - z) * step / s.z;
                float d = dx * dx + dz * dz;
                if (d < 1) h[j * grid + i] = max(h[j * grid + i], float(p.y + s.y * sqrt(1. - d)));
            }
        }
    }
    auto spill = spillLevels(h, grid);
    bed.resize(h.size());
    for (size_t i = 0; i < h.size(); i++) bed[i] = {h[i], spill[i]};
    chart.texture.Init(grid, grid, DXGI_FORMAT_R32G32_FLOAT);
    chart.texture.Upload(bed.data(), grid * sizeof(V2));
    chart.SetParm(xx::TextureFilter::Linear);
}
} // namespace water
