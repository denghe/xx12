#include "view.h"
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

void Atlas() {
    TileAtlas atlas;
    Check(atlas.rock.size() == size_t(TileAtlas::width) * TileAtlas::height &&
          atlas.ore.size() == atlas.rock.size() &&
          atlas.cave.size() == size_t(TileAtlas::caveWidth) * TileAtlas::caveHeight, "atlas storage sizes");
    Check(TileAtlas::Rect(511).x == (31 * TileAtlas::stride + TileAtlas::extrude) &&
          TileAtlas::Rect(511).y == (15 * TileAtlas::stride + TileAtlas::extrude) &&
          TileAtlas::Rect(511).w == TileAtlas::tile && TileAtlas::Rect(511).h == TileAtlas::tile, "frame addressing");

    for (int mask = 0; mask < 512; ++mask) {
        auto rect = TileAtlas::Rect(mask);
        Check(rect.x >= 1 && rect.y >= 1 && rect.x + TileAtlas::tile + 1 <= TileAtlas::width &&
              rect.y + TileAtlas::tile + 1 <= TileAtlas::height, "frame inside atlas with extrusions");
        for (int y = -1; y <= TileAtlas::tile; ++y) for (int x = -1; x <= TileAtlas::tile; ++x) {
            if (x >= 0 && x < TileAtlas::tile && y >= 0 && y < TileAtlas::tile) continue;
            int sx = std::clamp(x, 0, TileAtlas::tile - 1), sy = std::clamp(y, 0, TileAtlas::tile - 1);
            size_t dst = size_t(rect.y + y) * TileAtlas::width + (rect.x + x);
            size_t src = size_t(rect.y + sy) * TileAtlas::width + (rect.x + sx);
            Check(atlas.rock[dst] == atlas.rock[src] && atlas.ore[dst] == atlas.ore[src],
                  "rock and ore extruded borders match the frame edge");
        }
        int area = 0;
        for (int y = 0; y < TileAtlas::tile; ++y) for (int x = 0; x < TileAtlas::tile; ++x)
            area += atlas.rock[size_t(rect.y + y) * TileAtlas::width + rect.x + x].a > 127;
        if (mask == 0) Check(area == 0, "empty combination is a transparent frame");
    }
    for (int mask = 0; mask < 16; ++mask) {
        auto rect = TileAtlas::CaveRect(mask);
        Check(rect.x >= 1 && rect.y >= 1 && rect.x + TileAtlas::tile + 1 <= TileAtlas::caveWidth &&
              rect.y + TileAtlas::tile + 1 <= TileAtlas::caveHeight, "cave frame inside atlas");
        for (int y = -1; y <= TileAtlas::tile; ++y) for (int x = -1; x <= TileAtlas::tile; ++x) {
            if (x >= 0 && x < TileAtlas::tile && y >= 0 && y < TileAtlas::tile) continue;
            int sx = std::clamp(x, 0, TileAtlas::tile - 1), sy = std::clamp(y, 0, TileAtlas::tile - 1);
            size_t dst = size_t(rect.y + y) * TileAtlas::caveWidth + (rect.x + x);
            size_t src = size_t(rect.y + sy) * TileAtlas::caveWidth + (rect.x + sx);
            Check(atlas.cave[dst] == atlas.cave[src], "cave extruded borders match the frame edge");
        }
    }

    // Every present circle's centre is solid, in every combination.
    for (int mask = 0; mask < 512; ++mask) for (int zone = 1; zone <= 9; ++zone) {
        if (!(mask & (1 << (zone - 1)))) continue;
        auto c = ZoneCenter(zone);
        int x = std::clamp(int(c.x * TileAtlas::tile), 0, TileAtlas::tile - 1);
        int y = std::clamp(int(c.y * TileAtlas::tile), 0, TileAtlas::tile - 1);
        Check(FrameAlpha(atlas, mask, x, y) > 200, "present circle centre is opaque");
    }
    auto centerPixel = [&](int zone) {
        auto c = ZoneCenter(zone);
        return std::pair{std::clamp(int(c.x * TileAtlas::tile), 0, TileAtlas::tile - 1),
                         std::clamp(int(c.y * TileAtlas::tile), 0, TileAtlas::tile - 1)};
    };
    for (int zone : {8, 6, 5, 3, 2, 1}) {
        auto [x, y] = centerPixel(zone);
        Check(FrameAlpha(atlas, 511, x, y) > 200, "full frame opaque at all circle centres");
    }
    {
        auto [x9, y9] = centerPixel(9);
        Check(FrameAlpha(atlas, 255, x9, y9) < 64, "255 leaves the missing 9 corner open");
        auto [x7, y7] = centerPixel(7);
        auto [x4, y4] = centerPixel(4);
        Check(FrameAlpha(atlas, 439, x7, y7) < 64 && FrameAlpha(atlas, 439, x4, y4) < 64,
              "439 leaves the missing 7 and 4 circles open");
        auto [x5, y5] = centerPixel(5);
        Check(FrameAlpha(atlas, 439, x5, y5) > 200, "439 keeps the centre circle");
    }
    // Area 511 > 255 > 439 and adding a circle never shrinks the frame.
    std::array<int, 512> area{};
    for (int mask = 0; mask < 512; ++mask) area[mask] = FrameArea(atlas, mask);
    Check(area[0] == 0 && area[511] > area[255] && area[255] > area[439] &&
          area[511] > TileAtlas::tile * TileAtlas::tile * 9 / 10, "combination areas follow the circles");
    for (int mask = 0; mask < 512; ++mask) for (int zone = 1; zone <= 9; ++zone) {
        if (mask & (1 << (zone - 1))) continue;
        Check(area[mask | (1 << (zone - 1))] >= area[mask], "adding a circle never removes coverage");
    }
    for (int mask = 0; mask < 512; ++mask) {
        auto rect = TileAtlas::Rect(mask);
        int orePixels = 0;
        for (int y = 0; y < TileAtlas::tile; ++y) for (int x = 0; x < TileAtlas::tile; ++x) {
            auto ore = atlas.ore[size_t(rect.y + y) * TileAtlas::width + rect.x + x];
            auto rock = atlas.rock[size_t(rect.y + y) * TileAtlas::width + rect.x + x];
            if (ore.a) {
                ++orePixels;
                Check(rock.a > 127, "ore flecks stay inside the rock coverage");
            }
        }
        Check(orePixels * 2 <= area[mask], "ore layer is sparse");
    }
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

    // Material health, partial damage on different circles, resets and bedrock.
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
    m.Set(31, 31, Bedrock);
    m.Refresh();
    for (int zone = 1; zone <= 9; ++zone)
        Check(m.Damage(31, 31, 255, zone) == 0 && gold.circles == AllCircles && gold.Health(zone) == 255,
              "bedrock cannot be damaged");
    Check(m.Damage(31, 31, 1, 0) == 0 && m.Damage(31, 31, 1, 10) == 0, "invalid zones are rejected");

    // Shift-brush clears whole cells; bedrock and empty cells are untouched.
    Terrain d;
    Ship s;
    for (int x = 20; x <= 45; ++x) d.Set(x, 64, Gold);
    d.Refresh();
    int minerals = s.minerals;
    s.Dig(d, {20, 64}, {45, 64}, 0);
    Check(s.minerals == minerals + 26 && s.mined == 26, "continuous single-cell brush counts each cell once");
    for (int x = 20; x <= 45; ++x) Check(d.Get(x, 64).type == Cave && d.Get(x, 64).circles == 0,
                                         "continuous single-cell brush clears every cell");
    Terrain b;
    b.Set(5, 5, Bedrock);
    b.Refresh();
    Ship bs;
    bs.Dig(b, {5, 5}, {5, 5}, 2);
    Check(b.Get(5, 5).type == Bedrock && b.Get(5, 5).circles == AllCircles && bs.mined == 0,
          "brush cannot remove bedrock");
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
        Check(rig.hull[2].radius == .46f && rig.hull[3].radius == .30f,
              "drill circles match the visible drill head");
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
    Check(t.type == Rock && t.circles == AllCircles && t.Health(5) == 4, "landing contact is a full rock cell");
    for (int i = 0; i < 4 * Ship::hitInterval; ++i) s.Tick(w, {0, 0, true});
    constexpr uint16_t touched = CircleBit(8);
    Check(s.mined == 0 && t.Solid() && t.circles == (AllCircles ^ touched) && s.pose.position == start,
          "stationary drill breaks the nose circle");
    for (int i = 0; i < 3 * Ship::hitInterval; ++i) s.Tick(w, {0, 0, true});
    Check(t.Solid() && t.circles == (AllCircles ^ touched) && s.mined == 0,
          "stationary drill cannot reach the receded circles");
    w.Set(p.x, p.y, Bedrock);
    w.Refresh();
    for (int i = 0; i < 60; ++i) s.Tick(w, {0, 0, true});
    Check(t.type == Bedrock && t.Health(5) == 255 && s.mined == 0, "drill cannot break bedrock");
}

void Mining() {
    Terrain w;
    Ship s;
    w.Generate();
    s.Spawn(w);
    auto p = Terrain::landing + xx::XYi{13, 5};
    constexpr int ledge[]{6, 14, 14, 14, 12};
    for (int i = 0; i < 5; ++i) Check(w.Get(p.x + i, p.y).mask == ledge[i], "three-cell ledge");
    Check(w.Get(p.x - 1, p.y + 1).mask == 6 && w.Get(p.x + 5, p.y + 1).mask == 12, "two-step slopes");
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
    Basics();
    StrikeFeedback();
    Contacts();
    Rotation();
    Drill();
    StationaryDrill();
    Mining();
    Steering();
    FixedStep();
    std::puts("terraex: atlas, circles, damage, contacts, feedback, rotation, drilling, brush, chunks, steering and clock passed");
}
