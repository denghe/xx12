#include "universe.h"
#include "xx_rnd.h"
#include <atomic>
#include <future>
#include <thread>

namespace terra_star {
namespace {

using namespace terra;
constexpr int W = Universe::width, S = Universe::side, C = W / 2;
constexpr float tau = 6.2831853f;

uint32_t Mix(uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    return v ^ (v >> 16);
}

// Value noise in world coordinates, independent of chunk and worker order.
float Noise(uint32_t seed, float x, float y) {
    int i = int(std::floor(x)), j = int(std::floor(y));
    auto sample = [seed](int a, int b) {
        return Mix(seed ^ (a * 0x9e3779b9u + b * 0x85ebca6bu)) * (2.f / 4294967296.f) - 1.f;
    };
    auto smooth = [](float t) { return t * t * (3 - 2 * t); };
    float u = smooth(x - i), v = smooth(y - j);
    float a = sample(i, j), b = sample(i, j + 1);
    a += u * (sample(i + 1, j) - a);
    b += u * (sample(i + 1, j + 1) - b);
    return a + (b - a) * v;
}

// Reserve enough space for the roughest possible silhouette, then use the
// same spatial index to clip bodies to their destination chunks.
constexpr int Extent(int r) { return r + (r < 70 ? r / 3 : r / 20) + 2; }
constexpr int largestPlanet = 2179;
static_assert(DigCircle::maxRadius >= Extent(largestPlanet));

struct Layout {
    xx::Rnd rnd;
    std::vector<Body>& bodies;
    std::vector<std::vector<int>> bins;

    Layout(uint64_t seed, std::vector<Body>& out) : bodies(out), bins(Universe::count) {
        rnd.SetSeed(seed);
    }

    bool Place(int x, int y, int r, int type, int gap = 0) {
        int e = Extent(r) + gap;
        if (x < e || y < e || x + e >= W || y + e >= W) return false;
        for (int cy = (y-e)/S; cy <= (y+e)/S; ++cy) {
            for (int cx = (x-e)/S; cx <= (x+e)/S; ++cx) {
                for (int id : bins[cy * Universe::cols + cx]) {
                    auto& b = bodies[id];
                    int64_t dx = x - b.x, dy = y - b.y, d = e + Extent(b.radius);
                    if (dx*dx + dy*dy < d*d) return false;
                }
            }
        }
        int id = int(bodies.size());
        bodies.push_back({x, y, r, type, rnd.Get()});
        e = Extent(r);
        for (int cy = (y-e)/S; cy <= (y+e)/S; ++cy)
            for (int cx = (x-e)/S; cx <= (x+e)/S; ++cx)
                bins[cy * Universe::cols + cx].push_back(id);
        return true;
    }

    void Ring(Body b, int distance, int spread, int attempts) {
        for (int i = 0; i < attempts; ++i) {
            float a = rnd.Next(tau);
            float d = distance + spread * (rnd.Next(-.7f,.7f) + .26f * std::sin(a*5));
            int r = 2 + int(std::pow(rnd.Next<float>(), 3.f) * std::min(34.f, distance * .045f));
            Place(b.x + int(std::cos(a) * d), b.y + int(std::sin(a) * d), r, rnd.Next(6));
        }
    }

    void Plan() {
        // A small, legible system at Home. Leave clear space for the local belt.
        Place(C, C, 174, 0);
        Place(C-374, C-103, 78, 1);
        Place(C+391, C+64, 66, 2);
        Place(C-329, C+172, 36, 4);
        Place(C+315, C-185, 28, 3);
        int homeCount = int(bodies.size());
        auto scatter = [&](int count, int lo, int hi, int gap) {
            for (int n = 0; n < count; ++n) {
                int r = rnd.Next(lo, hi);
                for (int tries = 0; tries < 100; ++tries) {
                    int x = rnd.Next(W), y = rnd.Next(W);
                    if (std::abs(x-C) < 570 + r && std::abs(y-C) < 340 + r) continue;
                    if (Place(x, y, r, rnd.Next(6), gap)) break;
                }
            }
        };
        scatter(8, 1600, largestPlanet + 1, 800);
        scatter(28, 810, 1320, 460);
        scatter(104, 300, 720, 180);
        scatter(440, 80, 265, 50);
        Ring(bodies[0], 241, 35, 360);
        int ringLimit = std::min(homeCount + 80, int(bodies.size()));
        for (int i = homeCount; i < ringLimit; i += 3) {
            auto b = bodies[i];
            Ring(b, b.radius * 3 / 2, b.radius / 5, b.radius);
        }
        scatter(1100, 26, 80, 18);
        // Meandering debris streams with clumps, gaps and varying widths.
        for (int n = 0; n < 24; ++n) {
            float x = float(rnd.Next(3000, W-3000)), y = float(rnd.Next(3000, W-3000));
            float a = rnd.Next(tau), dx = std::cos(a), dy = std::sin(a);
            for (int i = 0; i < 900; ++i) {
                float t = rnd.Next(-1.f, 1.f);
                float s = 3800*t + rnd.Next(-80.f,80.f);
                float v = 430*std::sin(4*t) + rnd.Next(-1.f,1.f) * (180 + 120*std::cos(17*t));
                int r = 3 + int(std::pow(rnd.Next<float>(), 4.f) * 46);
                Place(int(x + dx*s - dy*v), int(y + dy*s + dx*v), r, rnd.Next(6));
            }
        }
    }
};

// Stable IDs in Terra's baked palette: crust, two host rocks, metal, gem,
// crystal and core. Each family is identifiable even at star-chart scale.
struct Geology { int crust, rock, mantle, metal, gem, crystal, core; };
constexpr Geology geology[]{
    {48, 17, 13, 30, 38, 56, 55}, {52,  8, 19, 31, 32, 53, 42},
    {50, 11, 18, 28, 37, 58, 49}, {54, 12, 16, 23, 34, 51, 40},
    {35, 14,  8,  6, 42, 55, 46}, {59, 10, 15,  5, 36, 49, 63}
};
static_assert(std::size(geology) == std::size(Body::names));

Cell Mineral(Body const& b, int x, int y) {
    float dx = x - b.x + .5f, dy = y - b.y + .5f, r = float(b.radius);
    float d = std::sqrt(dx*dx + dy*dy) / r;
    bool rock = b.radius < 70;
    if (d > (rock ? 1.32f : 1.05f)) return vacuum;
    float folds = Noise(b.seed, 4 + dx*3/r, 4 + dy*3/r);
    float grain = Noise(b.seed+1, x/8.f, y/7.f);
    float depth = 1 - d + (rock ? .25f : .027f)*folds + (rock ? .07f : .009f)*grain;
    if (depth <= 0) return vacuum;
    auto& g = geology[b.type];
    if (rock) {
        if (grain > .43f) return Cell(g.gem);
        return Cell(folds > .22f ? g.metal : depth > .32f ? g.mantle : g.rock);
    }
    float detail = Noise(b.seed+2, x/29.f, y/24.f);
    float t = depth + .055f*folds + .024f*detail + .009f*grain;
    if (depth < .014f) return Cell(g.crust);
    if (t > .875f) return Cell(grain > .32f ? g.crystal : g.core);
    // Some bodies have a fractured inner shell around a suspended core.
    if ((b.seed % 7 == 0 && t > .68f) ||
        (depth > .095f && t < .76f && detail + .36f*grain < -.77f)) return b.Interior();
    float band = t * (b.radius > 500 ? 15.f : 6.f);
    int layer = int(band);
    float vein = Noise(b.seed+3, x/13.f, y/15.f) + .36f*grain;
    if (std::abs(vein) < .074f || grain > .84f) {
        if (detail > .48f) {
            uint32_t hash = Mix(b.seed ^ (x/8 * 3127 + y/8));
            return Cell(hash % (materialCount - firstMetal) + firstMetal);
        }
        return Cell(depth < .28f ? g.metal : depth < .56f ? g.gem : g.crystal);
    }
    if (band - layer < .062f && layer > 0) return Cell(layer % 2 ? g.crystal : g.gem);
    if (t > .80f) return Cell(g.metal);
    return Cell(layer % 2 ? g.mantle : g.rock);
}

} // namespace

void Universe::IndexGiants() {
    giants.clear();
    for (int i = 0; i < int(bodies.size()); ++i)
        if (bodies[i].HasGround()) giants.push_back(i);
    // Keep the G shortcut in catalogue order, but dig rows from left to right.
    giantsByX = giants;
    std::sort(giantsByX.begin(), giantsByX.end(), [this](int a, int b) { return bodies[a].x < bodies[b].x; });
}

Body const* Universe::GiantAt(int x, int y) const {
    // Layout reserves disjoint circles large enough for all surface noise.
    // For a non-vacuum cell, the enclosing circle uniquely identifies its owner.
    for (int id : giants) {
        auto& b = bodies[id];
        int64_t dx = x-b.x, dy = y-b.y, e = Extent(b.radius);
        if (dx*dx + dy*dy < e*e) return &b;
    }
    return nullptr;
}

void Universe::Generate(uint64_t worldSeed, LoadProgress& progress) {
    progress.Begin(LoadProgress::Generating, count);
    seed = worldSeed;
    bodies.clear();
    Layout layout(seed, bodies);
    layout.Plan();
    IndexGiants();
    std::atomic<int> next{};
    auto worker = [&] {
        Cells scratch;
        for (int id; (id = next++) < count; progress.Advance()) {
            auto& chunk = chunks[id];
            chunk = {};
            if (layout.bins[id].empty()) continue;
            int ox = id % cols * S, oy = id / cols * S;
            scratch.fill(vacuum);
            for (int n : layout.bins[id]) {
                auto& b = bodies[n];
                int e = Extent(b.radius);
                for (int y = std::max(oy, b.y-e); y < std::min(oy+S, b.y+e+1); ++y) {
                    for (int x = std::max(ox, b.x-e); x < std::min(ox+S, b.x+e+1); ++x) {
                        auto cell = Mineral(b, x, y);
                        if (cell == vacuum) continue;
                        scratch[Index(x, y)] = cell;
                        ++chunk.occupied;
                    }
                }
            }
            if (chunk.occupied) chunk.cells = std::make_unique<Cells>(scratch);
        }
    };
    std::vector<std::future<void>> workers;
    auto threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    for (unsigned i = 1; i < threads; ++i) workers.push_back(std::async(std::launch::async, worker));
    worker();
    for (auto& job : workers) job.get();
}

void Universe::DigRow(int y, int x0, int x1) {
    int x = std::max(0, x0), end = std::min(W, x1);
    if (x >= end) return;
    auto cut = [&](int until, Cell floor) {
        while (x < until) {
            int first = x, id = Id(x,y);
            x = std::min(until, (x/S + 1)*S);
            auto& c = chunks[id];
            if (!c.cells) continue;
            auto p = c.cells->data() + Index(first,y);
            int n = x - first;
            bool left = first % S == 0 && !terra::Empty(p[0]);
            bool right = x % S == 0 && !terra::Empty(p[n-1]);
            int changed = 0;
            for (int i = 0; i < n; ++i) {
                if (terra::Empty(p[i])) continue;
                p[i] = floor;
                ++changed;
            }
            if (!changed) continue;
            if (floor == vacuum) {
                c.occupied -= changed;
                if (!c.occupied) c.cells.reset();
            }
            c.revision += changed;
            c.renderDirty = c.overviewDirty = true;
            if (left && first) chunks[id-1].renderDirty = true;
            if (right && x < W) chunks[id+1].renderDirty = true;
            if (y && y % S == 0) chunks[id-cols].renderDirty = true;
            if (y+1 < W && (y+1) % S == 0) chunks[id+cols].renderDirty = true;
        }
    };
    // The giant circles are disjoint. Split the row at their boundaries so
    // even a whole-planet excavation never needs a body search per cell.
    for (int id : giantsByX) {
        auto& b = bodies[id];
        int64_t e = Extent(b.radius), dy = y-b.y;
        if (std::abs(dy) >= e || b.x+e <= x || b.x-e >= end) continue;
        int half = int(std::sqrt(e*e - dy*dy - 1)); // strict inequality in GiantAt
        if (b.x+half < x || b.x-half >= end) continue;
        cut(b.x-half, vacuum);
        cut(std::min(end, b.x+half+1), b.Interior());
        if (x == end) return;
    }
    cut(end, vacuum);
}

void Universe::Dig(DigCircle brush, DigCircle const* previous) {
    if (previous && previous->x == brush.x && previous->y == brush.y && previous->radius >= brush.radius) return;

    // Sweep one disk along the pointer path. Each row of this shape is a
    // single interval bounded by the two end caps or their tangent lines.
    auto a = previous ? *previous : brush, b = brush;
    if (a.y > b.y || (a.y == b.y && a.x > b.x)) std::swap(a,b);
    int r = brush.radius;
    double dx = b.x-a.x, dy = b.y-a.y;
    double length = std::sqrt(dx*dx + dy*dy);
    double radius = std::max(.5, double(r)); // keep a single-cell stroke connected
    double tangentY = dy ? radius * dx / length : 0;
    auto halfWidth = [](int radius, int offset) { return int(std::sqrt(radius*radius - offset*offset)); };
    int end = std::min(W, b.y+r+1);
    for (int y = std::max(0,a.y-r); y < end; ++y) {
        int x0, x1;
        if (!dy) {
            int half = halfWidth(r, y-a.y);
            x0 = a.x-half;
            x1 = b.x+half+1;
        } else {
            auto edge = [&](int sign) {
                double centerY = y + sign*tangentY;
                if (centerY <= a.y) return a.x + sign*halfWidth(r,y-a.y);
                if (centerY >= b.y) return b.x + sign*halfWidth(r,y-b.y);
                double offset = ((y-a.y)*dx + sign*radius*length) / dy;
                return a.x + int(sign < 0 ? std::ceil(offset) : std::floor(offset));
            };
            x0 = edge(-1);
            x1 = edge(1)+1;
        }
        // Only the newly covered area can contain diggable cells.
        if (previous && std::abs(y-previous->y) <= previous->radius) {
            int old = halfWidth(previous->radius, y-previous->y);
            DigRow(y, x0, std::min(x1,previous->x-old));
            x0 = std::max(x0,previous->x+old+1);
        }
        DigRow(y,x0,x1);
    }
}

uint16_t Universe::TileIndex(int x, int y) const {
    Cell cell = Get(x,y);
    if (cell == vacuum) return UINT16_MAX;
    int edges = 0;
    if (!terra::Empty(cell)) {
        if (!y || terra::Empty(Get(x,y-1))) edges |= Top;
        if (y+1 == W || terra::Empty(Get(x,y+1))) edges |= Bottom;
        if (!x || terra::Empty(Get(x-1,y))) edges |= Left;
        if (x+1 == W || terra::Empty(Get(x+1,y))) edges |= Right;
    }
    // The last cell of a 65536-square world has index UINT32_MAX.
    uint32_t index = uint32_t(y) * W + x;
    return uint16_t(cell * atlasCols + edges * variants + Mix(uint32_t(seed) ^ index) % variants);
}

} // namespace terra_star
