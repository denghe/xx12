#include "terrain.h"
#include "gems.h"
#include <array>
#include <string_view>

namespace terraex {
namespace {
using enum Material;

constexpr float TwoPi = 6.28318530717958647692f;

// ---- 9-site meteorite field ------------------------------------------------
// The asteroid silhouette is evaluated at the 1/3-cell lattice sites, not at
// whole cells, so boundaries get natural meteorite-like contours instead of
// blocky cell staircases. Each meteor is an irregular lobed blob with craters.
struct Meteor {
    float cx, cy, radius, aspect, cosRot, sinRot;
    float amp[4], k[4], phase[4];
    int craters;
    float craterAngle[5], craterDepth[5], craterWidth[5];
    float core, bound2;
};

float Rnd(uint32_t salt) {
    uint32_t x = salt * 0x9e3779b9u + 0x85ebca6bu;
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return float(x & 0xffffffu) / 16777215.f;
}

Meteor MakeMeteor(float cx, float cy, float radius, float aspect, float rot, uint32_t seed, int craters, float core) {
    Meteor m{};
    m.cx = cx; m.cy = cy; m.radius = radius; m.aspect = aspect;
    m.cosRot = std::cos(rot); m.sinRot = std::sin(rot);
    constexpr float ks[4]{2.f, 3.f, 5.f, 9.f};
    m.amp[0] = radius * (.06f + .10f * Rnd(seed + 1));
    m.amp[1] = radius * (.04f + .08f * Rnd(seed + 2));
    m.amp[2] = radius * (.02f + .06f * Rnd(seed + 3));
    m.amp[3] = radius * (.01f + .04f * Rnd(seed + 4));
    for (int i = 0; i < 4; ++i) { m.k[i] = ks[i]; m.phase[i] = Rnd(seed + 10 + i) * TwoPi; }
    m.craters = std::clamp(craters, 0, 5);
    for (int i = 0; i < m.craters; ++i) {
        m.craterAngle[i] = Rnd(seed + 20 + i) * TwoPi;
        m.craterDepth[i] = radius * (.06f + .16f * Rnd(seed + 30 + i));
        m.craterWidth[i] = .07f + .16f * Rnd(seed + 40 + i);
    }
    m.core = core;
    float maxR = radius;
    for (int i = 0; i < 4; ++i) maxR += m.amp[i];
    float b = maxR * std::max(aspect, 1.f) + 2.f;
    m.bound2 = b * b;
    return m;
}

bool InsideMeteor(Meteor const& m, float wx, float wy) {
    float dx = wx - m.cx, dy = wy - m.cy;
    float d2 = dx * dx + dy * dy;
    if (d2 <= m.core * m.core) return true;
    if (d2 > m.bound2) return false;
    float lx = (dx * m.cosRot + dy * m.sinRot) / m.aspect;
    float ly = -dx * m.sinRot + dy * m.cosRot;
    float r2 = lx * lx + ly * ly;
    float theta = std::atan2(ly, lx);
    float R = m.radius;
    for (int i = 0; i < 4; ++i) R += m.amp[i] * std::sin(m.k[i] * theta + m.phase[i]);
    for (int i = 0; i < m.craters; ++i) {
        float diff = theta - m.craterAngle[i];
        while (diff > 3.14159265f) diff -= TwoPi;
        while (diff < -3.14159265f) diff += TwoPi;
        R -= m.craterDepth[i] * std::exp(-(diff * diff) / (2.f * m.craterWidth[i] * m.craterWidth[i]));
    }
    return r2 < R * R;
}

std::array<Meteor, 11> const& Meteors() {
    static const std::array<Meteor, 11> list = [] {
        return std::array<Meteor, 11>{
            MakeMeteor(128.f, 128.f, 86.f, 1.05f, 0.35f, 0xA1B2C3D4u, 5, 62.f),
            MakeMeteor(14.f, 18.f, 7.0f, 1.35f, 0.5f, 0x1111u, 2, 0.f),
            MakeMeteor(44.f, 12.f, 5.0f, 1.50f, 0.2f, 0x2222u, 1, 0.f),
            MakeMeteor(232.f, 22.f, 10.0f, 1.25f, 2.1f, 0x3333u, 3, 0.f),
            MakeMeteor(243.f, 60.f, 5.5f, 1.50f, 1.1f, 0x4444u, 2, 0.f),
            MakeMeteor(236.f, 212.f, 9.0f, 1.30f, 0.8f, 0x5555u, 3, 0.f),
            MakeMeteor(194.f, 243.f, 5.0f, 1.40f, 2.7f, 0x6666u, 1, 0.f),
            MakeMeteor(36.f, 238.f, 9.0f, 1.25f, 1.7f, 0x7777u, 3, 0.f),
            MakeMeteor(102.f, 245.f, 4.5f, 1.50f, 0.4f, 0x8888u, 1, 0.f),
            MakeMeteor(9.f, 180.f, 4.0f, 1.30f, 0.9f, 0x9999u, 1, 0.f),
            MakeMeteor(214.f, 14.f, 5.5f, 1.40f, 2.3f, 0xAAAAu, 2, 0.f)
        };
    }();
    return list;
}

bool InsideBody(float wx, float wy) {
    for (auto const& m : Meteors()) if (InsideMeteor(m, wx, wy)) return true;
    return false;
}

Material CellMaterial(int x, int y) {
    // Mineral seams; solid rock is carved into cave channels per lattice site.
    float u = x + 4 * std::sin(y * .17f), v = y + 3 * std::cos(x * .13f);
    float vein = std::sin(u * .74f + v * .42f) + std::cos(v * .83f - u * .29f);
    if (vein < -1.78f) return Iron;
    if (vein > 1.83f) return std::sin(x * .23f - y * .16f) > 0 ? Gold : Crystal;
    return Rock;
}

// Sparse hairline stone cracks evaluated at the 1/3-cell lattice sites: only
// a few long meandering fissures cross the asteroid instead of a dense
// channel network, so most of the interior stays solid rock. Thresholds are
// scaled by the local field gradient (perpendicular half-width in cells), and
// kept above the lattice half-diagonal (~0.236 cell), so every crack stays
// continuous through the 1/3-cell sampling instead of breaking into segments.
bool InsideFissure(float wx, float wy) {
    float u = wx + 7.f * std::sin(wy * .061f + .9f) + 2.f * std::sin(wy * .17f + 2.1f);
    float v = wy + 6.f * std::sin(wx * .053f + .4f) + 1.8f * std::sin(wx * .15f + 1.7f);
    float uy = 7.f * .061f * std::cos(wy * .061f + .9f) + 2.f * .17f * std::cos(wy * .17f + 2.1f);
    float vx = 6.f * .053f * std::cos(wx * .053f + .4f) + 1.8f * .15f * std::cos(wx * .15f + 1.7f);
    float argA = u * .068f + .8f * std::sin(v * .047f);
    float ca = .8f * .047f * std::cos(v * .047f);
    float ax = .068f + ca * vx;
    float ay = .068f * uy + ca;
    float argB = v * .058f + .7f * std::sin(u * .043f + 1.3f);
    float cb = .7f * .043f * std::cos(u * .043f + 1.3f);
    float bx = .058f * vx + cb;
    float by = .058f + cb * uy;
    float halfWidth = .34f + .05f * std::sin(wx * .13f + wy * .11f + .9f);
    return std::abs(std::sin(argA)) < halfWidth * std::sqrt(ax * ax + ay * ay) ||
           std::abs(std::sin(argB)) < halfWidth * std::sqrt(bx * bx + by * by);
}

float SegmentDist2(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    float qx = ax + t * dx, qy = ay + t * dy;
    return (px - qx) * (px - qx) + (py - qy) * (py - qy);
}

bool InCircle(float a, float b, float cx, float cy, float r) {
    float dx = a - cx, dy = b - cy;
    return dx * dx + dy * dy <= r * r;
}

bool InCapsule(float a, float b, float ax, float ay, float bx, float by, float r) {
    return SegmentDist2(a, b, ax, ay, bx, by) <= r * r;
}

// Landing annex: a smooth rock lobe attached to the main asteroid east side.
// Coordinates are local to Terrain::landing (a = x offset, b = y offset).
bool InsideAnnex(float wx, float wy) {
    float a = wx - Terrain::landing.x, b = wy - Terrain::landing.y;
    return InCircle(a, b, 6.8f, 10.4f, 5.4f) || InCircle(a, b, 11.5f, 8.0f, 6.0f) ||
           InCircle(a, b, 14.0f, 3.8f, 6.2f) || InCircle(a, b, 17.0f, 6.0f, 6.5f) ||
           InCircle(a, b, 15.0f, 11.0f, 4.2f);
}

// Carved cave space around the ship berth, entry corridor, upper chamber,
// exit mouth and the three gem-ore alcoves. Every shape is evaluated at
// the 1/3-cell lattice sites, so walls get rounded 9-site contours.
bool InsideCarve(float wx, float wy) {
    float a = wx - Terrain::landing.x, b = wy - Terrain::landing.y;
    if (InCircle(a, b, 6.1f, 10.9f, 2.0f)) return true;                    // ship berth
    // 45-degree entry corridor: axis-aligned / diagonal capsule edges map
    // directly onto the lattice and render as straight rounded walls.
    if (InCapsule(a, b, 6.1f, 10.9f, 12.1f, 4.9f, 1.82f)) return true;
    if (InCircle(a, b, 13.5f, 3.5f, 3.7f)) return true;                    // upper chamber
    if (InCapsule(a, b, 13.5f, 3.5f, 28.0f, 3.0f, 2.1f)) return true;     // exit mouth to space
    // A narrow diagonal seam joins the ore to the entrance corridor.
    return InCapsule(a, b, 10.8f, 6.2f, 12.83f, 9.83f, .38f) ||
           InCapsule(a, b, 12.83f, 9.83f, 15.33f, 12.33f, .53f) ||
           InCapsule(a, b, 15.5f, 12.5f, 16.67f, 11.33f, .51f);
}
} // namespace

uint8_t Terrain::Mask(int x, int y) const {
    return uint8_t(Solid(x, y - 1) * Up | Solid(x + 1, y) * Right | Solid(x, y + 1) * Down | Solid(x - 1, y) * Left);
}

void Terrain::Generate() {
    pending.clear();
    for (auto& c : chunks) {
        c.dirty.reset();
        ++c.revision;
    }
    constexpr int N = maskSide;
    std::vector<uint8_t> groundGrid(size_t(N) * N, 0), rockGrid(size_t(N) * N, 0);
    for (int y = 0; y < width; ++y) for (int x = 0; x < width; ++x) {
        for (int zone = 1; zone <= 9; ++zone) {
            auto c = ZoneCenter(zone);
            float wx = x + c.x, wy = y + c.y;
            bool annex = InsideAnnex(wx, wy);
            if (!InsideBody(wx, wy) && !annex) continue;
            int col = (zone - 1) % 3, row = 2 - (zone - 1) / 3;
            size_t gi = size_t(y * 3 + row) * N + (x * 3 + col);
            groundGrid[gi] = 1;
            if (!InsideCarve(wx, wy) && (annex || !InsideFissure(wx, wy))) rockGrid[gi] = 1;
        }
    }
    // Clear the ore silhouettes with a one-pixel margin against the bevel.
    static_assert(GemVein::pixelsPerCell % 3 == 0);
    constexpr int pixelsPerSite = GemVein::pixelsPerCell / 3;
    for (auto& cluster : GemVein::clusters) {
        for (int y = 0; y < GemVein::height; ++y) for (int x = 0; x < GemVein::width; ++x) {
            if (cluster.rows[y][x] == '.') continue;
            int px = cluster.offset.x + x, py = cluster.offset.y + y;
            for (int sy = (py - 1) / pixelsPerSite; sy <= (py + 1) / pixelsPerSite; ++sy)
                for (int sx = (px - 1) / pixelsPerSite; sx <= (px + 1) / pixelsPerSite; ++sx)
                    rockGrid[(landing.y * 3 + sy) * N + landing.x * 3 + sx] = 0;
        }
    }
    // Morphological cleanup on the 1/3-cell lattice: remove tiny isolated
    // rock specks (<=2 sites) and fill single-site pinholes so they cannot be
    // amplified into bright dots or dark boxes by the wide bevel.
    {
        std::vector<uint8_t> seen(size_t(N) * N, 0);
        std::vector<int> stack, comp;
        for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
            int start = y * N + x;
            if (!rockGrid[start] || seen[start]) continue;
            stack.clear(); comp.clear();
            stack.push_back(start); seen[start] = 1;
            while (!stack.empty()) {
                int i = stack.back(); stack.pop_back(); comp.push_back(i);
                int cx = i % N, cy = i / N;
                for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                    if (!dx && !dy) continue;
                    int nx = cx + dx, ny = cy + dy;
                    if (unsigned(nx) >= unsigned(N) || unsigned(ny) >= unsigned(N)) continue;
                    int j = ny * N + nx;
                    if (rockGrid[j] && !seen[j]) { seen[j] = 1; stack.push_back(j); }
                }
            }
            if (comp.size() <= 2) for (int i : comp) rockGrid[i] = 0;
        }
        for (int y = 1; y + 1 < N; ++y) for (int x = 1; x + 1 < N; ++x) {
            size_t i = size_t(y) * N + x;
            if (rockGrid[i]) continue;
            int n = 0;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx)
                if (dx || dy) n += rockGrid[size_t(y + dy) * N + (x + dx)];
            if (n == 8) { rockGrid[i] = 1; groundGrid[i] = 1; }
        }
    }
    for (int y = 0; y < width; ++y) for (int x = 0; x < width; ++x) {
        auto variation = unsigned(x * 331 + y * 419 + x * y * 137) % 32;
        Tile tile{};
        tile.light = uint8_t(115 + variation);
        uint16_t body = 0, solid = 0;
        for (int row = 0; row < 3; ++row) for (int col = 0; col < 3; ++col) {
            int zone = (2 - row) * 3 + col + 1;
            size_t gi = size_t(y * 3 + row) * N + (x * 3 + col);
            if (groundGrid[gi]) body |= CircleBit(zone);
            if (rockGrid[gi]) {
                solid |= CircleBit(zone);
                body |= CircleBit(zone);
                groundGrid[gi] = 1;
            }
        }
        if (!body) {
            tile.type = Space;
        } else {
            Material m = InsideAnnex(x + .5f, y + .5f) ? Rock : CellMaterial(x, y);
            if (m == Cave) m = Rock;
            tile.ground = body;
            if (!solid) {
                tile.type = Cave;
            } else {
                tile.type = m;
                tile.circles = solid;
            }
        }
        chunks[Id(x, y)].cells[Index(x, y)] = tile;
    }
    for (int y = 0; y < width; ++y) for (int x = 0; x < width; ++x) RefreshCell(x, y);
    UpdateLightMask();
}

void Terrain::RefreshCell(int x, int y) {
    auto& t = chunks[Id(x, y)].cells[Index(x, y)];
    t.mask = t.Solid() ? Mask(x, y) : 0;
    auto ground = [&](int a, int b) { return Inside(a, b) && Get(a, b).type != Space; };
    t.backdrop = ground(x, y - 1) * Up | ground(x + 1, y) * Right | ground(x, y + 1) * Down | ground(x - 1, y) * Left;
}

void Terrain::Mark(int x, int y) {
    if (!Inside(x, y)) return;
    auto& bits = chunks[Id(x, y)].dirty;
    if (bits.test(Index(x, y))) return;
    bits.set(Index(x, y));
    pending.emplace_back(x, y);
}

void Terrain::Set(int x, int y, Material type) {
    if (!Inside(x, y)) return;
    auto& chunk = chunks[Id(x, y)];
    auto& t = chunk.cells[Index(x, y)];
    bool occupied = t.Solid(), outside = t.type == Space;
    t.type = type;
    t.damage = {};
    t.circles = type >= Rock ? AllCircles : 0;
    t.ground = type == Space ? 0 : AllCircles;
    ++chunk.revision;
    if (t.Solid() == occupied && outside == (type == Space)) return;
    Mark(x, y);
    Mark(x - 1, y); Mark(x + 1, y);
    Mark(x, y - 1); Mark(x, y + 1);
}

int Terrain::Damage(int x, int y, int amount, int zone) {
    if (!Solid(x, y) || amount <= 0 || zone < 1 || zone > 9) return 0;
    auto& chunk = chunks[Id(x, y)];
    auto& tile = chunk.cells[Index(x, y)];
    uint16_t bit = CircleBit(zone);
    if (!(tile.circles & bit)) return 0;
    int health = int(MaxHealth(tile.type)) - tile.damage[zone - 1];
    if (amount < health) {
        tile.damage[zone - 1] += uint8_t(amount);
        return 0;
    }
    if (tile.circles == bit) {
        // Clearing the last circle converts the cell to Cave but must keep the
        // site-granular asteroid body silhouette (ground bits).
        uint16_t ground = tile.ground;
        Set(x, y, Cave);
        Get(x, y).ground = ground;
        return DamageBroke | DamageCleared;
    }
    tile.circles &= uint16_t(~bit);
    tile.damage[zone - 1] = 0;
    ++chunk.revision;
    return DamageBroke;
}

void Terrain::UpdateLightMask() {
    // Lighting runs at the 1/3-cell zone lattice using actual circle occupancy,
    // so thin cracks through partially filled tiles light both sides equally.
    constexpr int N = maskSide;
    size_t total = size_t(N) * N;
    std::vector<uint8_t> present(total, 0);
    for (int ty = 0; ty < width; ++ty) for (int tx = 0; tx < width; ++tx) {
        auto const& tile = chunks[Id(tx, ty)].cells[Index(tx, ty)];
        if (!tile.circles) continue;
        for (int row = 0; row < 3; ++row) for (int col = 0; col < 3; ++col) {
            int zone = (2 - row) * 3 + col + 1;
            if (tile.HasCircle(zone)) present[size_t(ty * 3 + row) * N + (tx * 3 + col)] = 1;
        }
    }
    // Exact Euclidean squared-distance transform (Felzenszwalb 1D envelope
    // passes over rows then columns) on both sides: rock -> nearest empty site,
    // empty -> nearest rock site. Eliminates chamfer octagonal quantization so
    // the cross-zone edge field interpolates into smooth bevel contours.
    constexpr double Inf = 1e18;
    auto edt1d = [](std::vector<double>& f, int n, std::vector<int>& v, std::vector<double>& z) {
        int k = 0;
        v[0] = 0; z[0] = -1e30; z[1] = 1e30;
        for (int q = 1; q < n; ++q) {
            double s;
            while (true) {
                int p = v[k];
                s = ((f[q] + double(q) * q) - (f[p] + double(p) * p)) / (2.0 * (q - p));
                if (s <= z[k]) --k; else break;
            }
            ++k; v[k] = q; z[k] = s; z[k + 1] = 1e30;
        }
        k = 0;
        for (int q = 0; q < n; ++q) {
            while (z[k + 1] < q) ++k;
            int p = v[k]; double d = double(q - p);
            f[q] = d * d + f[p];
        }
    };
    auto edt = [&](bool rockSources) {
        std::vector<double> d(total), col(N);
        std::vector<int> v(N); std::vector<double> z(N + 1);
        for (int y = 0; y < N; ++y) {
            auto row = d.begin() + size_t(y) * N;
            for (int x = 0; x < N; ++x) row[x] = (present[y * N + x] != 0) == rockSources ? 0.0 : Inf;
            // transform row in-place via temp f copy
            std::vector<double> rowv(row, row + N);
            edt1d(rowv, N, v, z);
            std::copy(rowv.begin(), rowv.end(), row);
        }
        for (int x = 0; x < N; ++x) {
            for (int y = 0; y < N; ++y) col[y] = d[size_t(y) * N + x];
            edt1d(col, N, v, z);
            for (int y = 0; y < N; ++y) d[size_t(y) * N + x] = col[y];
        }
        return d;
    };
    auto toEmpty2 = edt(false);
    auto toRock2 = edt(true);
    // Linear falloff measured from the actual rock boundary. One lattice step
    // is 1/3 cell; a site centre sits half a lattice step from the boundary.
    constexpr float falloffCells = 7.f;
    lightMask.assign(total, 255);
    for (size_t i = 0; i < total; ++i) {
        float exposure = 1.f;
        if (present[i]) {
            if (toEmpty2[i] < Inf * 0.5) {
                float depthCells = (float(std::sqrt(toEmpty2[i])) - .5f) / 3.f;
                exposure = 1.f - std::max(0.f, depthCells) / falloffCells;
            }
        } else if (toRock2[i] < Inf * 0.5) {
            float outCells = (float(std::sqrt(toRock2[i])) - .5f) / 3.f;
            exposure = 1.f + std::max(0.f, outCells) / falloffCells;
        }
        lightMask[i] = int16_t(std::lround(exposure * 255.f));
    }
}

int Terrain::Refresh() {
    int changed = int(pending.size());
    for (auto [x, y] : pending) {
        RefreshCell(x, y);
        auto& chunk = chunks[Id(x, y)];
        chunk.dirty.reset(Index(x, y));
        ++chunk.revision;
    }
    pending.clear();
    if (changed) UpdateLightMask();
    return changed;
}

} // namespace terraex
