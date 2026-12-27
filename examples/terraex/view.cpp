#include "view.h"
#include <bit>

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

xx::Texture GemCluster() {
    // Three clusters of 2-3 conjoined faceted ore gems (dark blue stones with
    // glowing red cores), laid out horizontally as 3 frames of 16x12 pixels.
    constexpr int W = 16, H = 12, Frames = 3;
    constexpr std::string_view rows[Frames][H]{
        {
            ".....######.....", "...##bbbbbb##...", "..#bbccccccbb#..", ".#bbccddddccbb#.",
            ".#bbcddddddcbb#.", ".#bbcddRRddccb#.", ".#bccdRWRRdccb#.", ".#bbcdRRRRdcbb#.",
            "..#bbcdRRdcbb#..", "...#bbccccbb#...", "....##bbbb##....", "......####......"
        },
        {
            "...###...###....", "..#bbb###bbb#...", ".#bbccbbbccbb#..", ".#bbcdbbcddccb#.",
            ".#bbcdRddRdcb#..", ".#bccdWddRdcb#..", ".#bbcdRRdRccb#..", "..#bbcdddccbb#..",
            "...#bbccccbb#...", "....##bbbb##....", "......####......", "................"
        },
        {
            "....#######.....", "...#bbbbbbb##...", "..#bbcccccccbb#.", ".#bbccddddccbb#.",
            ".#bbcddRRddccb#.", ".#bccdRWRRdccb#.", ".#bbcdRRRRdcbb#.", "..#bbcdRRdcbb#..",
            "...#bbddddbb#...", "....##bbbb##....", "......####......", "................"
        }
    };
    auto gemInk = [](char c) -> RGBA8 {
        switch (c) {
        case '#': return 0x080f17_rgb;
        case 'b': return 0x1b3042_rgb;
        case 'c': return 0x31556b_rgb;
        case 'd': return 0x122333_rgb;
        case 'R': return 0xd93443_rgb;
        case 'W': return 0xffb5ad_rgb;
        default: return {};
        }
    };
    std::array<RGBA8, W * H * Frames> data{};
    for (int f = 0; f < Frames; ++f) for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x)
        data[y * (W * Frames) + f * W + x] = gemInk(rows[f][y][x]);
    return Image(data.data(), W * Frames, H);
}

void Solid(View::Batch& batch, XY center, XY size, RGBA8 color, float angle = 0) {
    batch.emplace_back().Fill({0, 0, 1, 1}, center, size, angle, color);
}

uint32_t Hash32(uint32_t x) {
    x += 0x9e3779b9u;
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    return x ^ (x >> 16);
}

void Submit(xx::Shader_Quad& q, xx::Texture* texture, View::Batch const& batch) {
    if (!batch.empty()) std::copy(batch.begin(), batch.end(), q.Alloc(texture, int(batch.size())));
}

void SubmitMasked(xx::Shader_Quad& q, xx::Texture* texture, View::Batch const& batch,
                  std::vector<xx::Shader_QuadExtra> const& extras) {
    for (size_t i = 0; i < batch.size(); ++i)
        *q.Alloc(texture, 1, xx::QuadMode::Masked, xx::QuadAnchorMode::Center, &extras[i]) = batch[i];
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
        pixels[y * w + x] = {uint8_t(34 + 52 * cloud), uint8_t(15 + 22 * cloud), uint8_t(28 - 12 * cloud), 255};
    }
    for (int i = 0; i < 1900; ++i) {
        int x = random() % w, y = random() % w;
        auto dot = [&](int a, int b) -> RGBA8& { return pixels[((y + b) & 511) * w + ((x + a) & 511)]; };
        if (i < 115) {
            dot(0, 0) = i % 3 ? 0x79a8d8_rgb : 0xd9b07e_rgb;
            dot(0, -1) = dot(0, 1) = dot(-1, 0) = dot(1, 0) = 0x6b3d49_rgb;
        } else dot(0, 0) = i % 4 ? 0x5c2c37_rgb : 0x724358_rgb;
    }
    return Image(pixels.data(), w, w);
}

} // namespace

void View::Init() {
    TileAtlas atlas;
    rock = Image(atlas.rock.data(), TileAtlas::width, TileAtlas::height);
    sky = Starfield();
    cave = Image(atlas.cave.data(), TileAtlas::width, TileAtlas::height);
    craft = Miner();
    gem = GemCluster();
    rockLookup = atlas.rockLookup;
    caveLookup = atlas.caveLookup;
    constexpr int OS = Terrain::width * 3;
    overviewPixels.assign(OS * OS, xx::RGBA8{});
    overview = Image(overviewPixels.data(), OS, OS);
    overview.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
}

// 768 x 768 overview (3 pixels per cell = 9-site granularity) for zoomed-out LOD.
void View::EnsureOverview(Terrain const& world, bool raw) {
    constexpr int OS = Terrain::width * 3;
    constexpr int GW = OS + 2;
    uint64_t sig = raw ? 0x9e3779b97f4a7c15ull : 0ull;
    for (auto const& c : world.chunks)
        sig = (sig ^ (c.revision + 0x9e3779b97f4a7c15ull)) * 1099511628211ull;
    if (sig == overviewSignature) return;
    overviewSignature = sig;
    static std::vector<uint8_t> ground, rock;
    ground.assign(size_t(GW) * GW, 0);
    rock.assign(size_t(GW) * GW, 0);
    for (int ty = 0; ty < Terrain::width; ++ty) for (int tx = 0; tx < Terrain::width; ++tx) {
        auto const& t = world.Get(tx, ty);
        if (!t.ground && !t.circles) continue;
        for (int zone = 1; zone <= 9; ++zone) {
            int col = (zone - 1) % 3, row = 2 - (zone - 1) / 3;
            size_t idx = size_t(ty * 3 + row + 1) * GW + (tx * 3 + col + 1);
            if (t.HasGround(zone)) ground[idx] = 1;
            if (t.HasCircle(zone)) rock[idx] = 1;
        }
    }
    for (int sy = 0; sy < OS; ++sy) for (int sx = 0; sx < OS; ++sx) {
        uint16_t gs = 0, rs = 0;
        int bit = 0;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx, ++bit) {
            size_t gi = size_t(sy + 1 + dy) * GW + (sx + 1 + dx);
            if (ground[gi]) gs |= uint16_t(1u << bit);
            if (rock[gi]) rs |= uint16_t(1u << bit);
        }
        if (raw) {
            auto const& t = world.Get(sx / 3, sy / 3);
            rs = t.Solid() ? LocalZoneState(t.circles, sx % 3, sy % 3) : uint16_t(0);
        }
        double dr = 0, dg = 0, db = 0, da = 0;
        auto over = [&](xx::RGBA8 s) {
            if (!s.a) return;
            double sa = s.a / 255.0;
            double oa = sa + da * (1 - sa);
            if (oa <= 0) return;
            dr = (s.r * sa + dr * da * (1 - sa)) / oa;
            dg = (s.g * sa + dg * da * (1 - sa)) / oa;
            db = (s.b * sa + db * da * (1 - sa)) / oa;
            da = oa;
        };
        over(caveLookup[gs]);
        if (rockLookup[rs].a) {
            // Apply the same ambient edge-mask tint as the detailed zone pass so
            // crossing the zoom threshold does not jump in brightness.
            auto rockPixel = rockLookup[rs];
            float exposure = world.LightMaskSite(sx, sy);
            rockPixel.r = uint8_t(rockPixel.r * (exposure * 132.f) / 255.f + .5f);
            rockPixel.g = uint8_t(rockPixel.g * (exposure * 122.f) / 255.f + .5f);
            rockPixel.b = uint8_t(rockPixel.b * (exposure * 110.f) / 255.f + .5f);
            over(rockPixel);
        }
        overviewPixels[sy * OS + sx] = da > 0
            ? xx::RGBA8{uint8_t(dr + .5), uint8_t(dg + .5), uint8_t(db + .5), uint8_t(da * 255.0 + .5)}
            : xx::RGBA8{};
    }
    overview.texture.Upload(overviewPixels.data(), OS * 4, 0);
}

void View::PrepareTerrain(Terrain const& world, Ship const& ship, xx::Camera const& camera, XY light,
                          bool grid, bool raw, Overlay overlay) {
    using enum Material;
    constexpr int W = Terrain::width, S = Terrain::side;
    auto window = xx::GameBase::instance->windowSize;
    TileGrid tiles(camera);
    gridOrigin = tiles.origin;
    gridScale = tiles.scale;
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
    // Far zoom: render the 768x768 9-site overview texture instead of hundreds
    // of thousands of zone quads. Detailed chunks rebuild automatically when
    // zooming back in because the cached frame no longer matches.
    if (scale < 32.f) {
        lodMode = true;
        EnsureOverview(world, raw);
        return;
    }
    lodMode = false;
    if (changed && grid) {
        // Per-tile rectangle borders: cyan every tile, amber every 8 tiles,
        // bright orange on 32-tile chunk borders so cell counts are easy to read.
        auto borderColor = [S](int v) {
            if (v % S == 0) return 0xff9f4ee6_rgba;
            if (v % 8 == 0) return 0xffc05ad0_rgba;
            return 0x86e3ff96_rgba;
        };
        auto borderWidth = [S](int v) { return v % S == 0 || v % 8 == 0 ? 2.f : 1.f; };
        for (int x = x0; x <= x1; ++x) Solid(lines, {tiles.ToScreenPos({x, 0}).x, window.y * .5f},
            {borderWidth(x), window.y}, borderColor(x));
        for (int y = y0; y <= y1; ++y) Solid(lines, {window.x * .5f, tiles.ToScreenPos({0, y}).y},
            {window.x, borderWidth(y)}, borderColor(y));
    }
    // At rest, an edit only rebuilds visible chunks touched by the change or its neighbours.
    for (int id : visible) {
        auto& chunk = world.chunks[id];
        auto& cache = chunks[id];
        bool shaking = std::any_of(ship.shakes.begin(), ship.shakes.end(), [id](auto& s) {
            return Terrain::Id(s.cell.x, s.cell.y) == id;
        });
        int cx = id % Terrain::cols, cy = id / Terrain::cols;
        // A zone frame also depends on lattice sites in the 8 neighbouring cells,
        // so a revision change in any neighbouring chunk invalidates this cache.
        uint64_t signature = 1469598103934665603ull;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int nx = cx + dx, ny = cy + dy;
            uint64_t rev = (unsigned(nx) < Terrain::cols && unsigned(ny) < Terrain::cols)
                         ? world.chunks[ny * Terrain::cols + nx].revision : 0;
            signature ^= rev + 0x9e3779b97f4a7c15ull + (signature << 6) + (signature >> 2);
        }
        if (!changed && !cache.shaking && !shaking && cache.signature == signature) continue;
        cache.shaking = shaking;
        cache.signature = signature;
        cache.background.clear();
        cache.surfaces.clear(); cache.surfaceExtras.clear(); cache.minerals.clear();
        cache.rings.clear();
        int right = std::min((cx + 1) * S, x1), bottom = std::min((cy + 1) * S, y1);
        for (int y = std::max(cy * S, y0); y < bottom; ++y) for (int x = std::max(cx * S, x0); x < right; ++x) {
            auto& t = chunk.cells[Terrain::Index(x, y)];
            XY p{x + .5f, y + .5f};
            bool solid = t.Solid();
            float tileExposure = world.LightMask(x, y) / 255.f; // per-tile light mask
            auto origin = tiles.ToScreenPos({x, y});
            auto d = p - light;
            auto shift = shaking ? (ship.ShakeOffset({x, y}) * scale + .5f).Floor() : XY{};
            float subQuad = scale / 3.f;
            float texelScale = subQuad / TileAtlas::tile;

            // Bottom cave layer: also 512 zone frames, driven by the ground
            // lattice (tile type != Space). Drawn for every cell including Space:
            // an empty cell's corner zones can hold capsule/fillet fragments from
            // neighbouring ground sites, which completes the outer silhouette.
            for (int row = 0; row < 3; ++row) for (int col = 0; col < 3; ++col) {
                uint16_t gs = world.GroundZoneState(x * 3 + col, y * 3 + row);
                if (!gs) continue;
                int sx = x * 3 + col, sy = y * 3 + row;
                int variant = int(Hash32(uint32_t(sx) * 0x9e3779b1u ^ uint32_t(sy) * 0x85ebca77u) % TileAtlas::variants);
                auto rect = TileAtlas::Rect(gs, variant);
                XY center = origin + XY{(col + .5f) * subQuad, (row + .5f) * subQuad};
                cache.background.emplace_back().Fill(rect, center, texelScale, 0);
            }

            if (solid && (overlay == Overlay::All || (overlay == Overlay::Nearby &&
                (Dot(d, d) <= 3.5f * 3.5f || frame.hovered == xx::XYi{x, y})))) {
                float ringRadius = CircleRadius * scale;
                for (int zone = 1; zone <= 9; ++zone) {
                    if (!t.HasCircle(zone)) continue;
                    auto color = xx::Premultiply(t.damage[zone - 1] ? 0xff9b67_rgb : 0x60edcb_rgb,
                                                 overlay == Overlay::Nearby ? .85f : .6f);
                    cache.rings.push_back({origin + ZoneCenter(zone) * scale, ringRadius,
                                           std::max(0.f, 1 - 1.3f / ringRadius), color});
                }
            }

            // Rock layer: 9 zone sub-quads per cell, including Cave and Space cells.
            // Normal mode reads the full 3x3 circle-lattice window; raw mode only
            // looks at the own tile's circles. Fragments in empty cells complete
            // concave outline corners against cave or space.
            uint16_t zoneStates[9];
            for (int row = 0; row < 3; ++row) for (int col = 0; col < 3; ++col) {
                zoneStates[row * 3 + col] = raw
                    ? (solid ? LocalZoneState(t.circles, col, row) : uint16_t(0))
                    : world.ZoneState(x * 3 + col, y * 3 + row);
            }
            bool mineral = solid && (t.type == Crystal || t.type == Iron || t.type == Gold);
            RGBA8 mineralColor{};
            if (mineral) mineralColor = t.type == Crystal ? 0x47d4ed_rgb : t.type == Iron ? 0xcd805e_rgb : 0xffbe4b_rgb;
            for (int row = 0; row < 3; ++row) for (int col = 0; col < 3; ++col) {
                uint16_t state = zoneStates[row * 3 + col];
                if (!state) continue;
                int sx = x * 3 + col, sy = y * 3 + row;
                int variant = int(Hash32(uint32_t(sx) * 0x9e3779b1u ^ uint32_t(sy) * 0x85ebca77u) % TileAtlas::variants);
                auto rect = TileAtlas::Rect(state, variant);
                XY center = origin + shift + XY{(col + .5f) * subQuad, (row + .5f) * subQuad};
                // Tile light mask provides edge exposure that fades inward; local
                // warm ship lamp adds on top so near-ship interiors still pick up
                // light. Smooth additive glows in PrepareShip fill the pool.
                XY zoneLogic{x + (col + .5f) / 3.f, y + (row + .5f) / 3.f};
                float exposure = world.LightMaskSample(zoneLogic.x, zoneLogic.y);
                auto dz = zoneLogic - light;
                float power = (ship.drilling ? 1.35f : .86f) / (1 + .24f * Dot(dz, dz));
                auto channel = [exposure, power](float edge, float warm) {
                    return uint8_t(std::min(255.f, exposure * edge + power * warm));
                };
                RGBA8 tint{channel(132, 196), channel(122, 162), channel(110, 120), 255};
                cache.surfaces.emplace_back().Fill(rect, center, texelScale, 0, tint);
                xx::Shader_QuadExtra extra{};
                // World pixel origin, zone width and atlas texels per rock pixel.
                extra.param[0] = std::bit_cast<uint32_t>(float(sx * TileAtlas::edgePixels));
                extra.param[1] = std::bit_cast<uint32_t>(float(sy * TileAtlas::edgePixels));
                extra.param[2] = std::bit_cast<uint32_t>(float(TileAtlas::edgePixels));
                extra.param[3] = std::bit_cast<uint32_t>(float(TileAtlas::tile / TileAtlas::edgePixels));
                cache.surfaceExtras.push_back(extra);
            }
            // Mineral flecks are emitted as tiny world-anchored quads instead of
            // atlas pixels, so they never repeat with the zone frame pattern.
            if (mineral) {
                float fleckLight = std::clamp(tileExposure * .85f +
                    (ship.drilling ? 1.35f : .86f) / (1 + .24f * Dot(d, d)) * .65f, .22f, 1.f);
                float fleckSize = std::max(1.5f, scale * .028f);
                uint32_t typeSalt = t.type == Crystal ? 0x111u : t.type == Iron ? 0x222u : 0x333u;
                for (int zone = 1; zone <= 9; ++zone) {
                    if (!t.HasCircle(zone)) continue;
                    auto zc = ZoneCenter(zone);
                    for (int k = 0; k < 2; ++k) {
                        uint32_t h = Hash32(uint32_t(x) * 0x9e3779b1u ^ uint32_t(y) * 0x85ebca77u ^
                                            uint32_t(zone) * 0xc2b2ae3du ^ uint32_t(k) * 0x27d4eb2fu ^ typeSalt);
                        if ((h & 0xffu) > 70u) continue; // sparse natural scatter: ~27% per token
                        uint32_t h2 = Hash32(h);
                        float angle = float(h2 & 0xffffu) * (6.2831853f / 65536.f);
                        float radius = .08f + .26f * std::sqrt(float((h2 >> 16) & 0xffffu) / 65535.f);
                        auto logic = XY{x, y} + zc +
                                     XY{std::cos(angle), std::sin(angle)} * (radius / 3.f);
                        auto screen = tiles.ToScreenPos(logic) + shift;
                        float fade = (.55f + .45f * float((h2 >> 8) & 3u) / 3.f) * fleckLight;
                        float sz = fleckSize * (.75f + .5f * float(h2 & 0xffu) / 255.f);
                        Solid(cache.minerals, screen, {sz, sz}, xx::Premultiply(mineralColor, fade), 0.f);
                    }
                }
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
    auto nozzle = center - dir * (1.22f * s);
    // Broad warm lamp pool: lights the tunnel walls smoothly around the ship.
    auto lamp = center + dir * (.55f * s);
    lights.push_back({lamp, s * 7.5f, {255, 190, 125, 58}, 1.0f});
    lights.push_back({nozzle, s * 1.35f, {38, 142, 255, 150}, 1.6f});
    // Wide candle-flame plume behind the nozzle: layered tapered tongues plus
    // soft blue/white glow, followed by a dense fan of exhaust sparks.
    float L = s * (ship.thrusting ? 1.75f : .46f) * (1.f + .035f * std::sin(phase * 5));
    float W = s * (ship.thrusting ? 1.05f : .36f);
    auto tongue = [&](float lenF, float widF, RGBA8 color) {
        float tl = L * lenF, tw = W * widF;
        constexpr float ts[5]{.10f, .28f, .47f, .66f, .83f};
        constexpr float ws[5]{.70f, 1.00f, .86f, .56f, .22f};
        constexpr float ls[5]{.32f, .36f, .34f, .32f, .24f};
        for (int i = 0; i < 5; ++i)
            Solid(motes, nozzle - dir * (tl * ts[i]), {tl * ls[i], tw * ws[i]}, color, pose.heading);
    };
    if (ship.thrusting) {
        tongue(1.0f, 1.0f, 0x2b8ef0_rgb);
        tongue(.84f, .76f, 0x4fc4ff_rgb);
        tongue(.64f, .56f, 0xa8f0ff_rgb);
        tongue(.46f, .38f, 0xffffff_rgb);
        lights.push_back({nozzle - dir * (L * .18f), s * 1.22f, {38, 125, 255, 115}, 1.35f});
        lights.push_back({nozzle - dir * (L * .14f), s * .86f, {90, 200, 255, 140}, 1.5f});
        lights.push_back({nozzle - dir * (L * .10f), s * .56f, {235, 250, 255, 200}, 1.2f});
    } else {
        tongue(.95f, .85f, 0x2b97f0_rgb);
        tongue(.52f, .44f, 0xb9f4ff_rgb);
    }
    for (auto& p : ship.particles) {
        auto pos = camera.ToScreenPos(p.position);
        float fade = std::min(1.f, p.life * (p.kind == P::Exhaust ? .06f : .085f));
        float size = s * p.size * fade;
        RGBA8 color;
        if (p.kind == P::Debris) color = p.size > .14f ? 0x676976_rgb : 0xa79a8e_rgb;
        else if (p.kind == P::Dust) color = p.size > .14f ? 0xad9785_rgb : 0xead3b5_rgb;
        else {
            int bucket = int(p.rotation * 1.9f) % 5;
            color = p.size > .085f ? (bucket == 0 ? 0xbef6ff_rgb : 0xf2ffff_rgb) :
                    bucket == 0 ? 0x49adff_rgb : bucket == 1 ? 0x7fdcff_rgb : 0xd0f8ff_rgb;
        }
        if (p.kind == P::Dust) fade *= .62f;
        if (p.kind == P::Exhaust && p.size > .07f)
            lights.push_back({pos, size * 3.6f, {60, 175, 255, 90}, 1.6f});
        Solid(motes, pos, {size * 1.15f, size * 1.15f}, xx::Premultiply(color, fade), p.rotation);
    }
}

void View::Prepare(Terrain const& world, Ship const& ship, Ship::Pose pose, xx::Camera const& camera,
                   bool grid, bool raw, Overlay overlay) {
    lights.clear(); motes.clear(); gems.clear();
    PrepareTerrain(world, ship, camera, pose.position + pose.Forward() * .75f, grid, raw, overlay);
    // Static 2-3 gem ore clusters embedded along the sheltered spur.
    constexpr XY route[]{{13, 9.82}, {14.2, 11.1}, {15.9, 12.6}};
    for (int i = 0; i < 3; ++i) {
        auto p = camera.ToScreenPos(XY{Terrain::landing} + route[i]);
        float s = camera.scale * .078f;
        xx::UVRect frame{uint16_t(i * 16), 0, 16, 12};
        gems.emplace_back().Fill(frame, p, s, (i - 1) * .12f);
        lights.push_back({p + XY{-1.6f, 0.6f} * s, .30f * camera.scale, {255, 40, 34, 100}, 1.1f});
        lights.push_back({p + XY{1.8f, 1.6f} * s, .30f * camera.scale, {255, 46, 36, 95}, 1.05f});
        lights.push_back({p, 1.5f * camera.scale, {255, 36, 28, 26}, .85f});
    }
    // Distant atmosphere beacons: an ember glow in the upper chamber and a cool
    // lamp near the corridor bend, like the colored pools in the reference shot.
    {
        auto ember = camera.ToScreenPos(XY{Terrain::landing} + XY{18.5f, 4.2f});
        lights.push_back({ember, 4.6f * camera.scale, {255, 110, 40, 52}, 1.0f});
        auto cool = camera.ToScreenPos(XY{Terrain::landing} + XY{10.6f, 6.9f});
        lights.push_back({cool, 3.0f * camera.scale, {64, 150, 255, 34}, .85f});
    }
    PrepareShip(ship, pose, camera);
}

void View::Draw() {
    auto& game = *xx::GameBase::instance;
    auto& q = game.Quad();
    auto white = game.whiteTex.tex.pointer;
    q.DrawEx(&sky, sky.Rect(), {}, 0, skyScale, 1, skyOffset);
    if (lodMode) {
        XY center = gridOrigin + XY{Terrain::width * .5f * gridScale, Terrain::width * .5f * gridScale};
        XY texel{gridScale / 3.f, gridScale / 3.f};
        q.DrawEx(&overview, overview.Rect(), center, .5f, texel, 1.f, {}, 0.f, 1.f);
    } else {
        for (int id : visible) {
            auto& cache = chunks[id];
            Submit(q, &cave, cache.background);
            SubmitMasked(q, &rock, cache.surfaces, cache.surfaceExtras);
            Submit(q, white, cache.minerals);
        }
    }
    Submit(q, &gem, gems);
    for (auto& light : lights) q.DrawGlow(light.pos, light.radius, light.color, 2, 0, light.intensity);
    if (!lodMode) Submit(q, white, lines); // grid overlay stays readable above glows
    Submit(q, white, motes);
    *q.Alloc(&craft, 1) = miner;
    if (frame.overlay != Overlay::Off) {
        if (!lodMode)
            for (int id : visible)
                for (auto& r : chunks[id].rings) q.DrawRing(r.pos, r.radius, r.inner, r.color);
        for (auto& r : hullRings) q.DrawRing(r.pos, r.radius, r.inner, r.color);
    }
}

} // namespace terraex
