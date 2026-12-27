#include "view.h"
#include "gems.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

using namespace terraex;
using enum Material;

namespace {

void Check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", name);
        std::exit(1);
    }
}

int Popcount(uint16_t v) { return std::popcount(unsigned(v)); }

int FrameArea(TileAtlas const& atlas, int mask) {
    auto rect = TileAtlas::Rect(mask);
    int area = 0;
    for (int y = 0; y < TileAtlas::tile; ++y) for (int x = 0; x < TileAtlas::tile; ++x)
        area += atlas.rock[size_t(rect.y + y) * TileAtlas::width + rect.x + x].a > 127;
    return area;
}

uint8_t FrameAlpha(TileAtlas const& atlas, int mask, int x, int y) {
    auto rect = TileAtlas::Rect(mask);
    return atlas.rock[size_t(rect.y + y) * TileAtlas::width + rect.x + x].a;
}

void SteppedEdges(TileAtlas const& atlas) {
    constexpr int n = TileAtlas::edgePixels, step = TileAtlas::tile / n;
    auto pixel = [&](int state, int x, int y) {
        auto rect = TileAtlas::Rect(state);
        return atlas.rock[size_t(rect.y + y * step) * TileAtlas::width + rect.x + x * step];
    };
    auto bevel = [&](int state, int x, int y) { return pixel(state, x, y).g; };
    for (int state = 0; state < 512; ++state) {
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            auto p = pixel(state, x, y);
            if (!p.g || p.g == 255) continue;
            int ex = x + (p.b & 15) - 8, ey = y + (p.b >> 4) - 8;
            if (unsigned(ex) < n && unsigned(ey) < n)
                Check(bevel(state, ex, ey) == 1, "each chip originates on the exposed lip");
        }
    }
    for (int x = 0; x < n; ++x) {
        for (int y = 0; y < n; ++y) {
            Check(bevel(0, x, y) == 0 && bevel(511, x, y) == 255, "no bevel on open or interior zones");
            Check(bevel(0b111'111'000, x, y) == bevel(0b110'110'110, y, x), "matching horizontal and vertical teeth");
        }
        // A flat wall recedes by one pixel at the ends of each zone.
        int lip = (x < 2 || x >= n - 2) ? 1 : 0;
        Check((!lip || !bevel(0b111'111'000, x, 0)) && bevel(0b111'111'000, x, lip) == 1 &&
              bevel(0b111'111'000, x, lip + 1) > 1, "shallow notch with a continuous highlighted lip");

        // A 45-degree wall crosses from the occupied zone into the empty
        // zone above it. The lip must advance exactly one row per column.
        auto diagonal = [&](int y) {
            return y < 0 ? bevel(0b110'100'000, x, n + y) : bevel(0b111'110'100, x, y);
        };
        int y = 2 - x;
        Check(!diagonal(y - 1) && diagonal(y) == 1 && diagonal(y + 1) > 1, "unbroken diagonal steps across zones");
        auto p = pixel(0b111'110'100, x, 0);
        if (p.g > 1 && p.g < 255) {
            int ex = x + (p.b & 15) - 8, ey = (p.b >> 4) - 8;
            Check(ex + ey == 2, "diagonal chip stays on the same lip across the zone seam");
        }
    }
}

void Atlas() {
    TileAtlas atlas;
    Check(TileAtlas::tile == 32, "zone frame size");
    Check(atlas.rock.size() == size_t(TileAtlas::width) * TileAtlas::height &&
          atlas.cave.size() == atlas.rock.size(), "atlas storage sizes");
    Check(TileAtlas::Rect(511).x == (31 * TileAtlas::stride + TileAtlas::extrude) &&
          TileAtlas::Rect(511).y == (15 * TileAtlas::stride + TileAtlas::extrude) &&
          TileAtlas::Rect(511).w == TileAtlas::tile && TileAtlas::Rect(511).h == TileAtlas::tile, "frame addressing");
    SteppedEdges(atlas);

    for (int state = 0; state < 512; ++state) {
        auto rect = TileAtlas::Rect(state);
        Check(rect.x >= 1 && rect.y >= 1 && rect.x + TileAtlas::tile + 1 <= TileAtlas::width &&
              rect.y + TileAtlas::tile + 1 <= TileAtlas::height, "zone frame inside atlas with extrusions");
        for (int y = -1; y <= TileAtlas::tile; ++y) for (int x = -1; x <= TileAtlas::tile; ++x) {
            if (x >= 0 && x < TileAtlas::tile && y >= 0 && y < TileAtlas::tile) continue;
            int sx = std::clamp(x, 0, TileAtlas::tile - 1), sy = std::clamp(y, 0, TileAtlas::tile - 1);
            size_t dst = size_t(rect.y + y) * TileAtlas::width + (rect.x + x);
            size_t src = size_t(rect.y + sy) * TileAtlas::width + (rect.x + sx);
            Check(atlas.rock[dst] == atlas.rock[src] && atlas.cave[dst] == atlas.cave[src],
                  "rock and cave extruded borders match the zone frame edge");
        }
    }

    // Zone frame semantics: bit 4 is the own site; other bits are its 8 neighbours.
    std::array<int, 512> area{};
    for (int state = 0; state < 512; ++state) area[state] = FrameArea(atlas, state);
    Check(area[0] == 0, "empty lattice window is a transparent frame");
    {
        auto rect = TileAtlas::Rect(0);
        for (int y = 0; y < TileAtlas::tile; ++y) for (int x = 0; x < TileAtlas::tile; ++x)
            Check(atlas.cave[size_t(rect.y + y) * TileAtlas::width + rect.x + x].a == 0,
                  "empty cave window is a transparent frame");
        rect = TileAtlas::Rect(511);
        int caveArea = 0;
        for (int y = 0; y < TileAtlas::tile; ++y) for (int x = 0; x < TileAtlas::tile; ++x) {
            auto const& c = atlas.cave[size_t(rect.y + y) * TileAtlas::width + rect.x + x];
            caveArea += c.a > 127;
            Check(c.a == 255, "full cave window is opaque");
        }
        Check(caveArea == TileAtlas::tile * TileAtlas::tile, "full cave window fills the sub-square");
    }
    Check(area[511] == TileAtlas::tile * TileAtlas::tile, "all nine lattice sites make an opaque zone frame");
    Check(FrameAlpha(atlas, 511, 0, 0) == 255 && FrameAlpha(atlas, 511, 31, 31) == 255, "opaque corners in the filled window");
    {
        constexpr int onlyCentre = 1 << 4;
        Check(area[onlyCentre] > 720 && area[onlyCentre] < 880, "single centre site fills its inscribed disc");
        Check(FrameAlpha(atlas, onlyCentre, 16, 16) > 200, "single centre site is opaque at the middle");
        Check(FrameAlpha(atlas, onlyCentre, 0, 0) < 64 && FrameAlpha(atlas, onlyCentre, 31, 31) < 64,
              "single centre site leaves the sub-square corners open");
        for (int bit = 0; bit < 9; ++bit) {
            if (bit == 4) continue;
            int state = 1 << bit;
            Check(FrameAlpha(atlas, state, 16, 16) < 64, "neighbour-only lattice window stays open at the centre");
        }
    }
    Check(area[511] > area[0], "empty window has less coverage than a full window");
    for (int state = 0; state < 512; ++state) for (int bit = 0; bit < 9; ++bit) {
        if (state & (1 << bit)) continue;
        Check(area[state | (1 << bit)] >= area[state], "adding a lattice site never removes coverage");
    }
}

void NeighbourZones() {
    TileAtlas atlas;
    Terrain w;
    w.Set(31, 31, Rock);
    w.Set(32, 31, Rock); // crosses the 31/32 chunk boundary
    w.Refresh();
    // Middle-right zone of the left tile and middle-left zone of the right tile.
    uint16_t sL = w.ZoneState(31 * 3 + 2, 31 * 3 + 1);
    uint16_t sR = w.ZoneState(32 * 3 + 0, 31 * 3 + 1);
    Check(sL == 511 && sR == 511, "adjacent full tiles give a filled 3x3 lattice window at the seam");
    // The left column of the same tile cannot see the right neighbour.
    Check(w.ZoneState(31 * 3 + 0, 31 * 3 + 1) == 438, "outer column misses the lattice sites outside the tile");
    Check(LocalZoneState(AllCircles, 2, 1) == 219 && LocalZoneState(AllCircles, 1, 1) == 511,
          "local-only zone state ignores adjacent tiles");
    Check(w.ZoneState(0, 0) == 0, "empty lattice window has state 0");

    // On the shared boundary the neighbour-aware frame shows interior rock, while
    // the local-only frame shows the exposed outline at the same pixel.
    auto pixel = [&](int state, int x, int y) {
        auto rect = TileAtlas::Rect(state);
        return atlas.rock[size_t(rect.y + y) * TileAtlas::width + rect.x + x];
    };
    auto seamNeighbour = pixel(511, 31, 16);
    int edgeAlpha = 0, minDepth = 255;
    for (int y = 14; y <= 18; ++y) for (int x = 24; x <= 31; ++x) {
        auto p = pixel(219, x, y);
        edgeAlpha = std::max(edgeAlpha, int(p.a));
        if (p.a > 200) minDepth = std::min(minDepth, int(p.r));
    }
    Check(edgeAlpha > 200, "local-only flat side stays opaque near the rough sub-square edge");
    Check(seamNeighbour.r == 255, "full interior frame stores the deep sentinel");
    Check(minDepth < 30, "local-only flat side stores shallow exact contour depth near the seam");
    // Left boundary of the right tile is also interior (state 511 covers both sides).
    Check(pixel(511, 0, 16).a == 255 && pixel(511, 31, 16).a == 255, "both sides of the seam are opaque");

    // Removing a circle clears its lattice bit in windows on both sides of the seam.
    w.Damage(32, 31, MaxHealth(Rock), 7); // site (96, 93)
    sL = w.ZoneState(31 * 3 + 2, 31 * 3 + 1);
    sR = w.ZoneState(32 * 3 + 0, 31 * 3 + 1);
    Check(sL == (511 ^ (1 << 2)) && sR == (511 ^ (1 << 1)),
          "removed seam circle clears the matching lattice bit in both windows");

    // A corner lattice site only enters the windows of the touching zone.
    Terrain c;
    c.Set(31, 31, Rock);
    c.Set(32, 32, Rock);
    c.Refresh();
    Check(c.ZoneState(31 * 3 + 2, 31 * 3 + 2) == (27 | (1 << 8)),
          "diagonal tiles share a corner lattice site");
    Check(c.ZoneState(31 * 3 + 1, 31 * 3 + 1) == 511, "corner site stays out of non-touching zone windows");
    // An empty (cave) cell still draws its corner zones when solid circles from
    // two neighbouring tiles bridge across that corner.
    Terrain e;
    e.Set(31, 30, Rock);
    e.Set(30, 31, Rock);
    e.Refresh();
    uint16_t corner = e.ZoneState(31 * 3 + 0, 31 * 3 + 0);
    Check(corner == 78, "empty cell corner window sees the two neighbouring tiles");
    Check(FrameArea(atlas, corner) > 0, "empty cell corner zone carries the bridging outline fragment");
    uint16_t ground = e.GroundZoneState(31 * 3 + 0, 31 * 3 + 0);
    Check(ground == 78, "space cell corner window sees the two neighbouring ground tiles");
    Check(FrameArea(atlas, ground) > 0, "space cell corner zone carries the bottom-layer bridging fragment");
    Terrain allSpace;
    Check(allSpace.GroundZoneState(0, 0) == 0, "all-space ground window is empty");
}

void LightMaskLayer() {
    Terrain w;
    for (int y = 10; y <= 18; ++y) for (int x = 10; x <= 18; ++x) w.Set(x, y, Rock);
    w.Refresh();
    int d0 = w.LightMask(10, 14), d1 = w.LightMask(11, 14), d2 = w.LightMask(12, 14), d4 = w.LightMask(14, 14);
    Check(d0 == 237 && d1 == 200 && d2 == 164 && d4 == 91,
          "tile-centre light mask falls linearly over 7 tiles from the rock boundary");
    Check(w.LightMask(9, 14) == 0 && w.LightMask(19, 14) == 0, "non-solid cells have no rock mask");
    w.Set(14, 14, Cave);
    w.Refresh();
    Check(w.LightMask(14, 14) == 0, "carved cell clears its mask");
    Check(w.LightMask(13, 14) > 0 && w.LightMask(13, 14) > d4, "digging exposes new edge tiles");
    Check(w.LightMask(12, 14) > d2, "existing interior tile brightens when the edge moves closer");
    Terrain g;
    g.Generate();
    int edgeCount = 0, deepCount = 0;
    for (int y = 0; y < Terrain::width; ++y) for (int x = 0; x < Terrain::width; ++x) {
        if (!g.Solid(x, y)) { Check(g.LightMask(x, y) == 0, "non-solid generated cells have no mask"); continue; }
        bool edge = !g.Solid(x - 1, y) || !g.Solid(x + 1, y) || !g.Solid(x, y - 1) || !g.Solid(x, y + 1);
        if (edge) { Check(g.LightMask(x, y) >= 230, "generated edge tiles stay near full exposure"); ++edgeCount; }
        else if (g.LightMask(x, y) < 200) ++deepCount;
    }
    Check(edgeCount > 100 && deepCount > 100, "generated terrain has lit edges and shaded interiors");
    Terrain thick;
    for (int y = 80; y <= 159; ++y) for (int x = 80; x <= 159; ++x) thick.Set(x, y, Rock);
    thick.Refresh();
    Check(thick.LightMask(120, 120) == 0, "thick rock interior reaches zero exposure (pure black)");
    Check(thick.LightMaskSample(80.f, 120.5f) > .995f, "rock boundary samples as full brightness");
    Check(thick.LightMaskSample(79.5f, 120.5f) > .995f,
          "cave-side zone fragments near the wall also sample full brightness");
    Check(std::abs(thick.LightMaskSample(86.f, 120.5f) - 1.f / 7.f) < .02f,
          "light is linear one tile before the dark boundary");
    Check(thick.LightMaskSample(87.f, 120.5f) <= .005f,
          "light is pure black exactly 7 tiles from the rock boundary");
}

void WorldGeneration() {
    Terrain w;
    w.Generate();
    Check(w.Get(128, 128).ground != 0, "main meteorite core belongs to the asteroid body");
    int partialGround = 0, partialCircles = 0, solidCount = 0, spaceCount = 0, cornerSolid = 0;
    uint16_t sampleGround = 0;
    int sx = -1, sy = -1;
    for (int y = 0; y < Terrain::width; ++y) for (int x = 0; x < Terrain::width; ++x) {
        auto& t = w.Get(x, y);
        Check((t.circles & uint16_t(~t.ground)) == 0, "circles are a subset of asteroid ground sites");
        if (t.ground && t.ground != AllCircles) ++partialGround;
        if (t.Solid() && t.circles != AllCircles) ++partialCircles;
        if (t.Solid()) {
            ++solidCount;
            if (x < 30 && y < 30) ++cornerSolid;
        } else if (t.type == Space) ++spaceCount;
        if (!sampleGround && t.ground && t.ground != AllCircles) { sampleGround = t.ground; sx = x; sy = y; }
    }
    Check(partialGround > 100 && partialCircles > 100, "meteorite boundaries are resolved at 9-site granularity");
    Check(solidCount > 4000 && spaceCount > 1000, "map contains the main asteroid and outer space");
    Check(cornerSolid > 15, "separate small meteorites exist away from the main asteroid");
    Check(sampleGround != 0, "a partial ground cell exists");
    for (int zone = 1; zone <= 9; ++zone) {
        int col = (zone - 1) % 3, row = 2 - (zone - 1) / 3;
        Check(w.GroundPresent(sx * 3 + col, sy * 3 + row) == ((sampleGround & CircleBit(zone)) != 0),
              "GroundPresent follows the per-site ground mask");
    }
    // Check the central clearance and every occupied pixel, including outlying facets.
    for (auto& cluster : GemVein::clusters) {
        auto center = xx::XY{Terrain::landing} + cluster.Center();
        w.Contacts(center, .45f, [](int, int, Contact const&) {
            Check(false, "gem alcove is clear around its center");
        });
        for (int y = 0; y < GemVein::height; ++y) {
            for (int x = 0; x < GemVein::width; ++x) {
                if (cluster.rows[y][x] == '.') continue;
                auto p = xx::XY{Terrain::landing} +
                         (xx::XY{cluster.offset} + xx::XY{x, y} + .5f) / float(GemVein::pixelsPerCell);
                Check(w.GroundPresent(int(p.x * 3), int(p.y * 3)), "ore stays inside the asteroid");
                w.Contacts(p, .707107f / GemVein::pixelsPerCell, [](int, int, Contact const&) {
                    Check(false, "rock does not overlap any visible ore pixel");
                });
            }
        }
    }
    // Breaking the last circle of a partial edge tile converts it to Cave but
    // keeps its site-granular ground silhouette.
    bool checked = false;
    for (int y = 0; y < Terrain::width && !checked; ++y) for (int x = 0; x < Terrain::width && !checked; ++x) {
        auto& t = w.Get(x, y);
        if (!t.Solid() || t.circles == AllCircles) continue;
        uint16_t ground = t.ground, circles = t.circles;
        for (int zone = 1; zone <= 9; ++zone)
            if (circles & CircleBit(zone)) w.Damage(x, y, MaxHealth(t.type), zone);
        Check(t.type == Cave && t.circles == 0 && t.ground == ground, "clearing a partial edge tile preserves its ground mask");
        checked = true;
    }
    Check(checked, "found a partial edge tile to clear");
}

void Basics() {
    Terrain w;
    constexpr xx::XYi neighbours[]{{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    w.Set(31, 31, Rock);
    for (int mask = 0; mask < 16; ++mask) {
        for (int i = 0; i < 4; ++i) {
            auto p = neighbours[i] + 31;
            w.Set(p.x, p.y, mask & (1 << i) ? Iron : Cave);
        }
        w.Refresh();
        Check(w.Get(31, 31).mask == mask, "cross-chunk neighbour mask");
        Check(w.Get(31, 31).backdrop == 15, "excavation preserves the cave backdrop");
        Check(w.Get(31, 31).circles == AllCircles, "set solid block has all nine circles");
    }
    w.Set(32, 31, Space);
    w.Refresh();
    Check(w.Get(31, 31).backdrop == (Up | Down | Left), "space removes a backdrop neighbour");

    // Independent circle durability and removal.
    Terrain t;
    t.Set(31, 31, Rock);
    t.Refresh();
    auto& tile = t.Get(31, 31);
    auto revision = t.chunks[Terrain::Id(31, 31)].revision;
    Check(tile.circles == AllCircles && tile.Health(5) == 4 && tile.Health(4) == 4, "fresh rock health");
    Check(t.Damage(31, 31, 3, 5) == 0 && tile.circles == AllCircles && tile.Health(5) == 1 &&
          tile.Health(4) == 4 && tile.damage[4] == 3, "partial hit stays inside its own circle");
    Check(t.chunks[Terrain::Id(31, 31)].revision == revision, "partial hit keeps the chunk revision");
    Check(t.Damage(31, 31, 1, 5) == DamageBroke && tile.Solid() && !tile.HasCircle(5) &&
          tile.circles == (AllCircles ^ CircleBit(5)) && tile.Health(4) == 4 && tile.Health(5) == 0,
          "broken circle disappears independently");
    Check(t.chunks[Terrain::Id(31, 31)].revision > revision, "broken circle invalidates the chunk");
    Check(t.Damage(31, 31, 4, 5) == 0, "an absent circle cannot take more damage");
    int remaining = 8;
    for (int zone = 1; zone <= 9; ++zone) {
        if (zone == 5) continue;
        int result = t.Damage(31, 31, MaxHealth(Rock), zone);
        --remaining;
        if (remaining == 0) {
            Check(result == (DamageBroke | DamageCleared) && !tile.Solid() && tile.type == Cave &&
                  tile.circles == 0, "the last circle clears the cell");
        } else {
            Check(result == DamageBroke && tile.Solid() && !tile.HasCircle(zone) &&
                  Popcount(tile.circles) == remaining, "each remaining circle breaks in turn");
        }
    }
    Check(t.Refresh() == 5, "clearing a cell marks it and its four neighbours");
    for (auto p : neighbours) {
        auto q = p + 31;
        Check(t.Get(q.x, q.y).mask == 0, "neighbour masks refresh after the cell is cleared");
    }

    // Material health, partial damage on different circles, and resets.
    Terrain m;
    m.Set(31, 31, Gold);
    m.Refresh();
    auto& gold = m.Get(31, 31);
    Check(gold.Health(1) == 9 && gold.Health(2) == 9, "gold uses its own durability");
    Check(m.Damage(31, 31, 8, 1) == 0 && gold.Health(1) == 1 && gold.damage[0] == 8 &&
          gold.Health(2) == 9, "damage counters are per circle");
    Check(m.Damage(31, 31, 1, 1) == DamageBroke && !gold.HasCircle(1) && gold.HasCircle(2) &&
          gold.Health(2) == 9, "gold circle breaks at nine damage");
    Check(m.Damage(31, 31, 255, 2) == DamageBroke && !gold.HasCircle(2) && Popcount(gold.circles) == 7,
          "one large hit only removes its own circle");
    m.Set(31, 31, Iron);
    m.Refresh();
    Check(gold.circles == AllCircles && gold.damage[0] == 0 && gold.damage[1] == 0 && gold.Health(1) == 7,
          "Set restores the nine circles and clears damage");
    Check(m.Damage(31, 31, 1, 0) == 0 && m.Damage(31, 31, 1, 10) == 0, "invalid zones are rejected");

    // Shift-brush clears whole cells.
    Terrain d;
    Ship s;
    for (int x = 20; x <= 45; ++x) d.Set(x, 64, Gold);
    d.Refresh();
    int minerals = s.minerals;
    s.Dig(d, {20, 64}, {45, 64}, 0);
    Check(s.minerals == minerals + 26 && s.mined == 26, "continuous single-cell brush counts each cell once");
    for (int x = 20; x <= 45; ++x) Check(d.Get(x, 64).type == Cave && d.Get(x, 64).circles == 0,
                                         "continuous single-cell brush clears every cell");
    Terrain r;
    for (int y = 8; y <= 12; ++y) for (int x = 8; x <= 12; ++x) r.Set(x, y, Rock);
    r.Refresh();
    Ship rs;
    rs.Dig(r, {10, 10}, {10, 10}, 2);
    int expect = 0;
    for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) expect += x * x + y * y <= 4;
    Check(rs.mined == expect && r.Get(10, 10).type == Cave && r.Get(12, 12).type == Rock,
          "round brush clears the disc of cells");
    for (int y = 0; y < Terrain::width; ++y) for (int x = 0; x < Terrain::width; ++x) {
        auto& cell = r.Get(x, y);
        Check(cell.mask == (cell.Solid() ? r.Mask(x, y) : 0), "local neighbour updates match a full scan");
    }
}

void StrikeFeedback() {
    using enum Ship::Feedback;
    Terrain w;
    w.Set(31, 31, Rock);
    w.Refresh();
    auto& tile = w.Get(31, 31);
    auto point = [](int zone) { return xx::XY{31, 31} + ZoneCenter(zone); };
    Check(HitZone(tile, point(1) - xx::XY{31, 31}) == 1 && HitZone(tile, {.5f, .5f}) == 5 &&
          HitZone(tile, {.02f, .02f}) == 0, "hit zone lookup follows the circles");
    for (auto mode : {None, Dust, Shake, Both}) {
        Ship s;
        s.SetFeedback(mode);
        w.Set(31, 31, Rock);
        w.Refresh();
        s.Strike(w, point(1));
        Check(tile.Health(1) == 3 && tile.Health(5) == 4 && tile.circles == AllCircles, "single region strike");
        Check(s.particles.size() == (mode == Dust || mode == Both ? 5u : 0u), "dust mode");
        for (auto& p : s.particles)
            Check(p.kind == Ship::Particle::Dust && DamageZoneAt(p.position - xx::XY{31, 31}) == 1,
                  "dust starts in hit zone");
        Check((s.ShakeOffset({31, 31}) != xx::XY{}) == (mode == Shake || mode == Both), "shake mode");
        for (int i = 0; i < Ship::hitInterval; ++i) s.Tick(w, {});
        Check(s.shakes.empty(), "shake stops on its own");
        for (int i = 0; i < 2; ++i) s.Strike(w, point(1));
        Check(tile.circles == AllCircles && tile.Health(1) == 1 && tile.Solid(), "three strikes keep the circle");
        s.Strike(w, point(1));
        Check(!tile.HasCircle(1) && tile.circles == (AllCircles ^ CircleBit(1)) && tile.Solid() &&
              s.mined == 0 && tile.Health(5) == 4 && s.shakes.size() <= 1,
              "fourth strike breaks only the circle and coalesces shake");
        size_t before = s.particles.size();
        s.Strike(w, point(1));
        Check(tile.circles == (AllCircles ^ CircleBit(1)) && s.particles.size() == before,
              "a removed circle cannot be struck again");
        s.Strike(w, {31.5f, 31.5f});
        Check(tile.Health(5) == 3, "centre of the tile hits circle 5");
        auto afterCentre = s.particles.size();
        Check(afterCentre == before + (mode == Dust || mode == Both ? 5u : 0u), "dust follows the feedback mode");
        s.Strike(w, {31.02f, 31.02f});
        Check(s.particles.size() == afterCentre, "hits outside every circle are ignored");
        s.SetFeedback(None);
        Check(s.shakes.empty() && std::none_of(s.particles.begin(), s.particles.end(),
              [](auto& p) { return p.kind == Ship::Particle::Dust; }), "change mode clears transient effects");
    }
}

void Contacts() {
    Terrain w;
    w.Set(31, 31, Rock);
    w.Refresh();
    auto countContacts = [&](xx::XY center, float radius, uint16_t& zones) {
        int count = 0;
        zones = 0;
        w.Contacts(center, radius, [&](int x, int y, Contact const& hit) {
            if (x == 31 && y == 31) {
                ++count;
                zones |= CircleBit(hit.zone);
            }
        });
        return count;
    };
    uint16_t zones{};
    Check(countContacts({31.5f, 31.5f}, 0.f, zones) == 1 && zones == CircleBit(5), "centre point hits circle 5");
    Contact first;
    w.Contacts({31.5f, 31.5f}, 0.f, [&](int, int, Contact const& hit) { first = hit; });
    Check(std::abs(first.depth - CircleRadius) < 1e-5f && first.normal == (xx::XY{0, -1}), "centre contact normal and depth");
    Check(countContacts({31.01f, 31.01f}, 0.f, zones) == 0, "gap between circles has no contact");
    Check(countContacts({31.5f, 31.5f}, .35f, zones) == 9 && zones == AllCircles, "large query touches all nine circles once");
    w.Damage(31, 31, MaxHealth(Rock), 5);
    Check(countContacts({31.5f, 31.5f}, .35f, zones) == 8 && zones == (AllCircles ^ CircleBit(5)),
          "removed circle has no collision or damage zone");
    w.Damage(31, 31, MaxHealth(Rock), 4);
    w.Damage(31, 31, MaxHealth(Rock), 1);
    Check(countContacts({31.4f, 31.6f}, 0.f, zones) == 0, "empty corner after corner circles are removed");

    // Two adjacent tiles keep independent circle zones across the chunk boundary.
    Terrain n;
    n.Set(31, 31, Rock);
    n.Set(32, 31, Rock);
    n.Refresh();
    int leftCount = 0, rightCount = 0;
    uint16_t leftZones = 0, rightZones = 0;
    n.Contacts({32.f, 31.5f}, .2f, [&](int x, int y, Contact const& hit) {
        if (x == 31 && y == 31) { ++leftCount; leftZones |= CircleBit(hit.zone); }
        if (x == 32 && y == 31) { ++rightCount; rightZones |= CircleBit(hit.zone); }
    });
    Check(leftCount == 1 && leftZones == CircleBit(6) && rightCount == 1 && rightZones == CircleBit(4),
          "adjacent tiles expose separate circles across the chunk seam");
    n.Damage(31, 31, MaxHealth(Rock), 6);
    leftCount = rightCount = 0;
    n.Contacts({32.f, 31.5f}, .2f, [&](int x, int y, Contact const& hit) {
        if (x == 31 && y == 31) ++leftCount;
        if (x == 32 && y == 31) ++rightCount;
    });
    Check(leftCount == 0 && rightCount == 1, "a removed seam circle opens the neighbour contact");
}

void Rotation() {
    auto& original = Ship::Pose{}.Circles();
    for (int i = -Ship::angles; i <= Ship::angles; ++i) {
        float a = i * (6.283185307f / Ship::angles);
        auto& rig = Ship::Pose{{}, a}.Circles();
        xx::XY d{std::cos(a), std::sin(a)};
        Check(Dot(rig.forward, d) > .999999f, "rotation lookup wraps negative angles");
        for (size_t j = 0; j < original.hull.size(); ++j) {
            auto c = original.hull[j];
            auto diff = rig.hull[j].center - (d * c.center.x + xx::XY{-d.y, d.x} * c.center.y);
            Check(Dot(diff, diff) < 1e-10f && rig.hull[j].radius == c.radius && c.radius >= CircleRadius,
                  "rotated ship circle offsets");
        }
        Check(rig.hull.size() == 4 && rig.Cutters().size() == 2 && rig.Cutters().data() == &rig.hull[2],
              "the two drill circles are part of the four physical circles");
        Check(rig.hull[2].radius > std::max(rig.hull[0].radius, rig.hull[1].radius) &&
              rig.hull[2].radius > rig.hull[3].radius, "drill shoulder clears a path wider than the hull");
    }
}

void Drill() {
    Terrain w;
    w.Set(32, 32, Rock);
    w.Refresh();
    Ship s;
    s.pose = {{30.5f, 32.5f}, 0};
    auto& t = w.Get(32, 32);
    for (int i = 0; i < 4 * Ship::hitInterval; ++i) s.Tick(w, {0, 0, true});
    // Resolve first pushes the hull back to tangency; only the deepest cutter circle
    // (zone 4) stays inside the drill reach while the ship is stationary.
    constexpr uint16_t touched = CircleBit(4);
    Check(t.Solid() && t.circles == (AllCircles ^ touched) && s.mined == 0,
          "stationary drill breaks exactly the circles it touches");
    for (int i = 0; i < 3 * Ship::hitInterval; ++i) s.Tick(w, {0, 0, true});
    Check(t.circles == (AllCircles ^ touched) && s.mined == 0, "stationary drill cannot reach receding circles");
    for (int i = 0; i < 900 && t.Solid(); ++i) s.Tick(w, {1});
    Check(t.type == Cave && t.circles == 0 && s.mined > 0, "moving drill clears the tile");
}

void StationaryDrill() {
    Terrain w;
    Ship s;
    w.Generate();
    s.Spawn(w);
    auto start = s.pose.position;
    auto p = Terrain::landing + xx::XYi{4, 12};
    auto& t = w.Get(p.x, p.y);
    uint16_t initial = t.circles;
    Check(t.type == Rock && initial && t.HasCircle(8) && t.Health(5) == 4, "landing slope is solid rock");
    for (int i = 0; i < 4 * Ship::hitInterval; ++i) s.Tick(w, {0, 0, true});
    constexpr uint16_t touched = CircleBit(8);
    Check(t.Solid() && t.circles == (initial & uint16_t(~touched)) && s.pose.position == start && s.mined <= 1,
          "stationary drill breaks the nose circle");
    int minedAfter = s.mined;
    for (int i = 0; i < 3 * Ship::hitInterval; ++i) s.Tick(w, {0, 0, true});
    Check(t.Solid() && t.circles == (initial & uint16_t(~touched)) && s.mined == minedAfter,
          "stationary drill cannot reach the receded circles");
}

void Mining() {
    Terrain w;
    Ship s;
    w.Generate();
    s.Spawn(w);
    // Smooth landing berth: the blocking rock ahead is still solid.
    auto p = Terrain::landing + xx::XYi{4, 12};
    Check(w.Get(p.x, p.y).type == Rock && w.Get(p.x, p.y).HasCircle(8), "landing slope stays solid");
    auto start = s.pose.position;
    for (int i = 0; i < 120; ++i) s.Tick(w, {});
    Check(s.mined == 0 && s.pose.position == start, "idle at landing");
    for (int i = 0; i < 480; ++i) {
        s.Tick(w, {1});
        for (auto circle : s.pose.Circles().hull) {
            w.Contacts(s.pose.position + circle.center, circle.radius,
                       [](int, int, Contact h) { Check(h.depth < .011f, "hull stays clear within the pinch tolerance"); });
        }
    }
    float forward = Dot(s.pose.position - start, s.pose.Forward());
    Check(s.mined >= 1 && s.pose.position.x < start.x - 1.f && forward > 2.f && s.speed > 0, "drill moves through terrain");

    int count = s.minerals;
    for (int x = 20; x <= 45; ++x) w.Set(x, 64, Gold);
    w.Refresh();
    s.Dig(w, {20, 64}, {45, 64}, 0);
    Check(s.minerals == count + 26, "continuous stroke counts each mineral cell once");
    for (int x = 20; x <= 45; ++x) Check(w.Get(x, 64).type == Cave, "continuous single-cell brush");
    for (int y = 0; y < Terrain::width; ++y) for (int x = 0; x < Terrain::width; ++x) {
        auto& t = w.Get(x, y);
        Check(t.mask == (t.Solid() ? w.Mask(x, y) : 0), "local updates match full scan");
    }
}

void StraightDrilling() {
    // Start outside a solid slab. Vary the entry angle and the alignment with
    // the 1/3-cell lattice, including a diagonal across a chunk boundary.
    struct Run { float heading, y; };
    constexpr Run runs[]{{0, 32.5f}, {0, 32.f}, {.37f, 31.9f}, {-.785398f, 35.125f}};
    for (auto [heading, y] : runs) {
        Terrain w;
        for (int row = 20; row < 45; ++row)
            for (int x = 32; x < 44; ++x) w.Set(x, row, Rock);
        w.Refresh();
        Ship s;
        s.pose = {{30.f, y}, heading};
        auto start = s.pose.position, dir = s.pose.Forward();
        xx::XY side{-dir.y, dir.x};
        float progress{};
        int lastMove{};
        for (int i = 1; i <= 10 * SimulationClock::hz && progress < 6.f; ++i) {
            s.Tick(w, {1});
            auto delta = s.pose.position - start;
            progress = Dot(delta, dir);
            Check(std::abs(Dot(delta, side)) < .001f, "cutters stay on heading across a slanted wall");
            if (Dot(s.pose.position - s.previous.position, dir) > .0001f) lastMove = i;
            Check(i - lastMove <= MaxHealth(Rock) * Ship::hitInterval, "hull never jams behind the drill");
            for (auto c : s.pose.Circles().hull)
                w.Contacts(s.pose.position + c.center, c.radius, [](int, int, Contact h) {
                    Check(h.depth < .011f, "straight drilling keeps all circles outside the rock");
                });
        }
        Check(progress >= 6.f && s.mined > 0, "straight drilling makes sustained progress through solid rock");
    }
}

void Exhaust() {
    Terrain w;
    Ship s;
    s.pose = {{20.f, 32.5f}, 0};
    for (int i = 0; i < 80; ++i) s.Tick(w, {.5f});
    Check(std::abs(s.exhaust - .5f) < .01f, "half speed produces an intermediate plume");
    for (int i = 0; i < 80; ++i) s.Tick(w, {1});
    Check(s.exhaust > .99f && s.exhaust <= 1.f, "full speed produces the largest plume");
    for (int i = 0; i < 30; ++i) s.Tick(w, {});
    Check(s.exhaust > .2f && s.exhaust < .7f, "coasting shrinks the plume gradually");
    for (int i = 0; i < 90; ++i) s.Tick(w, {});
    Check(s.exhaust < .001f, "stopping returns to idle");

    w.Set(32, 32, Crystal);
    w.Refresh();
    s.pose = {{30.32f, 32.5f}, 0};
    for (int i = 0; i < 60; ++i) s.Tick(w, {1});
    Check(s.speed == Ship::maxForwardSpeed && s.exhaust < .01f,
          "a blocked drill cannot produce a full-speed plume");
}

void Steering() {
    Terrain w;
    Ship s;
    s.pose = {{34, 32.5f}, 0};
    for (int y = 28; y <= 36; ++y) w.Set(31, y, Iron);
    w.Refresh();
    for (int i = 0; i < 120; ++i) s.Tick(w, {-1});
    Check(s.pose.position.x > 33.0f && s.pose.position.x < 33.3f && w.Get(31, 32).Health(5) == MaxHealth(Iron),
          "tail stops at wall without mining");
    for (int i = 0; i < 120; ++i) s.Tick(w, {1});
    auto start = s.pose.position;
    Check(start.x > 36 && s.mined == 0, "forward travel away from wall");
    for (int i = 0; i < 55; ++i) s.Tick(w, {0, 1});
    Check(s.pose.Forward().y > .99f && !s.speed, "turn clockwise and coast to a stop");
    auto stop = s.pose.position;
    for (int i = 0; i < 55; ++i) s.Tick(w, {0, -1});
    Check(s.pose.Forward().x > .99f && s.pose.position == stop, "turn in place");
}

void FixedStep() {
    for (int fps : {20, 60, 144, 240}) {
        SimulationClock clock;
        int ticks{};
        for (int i = 0; i < fps; ++i) ticks += clock.Advance(1. / fps);
        Check(ticks == 120 && clock.Advance(5) == 30, "fixed tick and bounded catch-up");
    }
}


} // namespace

int main() {
    Atlas();
    NeighbourZones();
    LightMaskLayer();
    WorldGeneration();
    Basics();
    StrikeFeedback();
    Contacts();
    Rotation();
    Drill();
    StationaryDrill();
    StraightDrilling();
    Mining();
    Steering();
    Exhaust();
    FixedStep();
    std::puts("terraex: atlas, circles, damage, contacts, feedback, rotation, drilling, brush, chunks, steering, exhaust and clock passed");
}
