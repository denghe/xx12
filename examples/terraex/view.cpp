#include "view.h"

namespace terraex {
using namespace xx::literals;
namespace {
using xx::RGBA8;
using xx::XY;

xx::Texture Image(RGBA8* pixels, int w, int h) {
    auto texture = xx::LoadTexture(pixels, w, h, xx::TextureFormat::RGBA8);
    texture.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Repeat);
    return texture;
}

// A small palette keeps the silhouette readable while the auger turns.
constexpr RGBA8 Ink(char code) {
    switch (code) {
    case '#': return 0x101321_rgb;
    case '-': return 0x293444_rgb;
    case '+': return 0x485869_rgb;
    case 's': return 0x8696a7_rgb;
    case 'w': return 0xd1dfe0_rgb;
    case 'W': return 0xfffdf2_rgb;
    case 'g': return 0xffbc42_rgb;
    case 'o': return 0xcd551a_rgb;
    case 'r': return 0xff3633_rgb;
    case 'b': return 0x117caa_rgb;
    case 'c': return 0x5bdeff_rgb;
    case 'a': return 0xbafff2_rgb;
    default: return {};
    }
}

xx::Texture Miner() {
    // Facing right. The nozzle, centre of the canopy and tip share the hull axis.
    constexpr std::string_view rows[]{
        "....######..........", "...#ggggww##........",
        "...#ooss++ww####....", "....##---+sgggg##...",
        "..####gg######o-w#..", ".#+ss#ow#baaaW#-w#g#",
        ".#c-w#ww#caaaac#W#g#", "#ac-s#Ww#caaaac#W#g#",
        "#ac-s#ww#bccccb#w#o#", ".#b-s#sw#bbbbb#-s#o#",
        ".#+--#os######o-s#o#", "..####go---sooo+#...",
        "....##---+ss####....", "...#oo+s++##........",
        "...#gggoss#.........", "....######.........."
    };
    std::array<RGBA8, 28 * 16 * 4> data{};
    for (int frame = 0; frame < 4; ++frame) for (int y = 0; y < 16; ++y) {
        auto line = data.data() + (frame * 16 + y) * 28;
        for (int x = 0; x < 20; ++x) line[x] = Ink(rows[y][x]);
        for (int x = 20; x < 28; ++x) {
            int radius = (28 - x) / 2;
            int dy = std::min(y, 15 - y);
            if (dy < 7 - radius) continue;
            constexpr char blade[]{'W', 'w', 's', '+'};
            line[x] = Ink(dy == 7 - radius && x < 26 ? '-' : blade[(x + y + frame) % 4]);
        }
    }
    return Image(data.data(), 28, 64);
}

xx::Texture Drone() {
    constexpr std::string_view rows[]{
        "....####....", "..##+ss+##..", ".#--++++--#.", "#r#-####-#r#",
        "#o#-#rW#-#o#", ".#--#rr#--#.", "..#+----+#..", "..#-####-#..",
        "..#r#..#r#..", "...#....#..."
    };
    std::array<RGBA8, 120> data{};
    for (int y = 0; y < 10; ++y) for (int x = 0; x < 12; ++x) data[y * 12 + x] = Ink(rows[y][x]);
    return Image(data.data(), 12, 10);
}

void Solid(View::Batch& batch, XY center, XY size, RGBA8 color, float angle = 0) {
    batch.emplace_back().Fill({0, 0, 1, 1}, center, size, angle, color);
}

void Submit(xx::Shader_Quad& q, xx::Texture* texture, View::Batch const& batch) {
    if (!batch.empty()) std::copy(batch.begin(), batch.end(), q.Alloc(texture, int(batch.size())));
}

// Warm open space behind the much darker excavated rock. Stable in world space.
xx::Texture Starfield() {
    constexpr int w = 512;
    std::vector<RGBA8> pixels(w * w);
    uint32_t seed = 75413;
    auto random = [&] { seed = seed * 1664525u + 1013904223u; return seed >> 16; };
    constexpr float k = 6.2831853f / w;
    for (int y = 0; y < w; ++y) for (int x = 0; x < w; ++x) {
        float cloud = std::sin((x + y) * k * 2 + std::cos(k * y * 3)) * .22f + .5f
                    + std::sin(k * (x - 2 * y)) * .16f + std::cos(k * (x + 4 * y)) * .08f;
        pixels[y * w + x] = {uint8_t(58 + 75 * cloud), uint8_t(24 + 34 * cloud), uint8_t(43 - 18 * cloud), 255};
    }
    for (int i = 0; i < 1900; ++i) {
        int x = random() % w, y = random() % w;
        auto dot = [&](int a, int b) -> RGBA8& { return pixels[((y + b) & 511) * w + ((x + a) & 511)]; };
        if (i < 115) {
            dot(0, 0) = i % 3 ? 0x95ceff_rgb : 0xffd39b_rgb;
            dot(0, -1) = dot(0, 1) = dot(-1, 0) = dot(1, 0) = 0x92596a_rgb;
        } else dot(0, 0) = i % 4 ? 0x80414e_rgb : 0x9a6282_rgb;
    }
    return Image(pixels.data(), w, w);
}

} // namespace

void View::Init() {
    TileAtlas atlas;
    rock = Image(atlas.rock.data(), TileAtlas::width, TileAtlas::height);
    ore = Image(atlas.ore.data(), TileAtlas::width, TileAtlas::height);
    sky = Starfield();
    cave = Image(atlas.cave.data(), TileAtlas::caveWidth, TileAtlas::caveHeight);
    craft = Miner();
    drone = Drone();
}

void View::PrepareTerrain(Terrain const& world, Ship const& ship, xx::Camera const& camera, XY light,
                          bool grid, bool raw, Overlay overlay) {
    using enum Material;
    constexpr int W = Terrain::width, S = Terrain::side;
    auto window = xx::GameBase::instance->windowSize;
    TileGrid tiles(camera);
    auto from = tiles.ToLogicPos({}), to = tiles.ToLogicPos(window);
    float scale = tiles.scale;
    skyOffset = camera.ToLogicPos({}) * .007f;
    TerrainFrame next{from, window, light, scale, ship.drilling, grid, raw, overlay};
    if (overlay == Overlay::Nearby) next.hovered = tiles.CellAt(xx::GameBase::instance->mousePos);
    bool changed = next != frame;
    int x0 = std::clamp(int(std::floor(from.x)), 0, W), y0 = std::clamp(int(std::floor(from.y)), 0, W);
    int x1 = std::clamp(int(std::ceil(to.x)), 0, W), y1 = std::clamp(int(std::ceil(to.y)), 0, W);
    if (changed) {
        frame = next;
        skyScale = window / sky.size;
        visible.clear();
        lines.clear();
        for (int cy = y0 / S; cy * S < y1; ++cy) for (int cx = x0 / S; cx * S < x1; ++cx)
            visible.push_back(cy * Terrain::cols + cx);
    }
    if (changed && grid) {
        for (int x = x0; x <= x1; ++x) Solid(lines, {tiles.ToScreenPos({x, 0}).x, window.y * .5f},
            {x % S ? 1 : 2, window.y}, x % S ? 0x73b6d036_rgba : 0xffb154aa_rgba);
        for (int y = y0; y <= y1; ++y) Solid(lines, {window.x * .5f, tiles.ToScreenPos({0, y}).y},
            {window.x, y % S ? 1 : 2}, y % S ? 0x73b6d036_rgba : 0xffb154aa_rgba);
    }
    // At rest, an edit only rebuilds visible chunks touched by the change or its neighbours.
    for (int id : visible) {
        auto& chunk = world.chunks[id];
        auto& cache = chunks[id];
        bool shaking = std::any_of(ship.shakes.begin(), ship.shakes.end(), [id](auto& s) {
            return Terrain::Id(s.cell.x, s.cell.y) == id;
        });
        if (!changed && !cache.shaking && !shaking && cache.revision == chunk.revision) continue;
        cache.shaking = shaking;
        cache.revision = chunk.revision;
        cache.background.clear();
        cache.surfaces.clear(); cache.minerals.clear();
        cache.rings.clear();
        int cx = id % Terrain::cols, cy = id / Terrain::cols;
        int right = std::min((cx + 1) * S, x1), bottom = std::min((cy + 1) * S, y1);
        for (int y = std::max(cy * S, y0); y < bottom; ++y) for (int x = std::max(cx * S, x0); x < right; ++x) {
            auto& t = chunk.cells[Terrain::Index(x, y)];
            if (t.type == Space) continue;
            XY p{x + .5f, y + .5f};
            auto pos = tiles.ToScreenPos(p);
            float turn = (t.light % 4) * 1.57079633f;
            if (!t.Solid() || t.circles != AllCircles || shaking) {
                auto rect = TileAtlas::CaveRect(raw ? 15 : t.backdrop);
                cache.background.emplace_back().Fill(rect, pos, scale / TileAtlas::tile, t.backdrop == 15 ? turn : 0);
            }
            if (!t.Solid()) continue;
            auto d = p - light;
            if (overlay == Overlay::All || (overlay == Overlay::Nearby &&
                (Dot(d, d) <= 3.5f * 3.5f || frame.hovered == xx::XYi{x, y}))) {
                auto origin = tiles.ToScreenPos({x, y});
                float ringRadius = CircleRadius * scale;
                for (int zone = 1; zone <= 9; ++zone) {
                    if (!t.HasCircle(zone)) continue;
                    auto color = xx::Premultiply(t.damage[zone - 1] ? 0xff9b67_rgb : 0x60edcb_rgb,
                                                 overlay == Overlay::Nearby ? .85f : .6f);
                    cache.rings.push_back({origin + ZoneCenter(zone) * scale, ringRadius,
                                           std::max(0.f, 1 - 1.3f / ringRadius), color});
                }
            }
            if (shaking) pos += (ship.ShakeOffset({x, y}) * scale + .5f).Floor();
            auto rect = TileAtlas::Rect(raw ? int(AllCircles) : int(t.circles));
            float power = (ship.drilling ? 1.4f : .94f) / (1 + .13f * Dot(d, d));
            float ambient = float(t.light) + (t.mask == 15 ? -12.f : 28.f);
            auto channel = [ambient, power](float energy) { return uint8_t(std::min(255.f, ambient + power * energy)); };
            RGBA8 tint{channel(145), channel(109), channel(81), 255};
            if (t.type == Bedrock) tint = 0x704e80_rgb;
            float angle = raw ? turn : 0;
            cache.surfaces.emplace_back().Fill(rect, pos, scale / TileAtlas::tile, angle, tint);
            if (t.type == Crystal || t.type == Iron || t.type == Gold) {
                RGBA8 color = t.type == Crystal ? 0x47d4ed_rgb : t.type == Iron ? 0xcd805e_rgb : 0xffbe4b_rgb;
                cache.minerals.emplace_back().Fill(rect, pos, scale / TileAtlas::tile, angle, color);
            }
        }
    }
}

void View::PrepareShip(Ship const& ship, Ship::Pose pose, xx::Camera const& camera) {
    using P = Ship::Particle;
    auto dir = pose.Forward();
    auto center = camera.ToScreenPos(pose.position);
    float s = camera.scale;
    hullRings.clear();
    if (frame.overlay != Overlay::Off) {
        auto ring = [&](Circle const& c, RGBA8 color) {
            float r = c.radius * s;
            hullRings.push_back({center + c.center * s, r, 1 - 2.2f / r, color});
        };
        auto& rig = pose.Circles();
        for (auto& c : std::span{rig.hull}.first<2>()) ring(c, 0x67dbff_rgb);
        for (auto& c : rig.Cutters()) ring(c, 0xffbd44_rgb);
    }
    float phase = ship.ticks * .025f;
    int frame = ship.ticks / (ship.drilling ? 2 : 9) % 4;
    miner.Fill({0, uint16_t(frame * 16), 28, 16}, center + dir * (.14f * s), s * .096f, pose.heading);
    auto tip = center + dir * (1.45f * s), nozzle = center - dir * (1.22f * s);
    lights.push_back({tip, s * (ship.drilling ? 1.65f : .66f), {255, 102, 31, 125}, 1.4f});
    lights.push_back({nozzle, s * 1.35f, {38, 142, 255, 148}, 1.6f});
    float jet = s * ((ship.thrusting ? 1.08f : .32f) + .055f * std::sin(phase * 5));
    auto flame = [&](float from, float to, float width, RGBA8 color) {
        Solid(motes, nozzle - dir * (jet * (from + to) * .5f), {jet * (to - from), s * width}, color, pose.heading);
    };
    flame(0, .48f, .36f, 0x269fff_rgb);
    flame(.48f, .8f, .25f, 0x46bfff_rgb);
    flame(.8f, 1, .13f, 0x6de7ff_rgb);
    flame(0, .42f, .23f, 0xeeffff_rgb);
    flame(.42f, .73f, .12f, 0xadfaff_rgb);
    for (auto& p : ship.particles) {
        auto pos = camera.ToScreenPos(p.position);
        float fade = std::min(1.f, p.life * .085f);
        float size = s * p.size * fade;
        auto color = p.kind == P::Debris ? (p.size > .14f ? 0x676976_rgb : 0xa79a8e_rgb) :
                     p.kind == P::Dust ? (p.size > .14f ? 0xad9785_rgb : 0xead3b5_rgb) : 0xacfbff_rgb;
        if (p.kind == P::Dust) fade *= .56f;
        if (p.kind == P::Exhaust) lights.push_back({pos, size * 4.5f, {28, 151, 255, 120}, 1.8f});
        Solid(motes, pos, {size * 1.35f, size}, xx::Premultiply(color, fade), p.rotation);
    }
}

void View::Prepare(Terrain const& world, Ship const& ship, Ship::Pose pose, xx::Camera const& camera,
                   bool grid, bool raw, Overlay overlay) {
    lights.clear(); motes.clear(); drones.clear();
    PrepareTerrain(world, ship, camera, pose.position + pose.Forward(), grid, raw, overlay);
    // Survey drones hover along the sheltered spur of the landing tunnel.
    constexpr XY route[]{{13, 9.82}, {14.2, 11.1}, {15.9, 12.6}};
    for (int i = 0; i < 3; ++i) {
        float phase = ship.ticks * .019f + i * 2;
        auto p = camera.ToScreenPos(XY{Terrain::landing} + route[i].AddY(.085f * std::sin(phase)));
        drones.emplace_back().Fill(drone.Rect(), p, camera.scale * .107f, .17f * std::cos(phase));
        lights.push_back({p, .48f * camera.scale, {255, 25, 26, 100}, 1.3f + .3f * std::sin(phase)});
    }
    PrepareShip(ship, pose, camera);
}

void View::Draw() {
    auto& game = *xx::GameBase::instance;
    auto& q = game.Quad();
    auto white = game.whiteTex.tex.pointer;
    q.DrawEx(&sky, sky.Rect(), {}, 0, skyScale, 1, skyOffset);
    for (int id : visible) {
        auto& cache = chunks[id];
        Submit(q, &cave, cache.background);
        Submit(q, &rock, cache.surfaces);
        Submit(q, &ore, cache.minerals);
    }
    Submit(q, white, lines);
    Submit(q, &drone, drones);
    for (auto& light : lights) q.DrawGlow(light.pos, light.radius, light.color, 2, 0, light.intensity);
    Submit(q, white, motes);
    *q.Alloc(&craft, 1) = miner;
    if (frame.overlay != Overlay::Off) {
        for (int id : visible)
            for (auto& r : chunks[id].rings) q.DrawRing(r.pos, r.radius, r.inner, r.color);
        for (auto& r : hullRings) q.DrawRing(r.pos, r.radius, r.inner, r.color);
    }
}

} // namespace terraex
