#include "universe.h"
#include "planet.h"
#include "xx_rnd.h"
#include <bit>
#include <cassert>
#include <cstring>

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

float Sample(uint32_t seed, int x, int y) {
    return Mix(seed ^ (x * 0x9e3779b9u + y * 0x85ebca6bu)) * (2.f / 4294967296.f) - 1.f;
}

float Smooth(float t) { return t * t * (3 - 2 * t); }

float Interpolate(float a, float b, float c, float d, float u, float v) {
    a += u * (c - a);
    b += u * (d - b);
    return a + (b - a) * v;
}

// Small rocks cover too few cells to amortize building a grid.
float Noise(uint32_t seed, float x, float y) {
    int i = int(std::floor(x)), j = int(std::floor(y));
    return Interpolate(Sample(seed,i,j), Sample(seed,i,j+1), Sample(seed,i+1,j), Sample(seed,i+1,j+1),
                       Smooth(x-i), Smooth(y-j));
}

    // Cache only the lattice covering one planet template.
struct NoiseGrid {
    static constexpr int stride = (S + 6) / 7 + 2;
    struct Axis { int index; float weight; } xs[S], ys[S];
    float samples[stride][stride];

    static int PrepareAxis(Axis* axis, int start, int length, auto coordinate) {
        int base = int(std::floor(coordinate(start)));
        for (int i = 0; i < length; ++i) {
            float value = coordinate(start + i);
            int index = int(std::floor(value));
            axis[i] = {index - base, Smooth(value - index)};
        }
        assert(axis[length-1].index + 1 < stride);
        return base;
    }

    void Prepare(uint32_t seed, int x, int y, int w, int h, auto fx, auto fy) {
        int ix = PrepareAxis(xs, x, w, fx), iy = PrepareAxis(ys, y, h, fy);
        for (int j = 0; j <= ys[h-1].index + 1; ++j)
            for (int i = 0; i <= xs[w-1].index + 1; ++i)
                samples[j][i] = Sample(seed, ix+i, iy+j);
    }

    float At(int x, int y) const {
        auto [i,u] = xs[x];
        auto [j,v] = ys[y];
        return Interpolate(samples[j][i], samples[j+1][i], samples[j][i+1], samples[j+1][i+1], u, v);
    }
};

struct PlanetNoise {
    NoiseGrid folds, grain, detail, vein;

    void Prepare(Body const& b, int x, int y, int w, int h) {
        // Keep the original world-coordinate arithmetic, including division order.
        folds.Prepare(b.seed, x, y, w, h,
            [&](int i) { return 4 + (i-b.x+.5f)*3/b.radius; },
            [&](int j) { return 4 + (j-b.y+.5f)*3/b.radius; });
        grain.Prepare(b.seed+1, x, y, w, h, [](int i) { return i/8.f; }, [](int j) { return j/7.f; });
        detail.Prepare(b.seed+2, x, y, w, h, [](int i) { return i/29.f; }, [](int j) { return j/24.f; });
        vein.Prepare(b.seed+3, x, y, w, h, [](int i) { return i/13.f; }, [](int j) { return j/15.f; });
    }
};

// Reserve enough space for the roughest possible silhouette, then use the
// same spatial index to clip bodies to their destination chunks.
constexpr int planetRadius = 70;
constexpr int Extent(int r) { return r + (r < planetRadius ? r / 3 : r / 20) + 2; }
constexpr int largestPlanet = 2179;
static_assert(DigCircle::maxRadius >= Extent(largestPlanet));

struct Layout {
    xx::Rnd rnd;
    std::vector<Body>& bodies;
    std::vector<std::vector<int>> bins;
    WorldFillParams options;
    std::array<bool, 5> available{};

    Layout(uint64_t seed, std::vector<Body>& out, WorldFillParams opts, std::array<bool, 5> tiers)
        : bodies(out), bins(Universe::count), options(opts), available(tiers) {
        rnd.SetSeed(seed);
    }

    int ScaleRadius(int r) const {
        return std::clamp(int(std::lround(float(r) * options.size)), 1, largestPlanet);
    }

    int ScaleLength(float v) const {
        return int(std::lround(v * options.size));
    }

    int ScaleCount(int count) const {
        return std::max(0, int(std::lround(float(count) * options.density)));
    }

    bool CanPlace(int radius) const {
        int tier = PlanetLibrary::TierForRadius(radius);
        return tier >= 0 && tier < int(available.size()) && available[tier];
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
        attempts = ScaleCount(attempts);
        float baseDistance = float(distance) / std::max(options.size, .001f);
        for (int i = 0; i < attempts; ++i) {
            float a = rnd.Next(tau);
            float d = distance + spread * (rnd.Next(-.7f,.7f) + .26f * std::sin(a*5));
            int r = ScaleRadius(2 + int(std::pow(rnd.Next<float>(), 3.f) * std::min(34.f, baseDistance * .045f)));
            if (!CanPlace(r)) continue;
            Place(b.x + int(std::cos(a) * d), b.y + int(std::sin(a) * d), r, rnd.Next(6));
        }
    }

    void Plan() {
        float size = options.size;
        int homeAnchor = -1;
        if (options.homeSystem) {
            struct HomeBody { int dx, dy, radius, type; };
            static constexpr HomeBody home[]{
                {0, 0, 174, 0},
                {-374, -103, 78, 1},
                {391, 64, 66, 2},
                {-329, 172, 36, 4},
                {315, -185, 28, 3},
            };
            for (auto const& h : home) {
                int r = ScaleRadius(h.radius);
                if (!CanPlace(r)) continue;
                int x = C + int(std::lround(float(h.dx) * size));
                int y = C + int(std::lround(float(h.dy) * size));
                if (Place(x, y, r, h.type) && homeAnchor < 0 && h.dx == 0 && h.dy == 0)
                    homeAnchor = int(bodies.size()) - 1;
            }
        }
        int homeCount = int(bodies.size());
        auto scatter = [&](int count, int lo, int hi, int gap) {
            count = ScaleCount(count);
            int scaledGap = std::max(0, ScaleLength(float(gap)));
            for (int n = 0; n < count; ++n) {
                int r = ScaleRadius(rnd.Next(lo, hi));
                if (!CanPlace(r)) continue;
                for (int tries = 0; tries < 100; ++tries) {
                    int x = rnd.Next(W), y = rnd.Next(W);
                    if (std::abs(x-C) < 570 + r && std::abs(y-C) < 340 + r) continue;
                    if (Place(x, y, r, rnd.Next(6), scaledGap)) break;
                }
            }
        };
        scatter(8, 1600, largestPlanet + 1, 800);
        scatter(28, 810, 1320, 460);
        scatter(104, 300, 720, 180);
        scatter(440, 80, 265, 50);
        if (homeAnchor >= 0)
            Ring(bodies[homeAnchor], std::max(1, ScaleLength(241.f)), std::max(1, ScaleLength(35.f)), 360);
        int ringLimit = std::min(homeCount + 80, int(bodies.size()));
        for (int i = homeCount; i < ringLimit; i += 3) {
            auto b = bodies[i];
            Ring(b, b.radius * 3 / 2, b.radius / 5, b.radius);
        }
        scatter(1100, 26, 80, 18);
        // Meandering debris streams with clumps, gaps and varying widths.
        int streams = ScaleCount(24);
        for (int n = 0; n < streams; ++n) {
            float x = float(rnd.Next(3000, W-3000)), y = float(rnd.Next(3000, W-3000));
            float a = rnd.Next(tau), dx = std::cos(a), dy = std::sin(a);
            for (int i = 0; i < 900; ++i) {
                float t = rnd.Next(-1.f, 1.f);
                float s = 3800*t + rnd.Next(-80.f,80.f);
                float v = 430*std::sin(4*t) + rnd.Next(-1.f,1.f) * (180 + 120*std::cos(17*t));
                int r = ScaleRadius(3 + int(std::pow(rnd.Next<float>(), 4.f) * 46));
                if (!CanPlace(r)) continue;
                Place(int(x + dx*s*size - dy*v*size), int(y + dy*s*size + dx*v*size), r, rnd.Next(6));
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

Cell Mineral(Body const& b, int x, int y, PlanetNoise const& noise, int i, int j,
             PlanetRecipe const* recipe = nullptr) {
    float dx = x - b.x + .5f, dy = y - b.y + .5f, r = float(b.radius);
    float d = std::sqrt(dx*dx + dy*dy) / r;
    bool rock = !recipe && b.radius < planetRadius;
    if (d > (rock ? 1.32f : PlanetRecipe::sphereLimit)) return vacuum;
    float folds = rock ? Noise(b.seed, 4 + dx*3/r, 4 + dy*3/r) : noise.folds.At(i,j);
    float grain = rock ? Noise(b.seed+1, x/8.f, y/7.f) : noise.grain.At(i,j);
    float depth = 1 - d + (rock ? .25f : .027f)*folds + (rock ? .07f : .009f)*grain;
    if (depth <= 0) return vacuum;
    auto& g = geology[b.type];
    if (rock) {
        if (grain > .43f) return Cell(g.gem);
        return Cell(folds > .22f ? g.metal : depth > .32f ? g.mantle : g.rock);
    }
    float detail = noise.detail.At(i,j);
    float t = depth + .055f*folds + .024f*detail + .009f*grain;
    if (depth < .014f) return Cell(g.crust);
    if (t > .875f) return Cell(grain > .32f ? g.crystal : g.core);
    // Some bodies have a fractured inner shell around a suspended core.
    float caveThreshold = recipe ? -.77f + (recipe->caves - 100) * .006f : -.77f;
    if ((b.seed % 7 == 0 && t > .68f && (!recipe || recipe->caves > 0)) ||
        (depth > .095f && t < .76f && detail + .36f*grain < caveThreshold)) return b.Interior();
    float band = t * (b.radius > 500 ? 15.f : 6.f);
    int layer = int(band);
    float vein = noise.vein.At(i,j) + .36f*grain;
    float richness = recipe ? recipe->veins * .01f : 1.f;
    if (std::abs(vein) < .074f * richness || grain > 1.f - .16f * richness) {
        if (detail > .48f) {
            uint32_t hash = Mix(b.seed ^ (x/8 * 3127 + y/8));
            return Cell(hash % (materialCount - firstMetal) + firstMetal);
        }
        return Cell(depth < .28f ? g.metal : depth < .56f ? g.gem : g.crystal);
    }
    if (band - layer < .062f * richness && layer > 0) return Cell(layer % 2 ? g.crystal : g.gem);
    if (t > .80f) return Cell(g.metal);
    return Cell(layer % 2 ? g.mantle : g.rock);
}

// Light can change across a seam, including diagonally, without any change
// to the material or the exposed edges of the neighboring tiles.
void InvalidateTerrain(Universe& world, int x0, int y0, int x1, int y1) {
    constexpr int pad = Universe::lightBorder;
    int lastX = std::min(world.size.x - 1, x1 + pad) / S;
    int lastY = std::min(world.size.y - 1, y1 + pad) / S;
    for (int y = std::max(0, y0 - pad) / S; y <= lastY; ++y)
        for (int x = std::max(0, x0 - pad) / S; x <= lastX; ++x) {
            auto& chunk = world.chunks[y * Universe::cols + x];
            chunk.renderDirty = true;
            // Overview lighting is baked per chunk and reads neighbouring
            // terrain within the light radius, so refresh seams too.
            chunk.overviewDirty = true;
        }
}

} // namespace

void PlanetRecipe::Generate(Universe::Cells& cells) const {
    assert(Valid());
    Body body{S/2, S/2, radius, type, uint32_t(seed)};
    float limit = float(radius) * PlanetRecipe::sphereLimit;
    float center = S * .5f - .5f;
    int x0 = std::max(0, int(std::floor(center - limit)) - 1);
    int x1 = std::min(S, int(std::ceil(center + limit)) + 2);
    int y0 = std::max(0, int(std::floor(center - limit)) - 1);
    int y1 = std::min(S, int(std::ceil(center + limit)) + 2);
    cells.fill(vacuum);
    if (x0 >= x1 || y0 >= y1) return;
    PlanetNoise noise;
    noise.Prepare(body, x0, y0, x1 - x0, y1 - y0);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            cells[Universe::Index(x,y)] = Mineral(body, x, y, noise, x - x0, y - y0, this);
}

Universe::Universe() : chunks(count) {}

Universe::Universe(Size room) : size(room), chunks(1) {
    assert(room.x >= 6 && room.x <= side && room.y >= 6 && room.y <= side);
}

void Universe::FillRoom(Cell material) {
    cargo = {};
    assert(IsRoom() && !terra::Empty(material) && material < terra::materialCount);
    auto& chunk = chunks.front();
    chunk = {};
    chunk.generated = true;
    chunk.cells = std::make_unique<Cells>();
    for (int y = 0; y < size.y; ++y)
        std::fill_n(chunk.cells->data() + Index(0,y), size.x, material);
    chunk.occupied = size.x * size.y;
}

void Universe::FillTreasureRoom() {
    // Eight columns, split around the 4-cell launch corridor. Leave the row
    // below each sample open for its caption and access from either side.
    constexpr int columns = 8, rows = 6;
    static_assert([] {
        int count = 0;
        for (int id = 0; id < terra::materialCount; ++id) count += HasTreasure(Cell(id));
        return count;
    }() == columns * rows);
    assert(IsRoom() && size.x >= 20 && size.y >= 2*rows);
    cargo = {};
    auto& chunk = chunks.front();
    chunk = {};
    chunk.generated = true;
    chunk.cells = std::make_unique<Cells>();
    for (int id = 0; id < terra::materialCount; ++id) {
        if (!HasTreasure(Cell(id))) continue;
        int i = chunk.occupied++;
        int col = i % columns;
        int slot = std::min(col, columns-1-col);
        int left = (2*slot+1) * (size.x/2-1) / columns;
        int x = col < columns/2 ? left : size.x-1-left;
        int y = (i / columns) * size.y / rows;
        (*chunk.cells)[Index(x,y)] = Cell(id);
    }
}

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

namespace {

Cell LibraryCell(Body const& body, PlanetAsset const* asset, int x, int y) {
    if (!asset) return vacuum;
    double scale = double(asset->recipe.radius) / std::max(1, body.radius);
    int sx = int(std::floor(Universe::side * .5 + (x - body.x) * scale));
    int sy = int(std::floor(Universe::side * .5 + (y - body.y) * scale));
    if (sx < 0 || sy < 0 || sx >= Universe::side || sy >= Universe::side) return vacuum;
    return asset->cells[Universe::Index(sx, sy)];
}

} // namespace

void Universe::ResetEmpty(uint64_t worldSeed) {
    assert(!IsRoom());
    size = {width, width};
    seed = worldSeed;
    bodies.clear();
    giants.clear();
    giantsByX.clear();
    cellArena.reset();
    chunks.clear();
    chunks.resize(count);
    for (auto& chunk : chunks) chunk.generated = true;
    cargo = {};
    explored.assign(fogBytes, 0);
    ResetFogCache();
    exploredRevision = savedExploredRevision = 0;
    shipPose = {};
    viewState = {};
    planetLibrary.reset();
}

void Universe::Fill(uint64_t worldSeed, std::shared_ptr<PlanetLibrary const> library, WorldFillParams const& params) {
    assert(!IsRoom());
    seed = worldSeed;
    WorldFillParams safe = params;
    safe.density = std::clamp(safe.density, 0.f, 2.f);
    safe.size = std::clamp(safe.size, .25f, 2.f);
    for (auto& ratio : safe.tierRatio) ratio = std::clamp(ratio, 0.f, 1.f);
    auto source = library ? std::move(library) : PlanetLibrary::BuiltIn();
    auto filtered = std::make_shared<PlanetLibrary>(source->Filtered(seed, safe.tierRatio));
    planetLibrary = filtered;
    cellArena.reset();
    bodies.clear();
    std::array<bool, 5> available{};
    for (int tier = 0; tier < int(available.size()); ++tier)
        available[tier] = planetLibrary->HasTier(tier);
    Layout layout(seed, bodies, safe, available);
    layout.Plan();
    for (uint32_t i = 0; i < bodies.size(); ++i)
        bodies[i].seed = planetLibrary->Choose(seed, i, bodies[i].radius, bodies[i].type);
    IndexGiants();
    chunks.clear();
    chunks.resize(count);
    explored.assign(fogBytes, 0);
    ResetFogCache();
    exploredRevision = savedExploredRevision = 0;
    shipPose = {};
    viewState = {};
    cargo = {};
    GenerateAll();
}


bool Universe::IsExploredBlock(int bx, int by) const {
    if (IsRoom() || explored.empty()) return true;
    if (bx < 0 || by < 0 || bx >= fogSide || by >= fogSide) return false;
    return (explored[size_t(by) * fogPackedWidth + (bx >> 3)] >> (bx & 7)) & 1;
}

bool Universe::IsExplored(int x, int y) const {
    if (IsRoom()) return true;
    if (x < 0 || y < 0 || x >= size.x || y >= size.y) return false;
    return IsExploredBlock(x / fogBlock, y / fogBlock);
}

void Universe::ResetFogCache() {
    allExplored = false;
    fogSpans.assign(fogSide, {});
}

int Universe::RevealAll() {
    int revealed = fogSide * fogSide;
    static_assert(fogBytes % sizeof(uint64_t) == 0);
    for (size_t i = 0; i < fogBytes; i += sizeof(uint64_t)) {
        uint64_t word;
        std::memcpy(&word, explored.data() + i, sizeof(word));
        revealed -= std::popcount(word);
    }
    if (revealed) {
        std::fill(explored.begin(), explored.end(), uint8_t(0xff));
        ++exploredRevision;
    }
    allExplored = true;
    return revealed;
}

int Universe::RevealSpan(int by, int lo, int end) {
    auto& known = fogSpans[by];
    if (lo >= known.lo && end <= known.end) return 0;
    auto row = explored.data() + size_t(by) * fogPackedWidth;
    int revealed{};
    auto fill = [&](int first, int stop) {
        for (int b = first; b < stop;) {
            int n = std::min(stop - b, 8 - (b & 7));
            uint8_t mask = uint8_t(((1u << n) - 1) << (b & 7));
            auto& byte = row[b >> 3];
            revealed += std::popcount(uint8_t(mask & ~byte));
            byte |= mask;
            b += n;
        }
    };
    if (end < known.lo || lo > known.end) {
        fill(lo, end);
        known = {lo, end};
    } else {
        fill(lo, known.lo);
        fill(known.end, end);
        known = {std::min(lo, known.lo), std::max(end, known.end)};
    }
    return revealed;
}

int Universe::RevealCircle(double cx, double cy, double radius) {
    if (explored.empty() || allExplored || radius <= 0) return 0;
    double farX = std::max(cx, width - cx), farY = std::max(cy, width - cy);
    if (radius * radius >= farX * farX + farY * farY) return RevealAll();
    int bx0 = std::clamp(int(std::floor((cx - radius) / fogBlock)), 0, fogSide - 1);
    int by0 = std::clamp(int(std::floor((cy - radius) / fogBlock)), 0, fogSide - 1);
    int bx1 = std::clamp(int(std::floor((cx + radius) / fogBlock)), 0, fogSide - 1);
    int by1 = std::clamp(int(std::floor((cy + radius) / fogBlock)), 0, fogSide - 1);
    double limit = radius * radius;
    int revealed{};
    // Each row intersects a contiguous range. Retain the exact edge test for tangencies.
    for (int by = by0; by <= by1; ++by) {
        double ny = std::clamp(cy, double(by * fogBlock), double((by + 1) * fogBlock));
        double dy = ny - cy;
        double rem = limit - dy*dy;
        if (rem < 0) continue;
        double dxr = std::sqrt(rem);
        int lo = std::max(bx0, int(std::floor((cx - dxr) / fogBlock)) - 1);
        int hi = std::min(bx1, int(std::floor((cx + dxr) / fogBlock)) + 1);
        auto outside = [&](int bx) {
            double dx = std::clamp(cx, double(bx * fogBlock), double((bx + 1) * fogBlock)) - cx;
            return dx*dx + dy*dy > limit;
        };
        while (lo <= hi && outside(lo)) ++lo;
        while (lo <= hi && outside(hi)) --hi;
        if (lo <= hi) revealed += RevealSpan(by, lo, hi + 1);
    }
    if (revealed) ++exploredRevision;
    return revealed;
}

int Universe::RevealRect(double x0, double y0, double x1, double y1) {
    if (explored.empty() || allExplored) return 0;
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    if (x1 <= 0 || y1 <= 0 || x0 >= width || y0 >= width) return 0;
    int bx0 = std::clamp(int(std::floor(x0 / fogBlock)), 0, fogSide - 1);
    int by0 = std::clamp(int(std::floor(y0 / fogBlock)), 0, fogSide - 1);
    int bx1 = std::clamp(int(std::ceil(x1 / fogBlock)) - 1, 0, fogSide - 1);
    int by1 = std::clamp(int(std::ceil(y1 / fogBlock)) - 1, 0, fogSide - 1);
    if (bx0 > bx1 || by0 > by1) return 0;
    int revealed{};
    if (!bx0 && !by0 && bx1 == fogSide - 1 && by1 == fogSide - 1) return RevealAll();
    for (int by = by0; by <= by1; ++by) revealed += RevealSpan(by, bx0, bx1 + 1);
    if (revealed) ++exploredRevision;
    return revealed;
}


bool Universe::GenerateAll() {
    if (IsRoom()) return false;
    // Iterate bodies and their overlapping chunk windows instead of scanning
    // every body for every chunk. Layout reserves disjoint extents, so every
    // chunk is filled in time linear in the amount of generated terrain.
    for (auto const& b : bodies) {
        int e = Extent(b.radius);
        auto asset = planetLibrary ? planetLibrary->Find(b.seed) : nullptr;
        int cx0 = std::max(0, (b.x - e) / S), cx1 = std::min(cols - 1, (b.x + e) / S);
        int cy0 = std::max(0, (b.y - e) / S), cy1 = std::min(cols - 1, (b.y + e) / S);
        for (int cy = cy0; cy <= cy1; ++cy) for (int cx = cx0; cx <= cx1; ++cx) {
            auto& chunk = chunks[cy * cols + cx];
            if (chunk.generated) continue;
            int ox = cx * S, oy = cy * S;
            int x0 = std::max(ox, b.x - e), x1 = std::min(ox + S, b.x + e + 1);
            int y0 = std::max(oy, b.y - e), y1 = std::min(oy + S, b.y + e + 1);
            if (x0 >= x1 || y0 >= y1) continue;
            for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
                auto cell = LibraryCell(b, asset, x, y);
                if (cell == vacuum) continue;
                if (!chunk.cells) {
                    chunk.cells = std::make_unique<Cells>();
                    chunk.cells->fill(vacuum);
                }
                (*chunk.cells)[Index(x, y)] = cell;
                ++chunk.occupied;
                chunk.revision = 1;
            }
        }
    }
    bool any = false;
    for (auto& chunk : chunks) {
        if (chunk.generated) continue;
        chunk.generated = true;
        any = true;
    }
    if (any) {
        // Every chunk may now see different neighbours: refresh terrain light
        // maps and overview pages together.
        for (auto& chunk : chunks) chunk.renderDirty = chunk.overviewDirty = true;
    }
    return any;
}

int Universe::PaintDisk(int cx, int cy, int radius, Cell material) {
    return PaintDiskCells(cx, cy, radius, [material](int, int) { return material; });
}

int Universe::PaintDiskCells(int cx, int cy, int radius, std::function<Cell(int, int)> const& materialAt,
                             std::function<uint16_t(int, int)> const& healthAt) {
    radius = std::max(0, radius);
    int changed = 0;
    for (int dy = -radius; dy <= radius; ++dy) {
        int y = cy + dy;
        if (y < 0 || y >= size.y) continue;
        int half = int(std::sqrt(double(radius * radius - dy * dy)));
        int x0 = std::max(0, cx - half), x1 = std::min(size.x - 1, cx + half);
        for (int x = x0; x <= x1; ++x) {
            Cell material = materialAt(x, y);
            if (material >= terra::materialCount) material = vacuum;
            auto& chunk = chunks[Id(x, y)];
            int idx = Index(x, y);
            if (material == vacuum) {
                if (!chunk.cells) continue;
                Cell old = (*chunk.cells)[idx];
                if (old == vacuum) continue;
                (*chunk.cells)[idx] = vacuum;
                if (chunk.health) (*chunk.health)[idx] = 0;
                --chunk.occupied;
                ++chunk.revision;
                ++changed;
            } else {
                if (!chunk.cells) {
                    chunk.cells = std::make_unique<Cells>();
                    chunk.cells->fill(vacuum);
                    chunk.occupied = 0;
                    chunk.generated = true;
                    chunk.renderDirty = chunk.overviewDirty = true;
                }
                Cell old = (*chunk.cells)[idx];
                auto hp = healthAt ? healthAt(x, y) : MaxHealth(material);
                if (old == material && (!healthAt || hp == GetHealth(x, y))) continue;
                if (hp != MaxHealth(material)) chunk.EnsureHealth();
                (*chunk.cells)[idx] = material;
                if (old == vacuum) ++chunk.occupied;
                if (chunk.health) (*chunk.health)[idx] = hp;
                ++chunk.revision;
                ++changed;
            }
        }
    }
    if (changed) {
        int bx0 = std::max(0, cx - radius), bx1 = std::min(size.x - 1, cx + radius);
        int by0 = std::max(0, cy - radius), by1 = std::min(size.y - 1, cy + radius);
        for (int cyi = by0 / S; cyi <= by1 / S; ++cyi)
            for (int cxi = bx0 / S; cxi <= bx1 / S; ++cxi) {
                auto& chunk = chunks[cyi * cols + cxi];
                if (chunk.cells && chunk.occupied == 0) {
                    chunk.cells = nullptr;
                    chunk.health.reset();
                }
            }
        InvalidateTerrain(*this, bx0, by0, bx1, by1);
    }
    return changed;
}

void Universe::ClearLaunchArea() {
    for (int y = size.y/2-2; y < size.y/2+2; ++y)
        DigRow(y, size.x/2-2, size.x/2+2, nullptr, false);
}

void Universe::DigRow(int y, int x0, int x1, BrokenTiles* broken, bool collect) {
    int x = std::max(0, x0), end = std::min(size.x, x1);
    if (x >= end) return;
    auto cut = [&](int until, Cell floor) {
        while (x < until) {
            int first = x, id = Id(x,y);
            x = std::min(until, (x/S + 1)*S);
            auto& c = chunks[id];
            if (!c.cells) continue;
            auto p = c.cells->data() + Index(first,y);
            int n = x - first;
            int changed = 0;
            for (int i = 0; i < n; ++i) {
                if (terra::Empty(p[i])) continue;
                // Credit once at removal, in the same save snapshot as the
                // mined cell. Animation limits and skipping Draw never cost loot.
                bool treasure = collect && HasTreasure(p[i]);
                if (treasure) {
                    ++cargo.counts[p[i]];
                    ++cargo.total;
                }
                if (broken) {
                    bool burst = broken->count < broken->tiles.size();
                    bool pickup = treasure && broken->treasureCount < broken->treasures.size();
                    if (burst || pickup) {
                        BrokenTiles::Tile tile{first+i, y, TileIndex(first+i,y)};
                        if (burst) broken->tiles[broken->count++] = tile;
                        if (pickup) broken->treasures[broken->treasureCount++] = tile;
                    }
                }
                p[i] = floor;
                if (c.health) (*c.health)[Index(first+i,y)] = 0;
                ++changed;
            }
            if (!changed) continue;
            if (floor == vacuum) {
                c.occupied -= changed;
                if (!c.occupied) { c.cells.reset(); c.health.reset(); }
            }
            c.revision += changed;
            c.overviewDirty = true;
            InvalidateTerrain(*this, first, y, x-1, y);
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

void Universe::Chunk::EnsureHealth() {
    if (health) return;
    health = std::make_unique_for_overwrite<Health>();
    for (size_t i = 0; i < cells->size(); ++i) (*health)[i] = MaxHealth((*cells)[i]);
}

bool Universe::Damage(int x, int y, uint16_t amount, BrokenTiles* broken) {
    if (x < 0 || x >= size.x || y < 0 || y >= size.y || !amount) return false;
    auto health = GetHealth(x, y);
    if (!health) return false;
    if (amount >= health) {
        // Share the brush's exposed ground, chunk lifetime and neighbor invalidation rules.
        DigRow(y, x, x+1, broken);
        return true;
    }
    auto& c = chunks[Id(x, y)];
    c.EnsureHealth();
    (*c.health)[Index(x, y)] = uint16_t(health - amount);
    ++c.revision;
    return false;
}

static void SweepRows(int height, DigCircle brush, DigCircle const* previous, auto row) {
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
    int end = std::min(height, b.y+r+1);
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
            row(y, x0, std::min(x1,previous->x-old));
            x0 = std::max(x0,previous->x+old+1);
        }
        row(y,x0,x1);
    }
}

void Universe::Dig(DigCircle brush, DigCircle const* previous, BrokenTiles* broken) {
    SweepRows(size.y, brush, previous, [&](int y, int x0, int x1) { DigRow(y,x0,x1,broken); });
}

void PlanetDocument::Paint(DigCircle brush, uint8_t material, DigCircle const* previous) {
    assert(material == PlanetDesign::natural || material < terra::materialCount);
    auto recipe = Current().recipe;
    SweepRows(S, brush, previous, [&](int y, int x0, int x1) {
        for (int x = std::max(0,x0); x < std::min(S,x1); ++x) {
            if (!recipe.ContainsCell(x,y)) continue;
            int i = Universe::Index(x,y);
            if (Current().paint[i] != material) Edit().paint[i] = material;
        }
    });
}

void PlanetDocument::RestoreSaved(DigCircle brush, DigCircle const* previous) {
    auto recipe = Current().recipe;
    SweepRows(S, brush, previous, [&](int y, int x0, int x1) {
        for (int x = std::max(0,x0); x < std::min(S,x1); ++x) {
            if (!recipe.ContainsCell(x,y)) continue;
            int i = Universe::Index(x,y);
            auto value = saved.paint[i];
            if (Current().paint[i] != value) Edit().paint[i] = value;
        }
    });
}

uint16_t Universe::TileIndex(int x, int y) const {
    Cell cell = Get(x,y);
    if (cell == vacuum) return UINT16_MAX;
    int edges = 0;
    if (!terra::Empty(cell)) {
        if (!y || terra::Empty(Get(x,y-1))) edges |= Top;
        if (y+1 == size.y || terra::Empty(Get(x,y+1))) edges |= Bottom;
        if (!x || terra::Empty(Get(x-1,y))) edges |= Left;
        if (x+1 == size.x || terra::Empty(Get(x+1,y))) edges |= Right;
    }
    // The last cell of a 65536-square world has index UINT32_MAX.
    uint32_t index = uint32_t(y) * W + x;
    return uint16_t(cell * atlasCols + edges * variants + Mix(uint32_t(seed) ^ index) % variants);
}

} // namespace terra_star
