#include "view.h"
#include "rock_detail_vs.h"
#include "rock_detail_ps.h"
#include "tile_shard_vs.h"
#include "tile_shard_ps.h"
#include "starfield_vs.h"
#include "starfield_ps.h"
#include <algorithm>
#include <cmath>

namespace terraex2 {
using namespace xx::literals;
namespace {

using xx::RGBA8;

// HDR-only VFX overdrive. In HDR mode the scene target is RGBA16F, so emissive RGB above 1.0
// survives into the scRGB compositor (203-nit paper white -> ~1000-nit highlights on Deck OLED).
// SDR keeps gain 1.0 and its original RGBA8-clamped colors.
constexpr float kHdrEmissiveGain = 2.0f; // sparks, embers, shards, molten debris, exhaust particles, impact stars
constexpr float kHdrGlowGain = 2.2f;     // additive radial glows (engine/drill/impact/hot-tile/ember halos)
constexpr float kHdrMoteGain = 1.8f;     // opaque engine plume tongues / exhaust motes
constexpr float kHdrRingGain = 2.0f;     // expanding shatter shockwave rings

// Starlit cosmic asteroid basalt palette (premultiplied alpha; 0 = fully transparent starry sky).
constexpr RGBA8 kTransparent{0, 0, 0, 0};
constexpr RGBA8 kPitchBlack{0, 0, 0, 255};
constexpr RGBA8 kUnlitRock = 0x3f526e_rgb; // Uniform ambient basalt when lighting is disabled

inline uint8_t ClampU8(float v) {
    return uint8_t(std::clamp(int(std::lround(v)), 0, 255));
}

inline uint32_t NextRand(uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return s;
}

inline void AddPixelPma(RGBA8& dst, float r, float g, float b, float a) {
    float nr = std::min(255.f, float(dst.r) + r * a);
    float ng = std::min(255.f, float(dst.g) + g * a);
    float nb = std::min(255.f, float(dst.b) + b * a);
    float na = std::min(255.f, float(dst.a) + 255.f * a);
    dst = {ClampU8(nr), ClampU8(ng), ClampU8(nb), ClampU8(na)};
}

struct SkyStarInstance {
    float x, y;     // texel center coordinate in the 1024x1024 tile
    float kind;     // 0 = far micro-star, 1 = near medium, 2 = near hero
    float param;    // near medium: intensity; near hero: arm length; far: unused
    float r, g, b;  // normalized star color
    float a;
};
static_assert(sizeof(SkyStarInstance) == 32);

xx::Texture LoadSkyTexture(std::vector<RGBA8>& px) {
    constexpr int W = 1024;
    auto tex = xx::LoadTexture(px.data(), W, W, xx::TextureFormat::RGBA8);
    tex.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Repeat);
    return tex;
}

// Seamless 1024x1024 deep-space cosmic nebula (stars are generated as a separate mesh layer).
std::vector<RGBA8> MakeNebulaPixels() {
    constexpr int W = 1024;
    constexpr float k = 6.283185307f / float(W);
    std::vector<RGBA8> px(size_t(W) * W);

    // Tileable 2D value noise for natural billowing nebula clouds (no sine-band repetition).
    auto tileNoise = [&](int x, int y, int period, uint32_t seed) -> float {
        float fx = float(x) * float(period) / float(W);
        float fy = float(y) * float(period) / float(W);
        int ix = int(fx), iy = int(fy);
        float tx = fx - float(ix), ty = fy - float(iy);
        float ux = tx * tx * (3.f - 2.f * tx);
        float uy = ty * ty * (3.f - 2.f * ty);
        auto h = [&](int gx, int gy) -> float {
            uint32_t ux0 = uint32_t((gx % period + period) % period);
            uint32_t uy0 = uint32_t((gy % period + period) % period);
            uint32_t v = ux0 * 374761393u ^ uy0 * 668265263u ^ seed;
            v = (v ^ (v >> 13)) * 1274126177u;
            v ^= v >> 16;
            return float(v & 0xFFFFu) * (1.f / 65535.f);
        };
        float a = h(ix, iy), b = h(ix + 1, iy);
        float c = h(ix, iy + 1), d = h(ix + 1, iy + 1);
        float ab = a + (b - a) * ux;
        float cd = c + (d - c) * ux;
        return ab + (cd - ab) * uy;
    };

    for (int y = 0; y < W; ++y) {
        float ay = float(y) * k;
        for (int x = 0; x < W; ++x) {
            float ax = float(x) * k;
            // Broad Milky Way diagonal haze + multi-octave tileable fBm nebula.
            float mw = 0.5f + 0.5f * std::sin(ax + ay + 0.7f * std::sin(ax - ay));
            float f1 = tileNoise(x, y, 4, 0x1111u) * 0.52f + tileNoise(x, y, 8, 0x2222u) * 0.28f +
                       tileNoise(x, y, 16, 0x3333u) * 0.14f + tileNoise(x, y, 32, 0x4444u) * 0.06f;
            float f2 = tileNoise(x, y, 3, 0x5555u) * 0.50f + tileNoise(x, y, 6, 0x6666u) * 0.30f +
                       tileNoise(x, y, 12, 0x7777u) * 0.20f;

            float nebBlue = std::pow(std::clamp(f1 * (0.65f + 0.55f * mw), 0.f, 1.f), 2.4f);
            float nebViolet = std::pow(std::clamp(f2 * (1.1f - f1 * 0.5f), 0.f, 1.f), 2.8f);
            float nebTeal = std::pow(std::clamp(f1 * f2 * 1.45f, 0.f, 1.f), 3.0f);

            float r = 3.f + 10.f * nebBlue + 30.f * nebViolet + 6.f * nebTeal;
            float g = 5.f + 20.f * nebBlue + 12.f * nebViolet + 28.f * nebTeal;
            float b = 13.f + 50.f * nebBlue + 48.f * nebViolet + 44.f * nebTeal;
            px[size_t(y) * W + x] = {ClampU8(r), ClampU8(g), ClampU8(b), 255};
        }
    }
    return px;
}

// Legacy far texture: nebula pixels + 4800 baked micro-stars, also collecting the star mesh list.
void AddFarStars(std::vector<RGBA8>& px, std::vector<SkyStarInstance>& out) {
    constexpr int W = 1024;
    uint32_t seed = 0x57A8F1E1u;
    constexpr RGBA8 kMicroColors[5]{
        0x84b0e6_rgb, 0xb2cef2_rgb, 0xdce6f7_rgb, 0xe8d0a0_rgb, 0xb8a4dc_rgb
    };
    out.reserve(out.size() + 4800);
    for (int i = 0; i < 4800; ++i) {
        int x = int((NextRand(seed) >> 16) & (W - 1));
        int y = int((NextRand(seed) >> 16) & (W - 1));
        float br = 0.22f + 0.62f * float((NextRand(seed) >> 16) & 255u) / 255.f;
        br *= br;
        RGBA8 sc = kMicroColors[i % 5];
        auto& dst = px[size_t(y) * W + x];
        dst.r = ClampU8(float(dst.r) + float(sc.r) * br);
        dst.g = ClampU8(float(dst.g) + float(sc.g) * br);
        dst.b = ClampU8(float(dst.b) + float(sc.b) * br);
        float cr = float(sc.r) * (1.f / 255.f);
        float cg = float(sc.g) * (1.f / 255.f);
        float cb = float(sc.b) * (1.f / 255.f);
        out.push_back({float(x) + 0.5f, float(y) + 0.5f, 0.0f, 0.0f, cr * br, cg * br, cb * br, 0.0f});
    }
}

// Seamless 1024x1024 foreground bright stars + diffraction flares (premultiplied RGBA8 over transparent),
// also collecting the near star mesh list.
xx::Texture CreateStarfieldNear(std::vector<SkyStarInstance>& out) {
    constexpr int W = 1024;
    std::vector<RGBA8> px(size_t(W) * W, kTransparent);
    auto at = [&](int x, int y) -> RGBA8& {
        return px[size_t(y & (W - 1)) * W + size_t(x & (W - 1))];
    };

    uint32_t seed = 0xC051C99u;
    constexpr RGBA8 kStarPalette[6]{
        0x9ecaff_rgb, // O/B blue-white
        0xd8ebff_rgb, // A icy white
        0xf5f9ff_rgb, // F pure white
        0xffe7b8_rgb, // G warm gold
        0xffc196_rgb, // K soft amber
        0xc2b2ff_rgb  // lavender giant
    };

    out.reserve(out.size() + 520 + 42);

    // Medium crisp stars.
    for (int i = 0; i < 520; ++i) {
        int x = int((NextRand(seed) >> 16) & (W - 1));
        int y = int((NextRand(seed) >> 16) & (W - 1));
        RGBA8 sc = kStarPalette[i % 6];
        float intensity = 0.45f + 0.50f * float((NextRand(seed) >> 16) & 255u) / 255.f;
        out.push_back({float(x) + 0.5f, float(y) + 0.5f, 1.0f, intensity,
                       float(sc.r) * (1.f / 255.f), float(sc.g) * (1.f / 255.f), float(sc.b) * (1.f / 255.f), 0.0f});
        AddPixelPma(at(x, y), float(sc.r), float(sc.g), float(sc.b), intensity);
        float h = intensity * 0.26f;
        AddPixelPma(at(x - 1, y), float(sc.r), float(sc.g), float(sc.b), h);
        AddPixelPma(at(x + 1, y), float(sc.r), float(sc.g), float(sc.b), h);
        AddPixelPma(at(x, y - 1), float(sc.r), float(sc.g), float(sc.b), h);
        AddPixelPma(at(x, y + 1), float(sc.r), float(sc.g), float(sc.b), h);
    }

    // Hero radiant stars with soft halo + 4-point diffraction cross spikes.
    for (int i = 0; i < 42; ++i) {
        int x = int((NextRand(seed) >> 16) & (W - 1));
        int y = int((NextRand(seed) >> 16) & (W - 1));
        RGBA8 sc = kStarPalette[i % 6];
        int arm = 3 + int((NextRand(seed) >> 20) & 3u); // 3..6 px spike
        out.push_back({float(x) + 0.5f, float(y) + 0.5f, 2.0f, float(arm),
                       float(sc.r) * (1.f / 255.f), float(sc.g) * (1.f / 255.f), float(sc.b) * (1.f / 255.f), 0.0f});

        AddPixelPma(at(x, y), 255.f, 255.f, 255.f, 1.0f);
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                if (dx == 0 && dy == 0) continue;
                float dist = std::sqrt(float(dx * dx + dy * dy));
                float glow = std::max(0.f, 1.f - dist / 2.6f);
                glow = glow * glow * 0.42f;
                AddPixelPma(at(x + dx, y + dy), float(sc.r), float(sc.g), float(sc.b), glow);
            }
        }
        for (int s = 1; s <= arm; ++s) {
            float falloff = std::pow(1.f - float(s) / float(arm + 1), 1.8f) * 0.65f;
            AddPixelPma(at(x - s, y), float(sc.r), float(sc.g), float(sc.b), falloff);
            AddPixelPma(at(x + s, y), float(sc.r), float(sc.g), float(sc.b), falloff);
            AddPixelPma(at(x, y - s), float(sc.r), float(sc.g), float(sc.b), falloff);
            AddPixelPma(at(x, y + s), float(sc.r), float(sc.g), float(sc.b), falloff);
        }
    }

    return LoadSkyTexture(px);
}

inline uint64_t ChunkRowWord(Terrain::Chunk const* c, int row, int half) {
    if (!c || c->kind == Terrain::Kind::Empty) return 0ULL;
    if (c->kind == Terrain::Kind::Full) return ~0ULL;
    return (*c->bits)[size_t(row) * 2 + half];
}

inline void UnpackBits(uint8_t* dst, uint64_t bits, int count, uint8_t solidVal) {
    if (bits == 0ULL) {
        std::fill_n(dst, count, uint8_t(0));
    } else if (bits == ~0ULL) {
        std::fill_n(dst, count, solidVal);
    } else {
        for (int i = 0; i < count; ++i) {
            dst[i] = ((bits >> i) & 1ULL) ? solidVal : uint8_t(0);
        }
    }
}

inline uint64_t ComputeSignature(Terrain::Chunk const* grid[3][3], uint64_t styleSig, bool& allFull) {
    allFull = (grid[1][1] && grid[1][1]->kind == Terrain::Kind::Full);
    uint64_t sig = 1469598103934665603ULL ^ (styleSig * 0x9e3779b97f4a7c15ULL);
    for (int gy = 0; gy < 3; ++gy) {
        for (int gx = 0; gx < 3; ++gx) {
            Terrain::Chunk const* nb = grid[gy][gx];
            if (!nb || nb->kind != Terrain::Kind::Full) allFull = false;
            uint64_t rev = nb ? (nb->revision ^ (uint64_t(nb->kind) << 60)) : 0ULL;
            sig ^= rev + 0x9e3779b97f4a7c15ULL + (sig << 6) + (sig >> 2);
        }
    }
    return sig ? sig : 1ULL;
}

inline double Wrap01(double v) {
    return v - std::floor(v);
}

inline float Smoothstep(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

inline float RockHash21(uint32_t x, uint32_t y) {
    uint32_t h = x * 374761393u ^ y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) * (1.f / 16777215.f);
}

inline float RockVNoise(double x, double y) {
    double cx = std::floor(x), cy = std::floor(y);
    float fx = float(x - cx), fy = float(y - cy);
    fx = fx * fx * (3.f - 2.f * fx);
    fy = fy * fy * (3.f - 2.f * fy);
    uint32_t ix = uint32_t(int64_t(cx));
    uint32_t iy = uint32_t(int64_t(cy));
    float a = RockHash21(ix, iy);
    float b = RockHash21(ix + 1u, iy);
    float d = RockHash21(ix, iy + 1u);
    float e = RockHash21(ix + 1u, iy + 1u);
    float ab = a + (b - a) * fx;
    float de = d + (e - d) * fx;
    return ab + (de - ab) * fy;
}

struct BevelOffset {
    int8_t dx, dy;
    int8_t lipOx, lipOy;
    uint8_t d2;
    bool isExposedLip;
    float depth;
};

// Ordered nearest-first offsets reproduce the original TerraEx bevel shape.
// The distance transform still decides whether a pixel is rock; this table
// only selects the nearest air direction for the edge material.
std::vector<BevelOffset> const& BevelOffsets() {
    static std::vector<BevelOffset> const table = [] {
        constexpr int radius = 4;
        std::vector<BevelOffset> v;
        v.reserve(68);
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                int d2 = dx * dx + dy * dy;
                if (d2 == 0 || d2 >= (radius + 1) * (radius + 1)) continue;
                int lox = dx, loy = dy;
                if (std::abs(lox) > std::abs(loy)) lox -= std::clamp(lox, -1, 1);
                else loy -= std::clamp(loy, -1, 1);
                float inset = std::sqrt(float(d2)) - 1.f;
                float depth = (1.f + std::floor(inset * (254.f / float(radius)) + 0.5f)) / 255.f;
                v.push_back({int8_t(dx), int8_t(dy), int8_t(lox), int8_t(loy), uint8_t(d2), d2 == 1, depth});
            }
        }
        std::sort(v.begin(), v.end(), [](BevelOffset const& a, BevelOffset const& b) {
            if (a.d2 != b.d2) return a.d2 < b.d2;
            if (a.dy != b.dy) return a.dy < b.dy;
            return a.dx < b.dx;
        });
        return v;
    }();
    return table;
}

// Fractures sample individual cells, sometimes at a different LOD from the view.
// Match the chunk's 3-4 distance transform without baking a chunk per fragment.
int FractureLightDistance(Terrain const& world, int lod, int64_t tx, int64_t ty, int range) {
    int best = 3 * range;
    for (int r = 1; 3 * r < best; ++r) {
        // Each side of this square costs 3*r plus one per diagonal step.
        for (int s = 1 - r; s <= r; ++s) {
            int d = 3 * r + std::abs(s);
            if (d >= best) continue;
            if (!world.IsSolidAt(lod, tx + r, ty + s) || !world.IsSolidAt(lod, tx - s, ty + r) ||
                !world.IsSolidAt(lod, tx - r, ty - s) || !world.IsSolidAt(lod, tx + s, ty - r)) {
                best = d;
            }
        }
    }
    return best;
}

// Intact tiles and their shards share the same world-anchored material. Only
// the light multiplier changes with depth; solid rock always occludes the sky.
RGBA8 ShadeRock(uint32_t tx, uint32_t ty, uint32_t cellStep, bool weathering, BevelOffset const* hit, float atten) {
    constexpr float kBayer[4]{-0.375f, 0.125f, 0.375f, -0.125f};
    constexpr float kBodyR = 0.21f, kBodyG = 0.24f, kBodyB = 0.29f;
    float tileValue = RockHash21(tx + 0x31u, ty + 0xA7u);
    float grain = 0.985f + 0.03f * (std::floor(tileValue * 4.f) / 3.f);
    float r = (weathering ? kBodyR : 0.34f) * grain;
    float g = (weathering ? kBodyG : 0.38f) * grain;
    float b = (weathering ? kBodyB : 0.46f) * grain;

    if (hit) {
        // Three cells along the contour share a crack seed across chunk seams.
        int64_t along = int64_t(ty) * hit->dx - int64_t(tx) * hit->dy;
        int64_t normal = int64_t(tx) * hit->dx + int64_t(ty) * hit->dy;
        int64_t segment = along / 3;
        uint32_t seedX = uint32_t(segment) + uint32_t(normal * 0x9E3779B9u);
        uint32_t seedY = uint32_t(normal) + uint32_t(segment * 0x85EBCA6Bu);
        float segmentNoise = RockHash21(seedX, seedY);
        float wear = RockVNoise(double(segment) * 0.13 + double(normal) * 0.018 + 31.0,
                                double(normal) * 0.07 - double(segment) * 0.021 + 17.0);
        float threshold = 0.74f + 0.12f * Smoothstep(0.24f, 0.78f, wear);
        float rimFactor = std::clamp(1.f - hit->depth / 0.34f, 0.f, 1.f);
        float split = Smoothstep(threshold, threshold + 0.10f, segmentNoise) * rimFactor;

        float face = RockVNoise((double(tx * cellStep) + 0.5) * 0.32 + 11.0,
                                (double(ty * cellStep) + 0.5) * 0.32 + 11.0);
        float facet = Smoothstep(0.28f, 0.72f, face);
        float lip = 1.f - hit->depth;
        float relief = lip * (0.40f + 0.60f * lip) * (0.52f + 0.48f * facet);
        float band = std::floor(relief * 8.f + 0.5f) / 8.f;
        float br = kBodyR + (0.94f - kBodyR) * band;
        float bg = kBodyG + (1.00f - kBodyG) * band;
        float bb = kBodyB + (1.10f - kBodyB) * band;
        if (split > 0.f) {
            float cut = 0.62f * split * split;
            float crack = 0.46f + 0.54f * Smoothstep(cut, cut + 0.18f, hit->depth);
            br *= crack;
            bg *= crack;
            bb *= crack;
        }
        float blend = Smoothstep(0.74f, 1.f, hit->depth);
        r = br + (r - br) * blend;
        g = bg + (g - bg) * blend;
        b = bb + (b - bb) * blend;
    }

    float bayer = kBayer[((ty & 1u) << 1) | (tx & 1u)];
    return {ClampU8(r * 192.f * atten + bayer), ClampU8(g * 200.f * atten + bayer),
            ClampU8(b * 216.f * atten + bayer), 255};
}

constexpr int kMinerWidth = 36, kMinerHeight = 18;

constexpr RGBA8 MinerInk(char code) {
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

xx::Texture CreateMinerTexture() {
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
    constexpr int halfHeight[]{6, 8, 8, 9, 9, 9, 8, 8, 7, 6, 6, 5, 4, 3, 2, 1};
    constexpr std::string_view blade[]{"Wws+", "ws+-", "s+-#"};
    constexpr int bodyWidth = int(rows[0].size());
    static_assert(bodyWidth + std::size(halfHeight) == kMinerWidth);
    std::array<RGBA8, kMinerWidth * kMinerHeight * 4> data{};
    for (int frame = 0; frame < 4; ++frame) {
        for (int y = 0; y < kMinerHeight; ++y) {
            auto line = data.data() + (frame * kMinerHeight + y) * kMinerWidth;
            int row = y - (kMinerHeight - int(std::size(rows))) / 2;
            if (row >= 0 && row < int(std::size(rows))) {
                for (int x = 0; x < bodyWidth; ++x) line[x] = MinerInk(rows[row][x]);
            }
            int dy = kMinerHeight / 2 - 1 - std::min(y, kMinerHeight - 1 - y);
            for (int x = bodyWidth; x < kMinerWidth; ++x) {
                int depth = halfHeight[x - bodyWidth] - dy;
                if (depth <= 0) continue;
                int shade = y < kMinerHeight / 2 ? 0 : depth < 4 ? 2 : 1;
                line[x] = MinerInk(depth == 1 && x < kMinerWidth - 2 ? '-' : blade[shade][(x + y + frame) % 4]);
            }
        }
    }
    auto tex = xx::LoadTexture(data.data(), kMinerWidth, kMinerHeight * 4, xx::TextureFormat::RGBA8);
    tex.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
    return tex;
}

inline void PushSolidMote(std::vector<xx::Shader_QuadData>& batch, xx::XY center, xx::XY size, RGBA8 color, float angle = 0.f) {
    batch.emplace_back().Fill({0, 0, 1, 1}, center, size, angle, color);
}

constexpr int kVfxAtlasW = 256, kVfxAtlasH = 128;
constexpr xx::UVRect kUvCrack[3]{{0, 0, 32, 32}, {32, 0, 32, 32}, {64, 0, 32, 32}};
constexpr xx::UVRect kUvStar{96, 0, 32, 32};
constexpr xx::UVRect kUvBoulder[4]{{0, 32, 32, 32}, {32, 32, 32, 32}, {64, 32, 32, 32}, {96, 32, 32, 32}};
constexpr xx::UVRect kUvShard[2]{{0, 64, 32, 32}, {32, 64, 32, 32}};
constexpr xx::UVRect kUvDust[2]{{64, 64, 32, 32}, {96, 64, 32, 32}};
constexpr xx::UVRect kUvSpark{0, 96, 64, 32};
constexpr xx::UVRect kUvCrackHeat[2]{{64, 96, 32, 32}, {96, 96, 32, 32}};
constexpr xx::UVRect kUvSandCloud[2]{{128, 0, 64, 64}, {192, 0, 64, 64}};
constexpr xx::UVRect kUvGrit[2]{{128, 64, 64, 64}, {192, 64, 64, 64}};

inline RGBA8 BlendOverPma(RGBA8 dst, float sr, float sg, float sb, float sa) {
    float invA = 1.f - std::clamp(sa, 0.f, 1.f);
    float r = sr + float(dst.r) * invA;
    float g = sg + float(dst.g) * invA;
    float b = sb + float(dst.b) * invA;
    float a = sa * 255.f + float(dst.a) * invA;
    return {ClampU8(r), ClampU8(g), ClampU8(b), ClampU8(a)};
}

xx::Texture CreateVfxAtlas() {
    std::vector<RGBA8> px(kVfxAtlasW * kVfxAtlasH, kTransparent);
    auto at = [&](int x, int y) -> RGBA8& { return px[size_t(y) * kVfxAtlasW + size_t(x)]; };

    auto drawSeg = [&](int ox, int oy, float x0, float y0, float x1, float y1, float halfW,
                       float r, float g, float b, float a, bool additive = false) {
        int minX = std::max(1, int(std::floor(std::min(x0, x1) - halfW - 1.5f)));
        int maxX = std::min(30, int(std::ceil(std::max(x0, x1) + halfW + 1.5f)));
        int minY = std::max(1, int(std::floor(std::min(y0, y1) - halfW - 1.5f)));
        int maxY = std::min(30, int(std::ceil(std::max(y0, y1) + halfW + 1.5f)));
        float dx = x1 - x0, dy = y1 - y0;
        float len2 = std::max(1e-5f, dx * dx + dy * dy);
        for (int y = minY; y <= maxY; ++y) {
            for (int x = minX; x <= maxX; ++x) {
                float t = std::clamp(((float(x) + 0.5f - x0) * dx + (float(y) + 0.5f - y0) * dy) / len2, 0.f, 1.f);
                float px0 = x0 + dx * t, py0 = y0 + dy * t;
                float d = std::hypot(float(x) + 0.5f - px0, float(y) + 0.5f - py0);
                float cov = std::clamp(halfW + 0.85f - d, 0.f, 1.f);
                if (cov <= 0.f) continue;
                RGBA8& dst = at(ox + x, oy + y);
                if (additive) {
                    dst.r = ClampU8(float(dst.r) + r * cov * a);
                    dst.g = ClampU8(float(dst.g) + g * cov * a);
                    dst.b = ClampU8(float(dst.b) + b * cov * a);
                    dst.a = ClampU8(float(dst.a) + 70.f * cov * a);
                } else {
                    dst = BlendOverPma(dst, r * cov * a, g * cov * a, b * cov * a, cov * a);
                }
            }
        }
    };

    // Row 0: 3 progressive rock fracture/crack stages (32x32 each).
    struct CrackSeg { float x0, y0, x1, y1, w; };
    constexpr CrackSeg kCrackBase[] = {
        {15.f, 16.f, 9.f, 10.f, 1.2f},   {9.f, 10.f, 4.f, 6.f, 0.8f},
        {15.f, 16.f, 22.f, 12.f, 1.2f},  {22.f, 12.f, 28.f, 9.f, 0.8f},
        {15.f, 16.f, 17.f, 23.f, 1.2f},  {17.f, 23.f, 21.f, 28.f, 0.8f},
        {15.f, 16.f, 10.f, 21.f, 1.0f},  {10.f, 21.f, 5.f, 26.f, 0.7f},
    };
    constexpr CrackSeg kCrackMid[] = {
        {9.f, 10.f, 14.f, 5.f, 0.9f},    {22.f, 12.f, 25.f, 19.f, 0.95f},
        {17.f, 23.f, 11.f, 27.f, 0.85f}, {10.f, 21.f, 4.f, 16.f, 0.85f},
        {15.f, 16.f, 19.f, 6.f, 0.9f},   {25.f, 19.f, 29.f, 24.f, 0.75f},
    };
    constexpr CrackSeg kCrackCrit[] = {
        {14.f, 5.f, 19.f, 6.f, 0.9f},    {25.f, 19.f, 17.f, 23.f, 1.0f},
        {10.f, 21.f, 9.f, 10.f, 0.95f},  {22.f, 12.f, 26.f, 4.f, 0.8f},
        {5.f, 26.f, 11.f, 27.f, 0.85f},  {4.f, 16.f, 7.f, 10.f, 0.8f},
    };
    for (int stage = 0; stage < 3; ++stage) {
        int ox = stage * 32;
        auto paintList = [&](auto const& segs, float wScale) {
            for (auto const& s : segs) {
                // Bright chipped rim offset +1px.
                drawSeg(ox, 0, s.x0 + 0.8f, s.y0 + 0.8f, s.x1 + 0.8f, s.y1 + 0.8f, s.w * wScale * 0.85f,
                        168.f, 206.f, 245.f, stage == 0 ? 0.45f : 0.35f);
                // Deep dark fracture groove.
                drawSeg(ox, 0, s.x0, s.y0, s.x1, s.y1, s.w * wScale * 1.15f, 8.f, 12.f, 20.f, 0.92f);
                // Glowing molten drill heat lives in separate atlas cells (kUvCrackHeat[0..1])
                // so it cools and fades out independently with DamagedTile::heat.
                if (stage == 1) {
                    drawSeg(64, 96, s.x0, s.y0, s.x1, s.y1, s.w * 0.75f, 255.f, 132.f, 38.f, 0.85f, true);
                } else if (stage == 2) {
                    drawSeg(96, 96, s.x0, s.y0, s.x1, s.y1, s.w * 1.05f, 255.f, 110.f, 24.f, 0.95f, true);
                    drawSeg(96, 96, s.x0, s.y0, s.x1, s.y1, s.w * 0.55f, 255.f, 244.f, 186.f, 0.95f, true);
                }
            }
        };
        paintList(kCrackBase, stage == 0 ? 0.95f : stage == 1 ? 1.12f : 1.28f);
        if (stage >= 1) paintList(kCrackMid, stage == 1 ? 0.95f : 1.15f);
        if (stage >= 2) paintList(kCrackCrit, 1.05f);
    }

    // Row 0 Col 3 (96, 0): 4-point starburst glint (white premultiplied).
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            float dx = (float(x) + 0.5f - 16.f) / 14.f;
            float dy = (float(y) + 0.5f - 16.f) / 14.f;
            float r = std::hypot(dx, dy);
            if (r >= 1.f) continue;
            float core = std::exp(-r * r * 12.f);
            float rayX = std::exp(-std::abs(dy) * 14.f) * std::max(0.f, 1.f - std::abs(dx));
            float rayY = std::exp(-std::abs(dx) * 14.f) * std::max(0.f, 1.f - std::abs(dy));
            float v = std::clamp(core + (rayX + rayY) * 0.85f, 0.f, 1.f);
            uint8_t c = ClampU8(v * 255.f);
            at(96 + x, y) = {c, c, c, c};
        }
    }

    // Row 1 (y = 32..63): 4 faceted angular basalt rock chunks (32x32 each).
    for (int v = 0; v < 4; ++v) {
        int ox = v * 32;
        uint32_t seed = 0x91827364u ^ (uint32_t(v) * 0x45d9f3bu);
        constexpr int kVerts = 7;
        float radii[kVerts];
        for (int i = 0; i < kVerts; ++i) {
            radii[i] = 9.2f + float(NextRand(seed) & 0xFFu) * (4.4f / 255.f);
        }
        float splitAng = -0.65f + 0.4f * float(v);
        float nx = std::cos(splitAng), ny = std::sin(splitAng);
        for (int y = 1; y < 31; ++y) {
            for (int x = 1; x < 31; ++x) {
                float dx = float(x) + 0.5f - 16.f;
                float dy = float(y) + 0.5f - 16.f;
                float ang = std::atan2(dy, dx);
                if (ang < 0.f) ang += 6.2831853f;
                float seg = ang * (float(kVerts) / 6.2831853f);
                int i0 = int(seg) % kVerts;
                int i1 = (i0 + 1) % kVerts;
                float f = seg - std::floor(seg);
                float a0 = float(i0) * (6.2831853f / float(kVerts));
                float a1 = float(i1) * (6.2831853f / float(kVerts));
                // Straight polygon edge distance via line equation through vertices i0 and i1.
                float vx0 = std::cos(a0) * radii[i0], vy0 = std::sin(a0) * radii[i0];
                float vx1 = std::cos(a1) * radii[i1], vy1 = std::sin(a1) * radii[i1];
                float ex = vx1 - vx0, ey = vy1 - vy0;
                float elen = std::max(1e-4f, std::hypot(ex, ey));
                // Outward normal for CCW vertices.
                float enx = ey / elen, eny = -ex / elen;
                float signedDist = (dx - vx0) * enx + (dy - vy0) * eny;
                float cov = std::clamp(0.75f - signedDist, 0.f, 1.f);
                if (cov <= 0.f) continue;

                // Planar facet shading (lit top-left basalt, mid body, deep shadow, bright bevel ridge).
                float facet = dx * nx + dy * ny;
                float ridge = std::exp(-std::abs(facet - 1.2f) * 1.15f);
                float cr = 74.f, cg = 96.f, cb = 124.f;
                if (facet < -1.8f) {
                    cr = 148.f; cg = 182.f; cb = 218.f; // sunlit top-left facet
                } else if (facet > 3.6f) {
                    cr = 32.f; cg = 44.f; cb = 64.f;    // shadowed underside
                }
                // Crisp mineral ridge & dark outer rim.
                cr += ridge * 58.f;
                cg += ridge * 70.f;
                cb += ridge * 82.f;
                float rimShade = std::clamp((-signedDist) / 1.8f, 0.35f, 1.f);
                cr *= rimShade; cg *= rimShade; cb *= rimShade;
                at(ox + x, 32 + y) = {ClampU8(cr * cov), ClampU8(cg * cov), ClampU8(cb * cov), ClampU8(255.f * cov)};
            }
        }
    }

    // Row 2 Col 0 & Col 1 (0..63, 64..95): 2 sharp tintable crystalline/molten shards.
    for (int s = 0; s < 2; ++s) {
        int ox = s * 32;
        for (int y = 1; y < 31; ++y) {
            for (int x = 1; x < 31; ++x) {
                float dx = (float(x) + 0.5f - 16.f) / 13.5f;
                float dy = (float(y) + 0.5f - 16.f) / 13.5f;
                float d = (s == 0)
                    ? (std::abs(dx) * 0.85f + std::abs(dy) * 1.65f) // sharp diamond splinter
                    : (std::abs(dx - 0.2f * dy) * 1.05f + std::abs(dy + 0.12f) * 1.45f); // asymmetric wedge
                float cov = std::clamp((1.f - d) * 4.5f, 0.f, 1.f);
                if (cov <= 0.f) continue;
                float facet = (dy < 0.f) ? 1.0f : 0.72f;
                float spec = std::exp(-std::abs(dy) * 7.f) * 0.35f;
                float lum = std::clamp(facet + spec, 0.f, 1.f);
                uint8_t c = ClampU8(lum * 255.f * cov);
                at(ox + x, 64 + y) = {c, c, c, ClampU8(255.f * cov)};
            }
        }
    }

    // Row 2 Col 2 & Col 3 (64..127, 64..95): 2 soft multi-lobe billowing dust clouds (white premultiplied).
    struct Lobe { float cx, cy, r, w; };
    constexpr Lobe kDust0[] = {
        {16.f, 16.f, 10.5f, 0.72f}, {11.f, 14.f, 8.0f, 0.58f},
        {21.f, 14.5f, 8.2f, 0.55f}, {14.5f, 20.5f, 7.8f, 0.52f}, {19.5f, 19.5f, 7.0f, 0.45f}
    };
    constexpr Lobe kDust1[] = {
        {16.f, 16.f, 10.0f, 0.68f}, {10.5f, 18.f, 7.6f, 0.56f},
        {21.5f, 13.5f, 7.8f, 0.56f}, {14.f, 11.f, 7.2f, 0.50f}, {20.f, 20.5f, 7.2f, 0.48f}
    };
    auto paintDust = [&](int ox, auto const& lobes) {
        for (int y = 1; y < 31; ++y) {
            for (int x = 1; x < 31; ++x) {
                float a = 0.f;
                for (auto const& l : lobes) {
                    float d = std::hypot(float(x) + 0.5f - l.cx, float(y) + 0.5f - l.cy) / l.r;
                    if (d < 1.f) {
                        float u = 1.f - d * d;
                        a = std::max(a, u * u * l.w);
                    }
                }
                // Soft circular edge fade inside 32x32 cell.
                float edgeD = std::hypot(float(x) + 0.5f - 16.f, float(y) + 0.5f - 16.f) / 14.5f;
                float edgeMask = std::clamp((1.f - edgeD) * 3.5f, 0.f, 1.f);
                a = std::clamp(a * edgeMask, 0.f, 1.f);
                uint8_t c = ClampU8(a * 255.f);
                at(ox + x, 64 + y) = {c, c, c, c};
            }
        }
    };
    paintDust(64, kDust0);
    paintDust(96, kDust1);

    // Row 3 (0..63, 96..127): Tapered velocity spark streak (bright leading tip at x=50, razor tail to x=4).
    for (int y = 1; y < 31; ++y) {
        for (int x = 1; x < 63; ++x) {
            float fx = float(x) + 0.5f;
            float fy = float(y) + 0.5f - 16.f;
            float along = 0.f;
            if (fx <= 50.f) {
                along = std::clamp((fx - 4.f) / 46.f, 0.f, 1.f);
                along = std::pow(along, 0.72f);
            } else {
                along = std::clamp(1.f - (fx - 50.f) / 10.f, 0.f, 1.f);
                along = along * along;
            }
            float halfThick = std::lerp(1.2f, 5.8f, along);
            float perp = std::exp(-(fy * fy) / std::max(0.5f, halfThick * halfThick * 0.45f));
            float core = std::exp(-(fy * fy) / 4.2f) * std::pow(along, 1.6f);
            float v = std::clamp(along * perp * 0.92f + core * 0.45f, 0.f, 1.f);
            if (v < 0.01f) continue;
            uint8_t c = ClampU8(v * 255.f);
            at(x, 96 + y) = {c, c, c, c};
        }
    }

    // Right half top (128..255, 0..63): 2 high-res 64x64 volumetric turbulent sandstorm clouds.
    struct CloudLobe { float cx, cy, r, w; };
    constexpr CloudLobe kCloud0[] = {
        {32.f, 32.f, 22.f, 0.88f}, {20.f, 28.f, 17.f, 0.78f}, {44.f, 29.f, 17.5f, 0.76f},
        {27.f, 42.f, 16.5f, 0.72f}, {40.f, 41.f, 15.5f, 0.70f}, {32.f, 20.f, 15.f, 0.66f},
        {17.f, 38.f, 12.f, 0.54f}, {47.f, 39.f, 12.5f, 0.54f}
    };
    constexpr CloudLobe kCloud1[] = {
        {32.f, 33.f, 21.f, 0.86f}, {21.f, 37.f, 17.f, 0.78f}, {43.f, 26.f, 18.f, 0.76f},
        {26.f, 21.f, 16.f, 0.72f}, {42.f, 42.f, 16.5f, 0.72f}, {33.f, 45.f, 14.f, 0.62f},
        {16.f, 26.f, 12.5f, 0.56f}, {48.f, 34.f, 12.f, 0.52f}
    };
    auto paintSandCloud = [&](int ox, auto const& lobes, double seedOff) {
        for (int y = 1; y < 63; ++y) {
            for (int x = 1; x < 63; ++x) {
                float fx = float(x) + 0.5f, fy = float(y) + 0.5f;
                float dMax = 0.f;
                for (auto const& l : lobes) {
                    float d = std::hypot(fx - l.cx, fy - l.cy) / l.r;
                    if (d < 1.f) {
                        float u = 1.f - d * d;
                        dMax = std::max(dMax, u * u * l.w);
                    }
                }
                if (dMax <= 0.005f) continue;
                // Add two-octave fBm billow turbulence + soft sunlit top-left volume shading.
                float n1 = RockVNoise(double(fx) * 0.14 + seedOff, double(fy) * 0.14 + seedOff * 0.7);
                float n2 = RockVNoise(double(fx) * 0.30 + seedOff * 1.9, double(fy) * 0.30 + seedOff * 1.3);
                float turb = 0.62f + 0.38f * (n1 * 0.65f + n2 * 0.35f);
                float edgeD = std::hypot(fx - 32.f, fy - 32.f) / 30.f;
                float em = std::clamp((1.f - edgeD) * 2.2f, 0.f, 1.f);
                float edgeMask = em * em * (3.f - 2.f * em);
                float a = std::clamp(dMax * turb * edgeMask, 0.f, 1.f);
                if (a < 0.01f) continue;
                // Subtle internal volume gradient (lighter top-left crest, deeper lower-right billow).
                float shade = std::clamp(0.84f + ((32.f - fx) * 0.0045f + (32.f - fy) * 0.0055f) + (n1 - 0.5f) * 0.28f, 0.58f, 1.08f);
                uint8_t c = ClampU8(std::min(1.f, shade) * a * 255.f);
                uint8_t au = ClampU8(a * 255.f);
                at(ox + x, y) = {c, c, c, au};
            }
        }
    };
    paintSandCloud(128, kCloud0, 17.0);
    paintSandCloud(192, kCloud1, 53.0);

    // Right half bottom (128..255, 64..127): 2 dense 64x64 multi-pebble & sand-grit cluster sprites.
    for (int v = 0; v < 2; ++v) {
        int ox = 128 + v * 64;
        uint32_t seed = 0x51a7c391u ^ (uint32_t(v) * 0x9e3779b9u);
        constexpr int kPebbles = 22;
        for (int i = 0; i < kPebbles; ++i) {
            float ang = float(NextRand(seed) & 0xFFFFu) * (6.2831853f / 65536.f);
            float rad = std::sqrt(float(NextRand(seed) & 0xFFFFu) * (1.f / 65536.f)) * 24.f;
            float cx = 32.f + std::cos(ang) * rad;
            float cy = 32.f + std::sin(ang) * rad;
            float rx = 1.6f + float(NextRand(seed) & 0xFFu) * (3.2f / 255.f);
            float ry = rx * (0.55f + float(NextRand(seed) & 0xFFu) * (0.45f / 255.f));
            float rot = float(NextRand(seed) & 0xFFFFu) * (6.2831853f / 65536.f);
            float cr = std::cos(rot), sr = std::sin(rot);
            float lumBase = 0.62f + float(NextRand(seed) & 0xFFu) * (0.38f / 255.f);
            int x0 = std::max(1, int(std::floor(cx - rx - 2.f)));
            int x1 = std::min(62, int(std::ceil(cx + rx + 2.f)));
            int y0 = std::max(1, int(std::floor(cy - rx - 2.f)));
            int y1 = std::min(62, int(std::ceil(cy + rx + 2.f)));
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    float dx = float(x) + 0.5f - cx;
                    float dy = float(y) + 0.5f - cy;
                    float lx = (dx * cr + dy * sr) / rx;
                    float ly = (-dx * sr + dy * cr) / ry;
                    // Angular diamond-oval pebble silhouette.
                    float d = std::hypot(lx, ly) * 0.72f + (std::abs(lx) + std::abs(ly)) * 0.24f;
                    float cov = std::clamp((1.0f - d) * 3.2f, 0.f, 1.f);
                    if (cov <= 0.f) continue;
                    float facet = (lx + ly < 0.f) ? 1.0f : 0.66f;
                    float lum = std::clamp(lumBase * facet, 0.f, 1.f);
                    RGBA8& dst = at(ox + x, 64 + y);
                    dst = BlendOverPma(dst, lum * 255.f * cov, lum * 255.f * cov, lum * 255.f * cov, cov);
                }
            }
        }
    }

    auto tex = xx::LoadTexture(px.data(), kVfxAtlasW, kVfxAtlasH, xx::TextureFormat::RGBA8);
    tex.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
    return tex;
}

constexpr int kRockTileSize = 128;
constexpr int kRockTileExtrude = 1;
constexpr int kRockTilePad = 1;
constexpr int kRockTileStride = kRockTileSize + 2 * kRockTileExtrude + kRockTilePad; // 131
constexpr int kRockAtlasCols = 4;
constexpr int kRockAtlasRows = 4;
constexpr int kRockAtlasW = kRockAtlasCols * kRockTileStride; // 524
constexpr int kRockAtlasH = kRockAtlasRows * kRockTileStride; // 524

constexpr int kCrackAtlasCols = 3;
constexpr int kCrackAtlasRows = 2;
constexpr int kCrackAtlasW = kCrackAtlasCols * kRockTileStride; // 393
constexpr int kCrackAtlasH = kCrackAtlasRows * kRockTileStride; // 262
constexpr xx::UVRect kUvCrackHi[3]{
    {uint16_t(0 * kRockTileStride + kRockTileExtrude), kRockTileExtrude, kRockTileSize, kRockTileSize},
    {uint16_t(1 * kRockTileStride + kRockTileExtrude), kRockTileExtrude, kRockTileSize, kRockTileSize},
    {uint16_t(2 * kRockTileStride + kRockTileExtrude), kRockTileExtrude, kRockTileSize, kRockTileSize},
};
constexpr xx::UVRect kUvCrackHeatHi[2]{
    {uint16_t(0 * kRockTileStride + kRockTileExtrude), uint16_t(1 * kRockTileStride + kRockTileExtrude), kRockTileSize, kRockTileSize},
    {uint16_t(1 * kRockTileStride + kRockTileExtrude), uint16_t(1 * kRockTileStride + kRockTileExtrude), kRockTileSize, kRockTileSize},
};

inline void ExtrudeCell(std::vector<RGBA8>& px, int atlasW, int ox, int oy, int size, int extrude) {
    auto at = [&](int x, int y) -> RGBA8& { return px[size_t(y) * size_t(atlasW) + size_t(x)]; };
    for (int e = 1; e <= extrude; ++e) {
        for (int i = 0; i < size; ++i) {
            at(ox + i, oy - e) = at(ox + i, oy);
            at(ox + i, oy + size - 1 + e) = at(ox + i, oy + size - 1);
            at(ox - e, oy + i) = at(ox, oy + i);
            at(ox + size - 1 + e, oy + i) = at(ox + size - 1, oy + i);
        }
        at(ox - e, oy - e) = at(ox, oy);
        at(ox + size - 1 + e, oy - e) = at(ox + size - 1, oy);
        at(ox - e, oy + size - 1 + e) = at(ox, oy + size - 1);
        at(ox + size - 1 + e, oy + size - 1 + e) = at(ox + size - 1, oy + size - 1);
    }
}

inline uint32_t HashU32(uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t h = x * 0x9E3779B9u ^ y * 0x85EBCA6Bu ^ seed * 0xC2B2AE35u;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

inline float Hash01(uint32_t x, uint32_t y, uint32_t seed) {
    return float(HashU32(x, y, seed) & 0xFFFFFFu) / float(0xFFFFFFu);
}

inline float ValueNoiseTile(float x, float y, int period, uint32_t seed) {
    float fx = std::floor(x), fy = std::floor(y);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.f - 2.f * tx);
    ty = ty * ty * (3.f - 2.f * ty);
    int ix = int(fx), iy = int(fy);
    auto wrap = [&](int v) { return uint32_t(((v % period) + period) % period); };
    uint32_t x0 = wrap(ix), x1 = wrap(ix + 1), y0 = wrap(iy), y1 = wrap(iy + 1);
    float a = Hash01(x0, y0, seed), b = Hash01(x1, y0, seed);
    float c = Hash01(x0, y1, seed), d = Hash01(x1, y1, seed);
    return std::lerp(std::lerp(a, b, tx), std::lerp(c, d, tx), ty);
}

// 4x4 shared atlas of 128x128 pixel-art basalt/stone detail tiles (Nearest sampled via Load).
// RGB centered around 184 (0.72) so shader multiplies cleanly around 1.0; A stores mineral glint (>0.5).
xx::Texture CreateRockDetailAtlas() {
    std::vector<RGBA8> px(size_t(kRockAtlasW) * size_t(kRockAtlasH), kTransparent);
    auto at = [&](int x, int y) -> RGBA8& { return px[size_t(y) * size_t(kRockAtlasW) + size_t(x)]; };

    for (int variant = 0; variant < kRockAtlasCols * kRockAtlasRows; ++variant) {
        int col = variant % kRockAtlasCols;
        int row = variant / kRockAtlasCols;
        int ox = col * kRockTileStride + kRockTileExtrude;
        int oy = row * kRockTileStride + kRockTileExtrude;
        uint32_t seed = 0x51A7u + uint32_t(variant) * 0x9E37u;

        // Deterministic Voronoi stone plates (9..13 cells) for crisp faceted rock structure.
        int numSites = 9 + (variant & 3);
        struct Site { float x, y, tone; };
        std::vector<Site> sites(numSites);
        for (int i = 0; i < numSites; ++i) {
            sites[size_t(i)] = {
                Hash01(uint32_t(i), 1u, seed) * float(kRockTileSize),
                Hash01(uint32_t(i), 2u, seed) * float(kRockTileSize),
                0.88f + Hash01(uint32_t(i), 3u, seed) * 0.24f
            };
        }

        // Subtle sedimentary strata orientation per variant.
        float ang = (Hash01(10u, 20u, seed) - 0.5f) * 1.1f;
        float ca = std::cos(ang), sa = std::sin(ang);

        for (int y = 0; y < kRockTileSize; ++y) {
            for (int x = 0; x < kRockTileSize; ++x) {
                // Quantize to 2x2 pixel-art sub-blocks for crispness aligned with the miner ship sprite,
                // while retaining 1x1 fine speckles and plate bevel lines.
                float qx = float((x >> 1) << 1) + 1.f;
                float qy = float((y >> 1) << 1) + 1.f;
                float fx = float(x) + 0.5f;
                float fy = float(y) + 0.5f;

                // Nearest & 2nd-nearest Voronoi plate distance for sharp stone facets & micro-seams.
                float d1 = 1e9f, d2 = 1e9f;
                int bestIdx = 0;
                for (int i = 0; i < numSites; ++i) {
                    float dx = std::abs(fx - sites[size_t(i)].x);
                    float dy = std::abs(fy - sites[size_t(i)].y);
                    dx = std::min(dx, float(kRockTileSize) - dx);
                    dy = std::min(dy, float(kRockTileSize) - dy);
                    float d = std::hypot(dx, dy);
                    if (d < d1) { d2 = d1; d1 = d; bestIdx = i; }
                    else if (d < d2) { d2 = d; }
                }
                float edge = d2 - d1;
                float seam = (edge < 1.3f) ? -0.10f : (edge < 2.6f ? -0.04f : 0.f);
                // Crisp 1-2px upper-left bevel highlight inside each stone plate.
                float bevel = 0.f;
                if (edge >= 1.3f && edge < 3.6f) {
                    float sx = fx - sites[size_t(bestIdx)].x;
                    float sy = fy - sites[size_t(bestIdx)].y;
                    if (sx > float(kRockTileSize) * 0.5f) sx -= float(kRockTileSize);
                    if (sx < -float(kRockTileSize) * 0.5f) sx += float(kRockTileSize);
                    if (sy > float(kRockTileSize) * 0.5f) sy -= float(kRockTileSize);
                    if (sy < -float(kRockTileSize) * 0.5f) sy += float(kRockTileSize);
                    bevel = (sx + sy < 0.f) ? 0.06f : -0.05f;
                }

                // Multi-octave stepped stone noise + sedimentary bands.
                float nCoarse = ValueNoiseTile(qx / 16.f, qy / 16.f, 8, seed + 11u);
                float nMed    = ValueNoiseTile(qx / 8.f,  qy / 8.f,  16, seed + 23u);
                float nFine   = ValueNoiseTile(fx / 4.f,  fy / 4.f,  32, seed + 37u);
                float strataCoord = (qx * ca + qy * sa) * 0.14f + nCoarse * 1.8f;
                float strata = (std::sin(strataCoord) * 0.5f + 0.5f - 0.5f) * 0.09f;

                float plateTone = sites[size_t(bestIdx)].tone;
                float microPit = (Hash01(uint32_t(x >> 1), uint32_t(y >> 1), seed + 53u) < 0.035f) ? -0.11f : 0.f;
                float chip = (Hash01(uint32_t(x), uint32_t(y), seed + 71u) - 0.5f) * 0.06f;

                // Fade seam/strata gently near tile borders so rotated/mirrored tiles blend seamlessly.
                int border = std::min({x, y, kRockTileSize - 1 - x, kRockTileSize - 1 - y});
                float innerMask = std::clamp(float(border) / 10.f, 0.f, 1.f);
                float lum = 1.0f + (plateTone - 1.0f) * innerMask
                    + (nCoarse - 0.5f) * 0.14f * innerMask
                    + (nMed - 0.5f) * 0.12f
                    + (nFine - 0.5f) * 0.07f
                    + (strata + seam + bevel) * innerMask + microPit + chip;
                // Quantize gently into crisp pixel-art tonal bands (step ~0.045).
                lum = std::floor(lum / 0.045f + 0.5f) * 0.045f;
                lum = std::clamp(lum, 0.52f, 1.32f);

                // Cool slate tint on darker crevices, slightly neutral-warm on lit ridges.
                float cool = std::clamp((1.0f - lum) * 0.18f, 0.f, 0.10f);
                float base = 184.f * lum;
                uint8_t r = ClampU8(base * (1.0f - cool * 0.5f));
                uint8_t g = ClampU8(base * (1.0f - cool * 0.15f));
                uint8_t b = ClampU8(base * (1.0f + cool * 0.45f));

                // Sparse crystalline mineral flecks stored in alpha (> 128 -> glint).
                uint8_t a = 128u;
                float glintRoll = Hash01(uint32_t(x >> 1), uint32_t(y >> 1), seed + 109u);
                if (glintRoll > 0.988f && edge >= 2.0f) {
                    a = 240u;
                    r = ClampU8(float(r) + 28.f);
                    g = ClampU8(float(g) + 34.f);
                    b = ClampU8(float(b) + 42.f);
                }

                at(ox + x, oy + y) = {r, g, b, a};
            }
        }
        ExtrudeCell(px, kRockAtlasW, ox, oy, kRockTileSize, kRockTileExtrude);
    }

    auto tex = xx::LoadTexture(px.data(), kRockAtlasW, kRockAtlasH, xx::TextureFormat::RGBA8);
    tex.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
    return tex;
}

// Separate Nearest-filtered 128x128 crack atlas (3 fracture stages + 2 molten heat masks).
// Keeping it separate from vfxAtlas preserves smooth Linear dust/fog/sparks.
xx::Texture CreateCrackAtlas() {
    std::vector<RGBA8> px(size_t(kCrackAtlasW) * size_t(kCrackAtlasH), kTransparent);
    auto at = [&](int x, int y) -> RGBA8& { return px[size_t(y) * size_t(kCrackAtlasW) + size_t(x)]; };

    auto plot = [&](int ox, int oy, int x, int y, float r, float g, float b, float a, bool additive) {
        if (x < 2 || x > kRockTileSize - 3 || y < 2 || y > kRockTileSize - 3) return;
        RGBA8& dst = at(ox + x, oy + y);
        if (additive) {
            dst.r = ClampU8(float(dst.r) + r * a);
            dst.g = ClampU8(float(dst.g) + g * a);
            dst.b = ClampU8(float(dst.b) + b * a);
            dst.a = ClampU8(float(dst.a) + 180.f * a);
        } else {
            dst = BlendOverPma(dst, r * a, g * a, b * a, a);
        }
    };

    // Crisp pixel-art tapered polyline rasterizer (strictly within [2, 125] of each 128x128 cell).
    auto drawCrackLine = [&](int ox, int oy, float x0, float y0, float x1, float y1,
                             float halfW0, float halfW1, float r, float g, float b, float a, bool additive) {
        int minX = std::max(2, int(std::floor(std::min(x0, x1) - std::max(halfW0, halfW1) - 1.f)));
        int maxX = std::min(kRockTileSize - 3, int(std::ceil(std::max(x0, x1) + std::max(halfW0, halfW1) + 1.f)));
        int minY = std::max(2, int(std::floor(std::min(y0, y1) - std::max(halfW0, halfW1) - 1.f)));
        int maxY = std::min(kRockTileSize - 3, int(std::ceil(std::max(y0, y1) + std::max(halfW0, halfW1) + 1.f)));
        float dx = x1 - x0, dy = y1 - y0;
        float len2 = std::max(1e-4f, dx * dx + dy * dy);
        for (int y = minY; y <= maxY; ++y) {
            for (int x = minX; x <= maxX; ++x) {
                float t = std::clamp(((float(x) + 0.5f - x0) * dx + (float(y) + 0.5f - y0) * dy) / len2, 0.f, 1.f);
                float px0 = x0 + dx * t, py0 = y0 + dy * t;
                float hw = std::lerp(halfW0, halfW1, t);
                float d = std::hypot(float(x) + 0.5f - px0, float(y) + 0.5f - py0);
                if (d <= hw) {
                    plot(ox, oy, x, y, r, g, b, a, additive);
                }
            }
        }
    };

    // Deterministic midpoint-subdivided jagged branch.
    struct Seg { float x0, y0, x1, y1, w0, w1; };
    auto subdivide = [&](float x0, float y0, float x1, float y1, float w0, float w1,
                         int depth, float jag, uint32_t seed, std::vector<Seg>& out) {
        std::vector<std::pair<float, float>> pts{{x0, y0}, {x1, y1}};
        std::vector<float> ws{w0, w1};
        uint32_t rng = seed;
        for (int d = 0; d < depth; ++d) {
            std::vector<std::pair<float, float>> nextPts;
            std::vector<float> nextWs;
            nextPts.reserve(pts.size() * 2);
            nextWs.reserve(ws.size() * 2);
            float amp = jag * std::pow(0.55f, float(d));
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                auto [ax, ay] = pts[i];
                auto [bx, by] = pts[i + 1];
                float dx = bx - ax, dy = by - ay;
                float len = std::max(1e-3f, std::hypot(dx, dy));
                float nx = -dy / len, ny = dx / len;
                float off = (float(NextRand(rng) & 0xFFFFu) / 32767.5f - 1.f) * amp;
                nextPts.push_back(pts[i]);
                nextPts.push_back({(ax + bx) * 0.5f + nx * off, (ay + by) * 0.5f + ny * off});
                nextWs.push_back(ws[i]);
                nextWs.push_back((ws[i] + ws[i + 1]) * 0.5f);
            }
            nextPts.push_back(pts.back());
            nextWs.push_back(ws.back());
            pts.swap(nextPts);
            ws.swap(nextWs);
        }
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            out.push_back({pts[i].first, pts[i].second, pts[i + 1].first, pts[i + 1].second, ws[i], ws[i + 1]});
        }
    };

    std::vector<Seg> baseSegs, midSegs, critSegs;
    // Stage 0: primary radiating fractures from impact center (62, 64).
    subdivide(62.f, 64.f, 20.f, 24.f, 1.9f, 0.7f, 3, 7.5f, 0x101u, baseSegs);
    subdivide(62.f, 64.f, 110.f, 44.f, 1.8f, 0.7f, 3, 6.8f, 0x202u, baseSegs);
    subdivide(62.f, 64.f, 76.f, 112.f, 1.8f, 0.65f, 3, 7.2f, 0x303u, baseSegs);
    subdivide(62.f, 64.f, 22.f, 96.f, 1.5f, 0.65f, 3, 6.0f, 0x404u, baseSegs);
    // Stage 1: secondary forks & cross fractures.
    subdivide(38.f, 40.f, 58.f, 14.f, 1.3f, 0.6f, 2, 5.2f, 0x505u, midSegs);
    subdivide(88.f, 52.f, 106.f, 92.f, 1.3f, 0.6f, 2, 5.8f, 0x606u, midSegs);
    subdivide(68.f, 90.f, 36.f, 114.f, 1.2f, 0.6f, 2, 5.0f, 0x707u, midSegs);
    subdivide(42.f, 80.f, 14.f, 62.f, 1.2f, 0.55f, 2, 5.0f, 0x808u, midSegs);
    subdivide(62.f, 64.f, 82.f, 18.f, 1.3f, 0.6f, 2, 5.4f, 0x909u, midSegs);
    subdivide(106.f, 92.f, 118.f, 108.f, 1.0f, 0.55f, 2, 3.8f, 0xA0Au, midSegs);
    // Stage 2: critical shattering ring cracks connecting primary arms.
    subdivide(58.f, 14.f, 82.f, 18.f, 1.2f, 0.9f, 2, 4.0f, 0xB0Bu, critSegs);
    subdivide(106.f, 92.f, 76.f, 112.f, 1.3f, 1.0f, 2, 4.8f, 0xC0Cu, critSegs);
    subdivide(42.f, 80.f, 38.f, 40.f, 1.2f, 0.95f, 2, 4.5f, 0xD0Du, critSegs);
    subdivide(88.f, 52.f, 104.f, 14.f, 1.1f, 0.6f, 2, 4.2f, 0xE0Eu, critSegs);
    subdivide(22.f, 96.f, 36.f, 114.f, 1.1f, 0.85f, 2, 3.6f, 0xF0Fu, critSegs);
    subdivide(14.f, 62.f, 24.f, 34.f, 1.1f, 0.7f, 2, 3.6f, 0x1111u, critSegs);
    subdivide(50.f, 54.f, 74.f, 52.f, 1.1f, 0.85f, 2, 3.2f, 0x2222u, critSegs);
    subdivide(52.f, 76.f, 76.f, 78.f, 1.0f, 0.8f, 2, 3.2f, 0x3333u, critSegs);

    auto paintStage = [&](int stage, std::vector<Seg> const& segs, float wScale) {
        int ox = stage * kRockTileStride + kRockTileExtrude;
        int oy = kRockTileExtrude;
        int hox = (stage - 1) * kRockTileStride + kRockTileExtrude;
        int hoy = kRockTileStride + kRockTileExtrude;
        for (auto const& s : segs) {
            // Crisp +1px chipped highlight rim on lower-right lit fracture lip.
            drawCrackLine(ox, oy, s.x0 + 1.5f, s.y0 + 1.5f, s.x1 + 1.5f, s.y1 + 1.5f,
                          std::max(0.55f, s.w0 * wScale * 0.65f), std::max(0.5f, s.w1 * wScale * 0.65f),
                          186.f, 214.f, 248.f, stage == 0 ? 0.55f : 0.45f, false);
            // Subtle shadowed upper-left bevel.
            drawCrackLine(ox, oy, s.x0 - 0.8f, s.y0 - 0.8f, s.x1 - 0.8f, s.y1 - 0.8f,
                          s.w0 * wScale * 0.95f, s.w1 * wScale * 0.95f,
                          24.f, 34.f, 48.f, 0.55f, false);
            // Deep razor-sharp dark fracture groove (slightly wider halo so cracks read crisply even on white lit rims).
            drawCrackLine(ox, oy, s.x0, s.y0, s.x1, s.y1,
                          std::max(0.85f, s.w0 * wScale * 1.10f), std::max(0.6f, s.w1 * wScale * 1.10f),
                          8.f, 11.f, 18.f, 0.98f, false);

            // Matching molten drill heat layers in row 1 (kept narrower than the dark groove so stone borders stay crisp).
            if (stage == 1) {
                drawCrackLine(hox, hoy, s.x0, s.y0, s.x1, s.y1,
                              std::max(0.55f, s.w0 * 0.55f), std::max(0.45f, s.w1 * 0.55f),
                              255.f, 116.f, 28.f, 0.85f, true);
            } else if (stage == 2) {
                drawCrackLine(hox, hoy, s.x0, s.y0, s.x1, s.y1,
                              std::max(0.65f, s.w0 * 0.72f), std::max(0.5f, s.w1 * 0.72f),
                              255.f, 92.f, 18.f, 0.92f, true);
                drawCrackLine(hox, hoy, s.x0, s.y0, s.x1, s.y1,
                              std::max(0.45f, s.w0 * 0.40f), std::max(0.4f, s.w1 * 0.40f),
                              255.f, 232.f, 152.f, 0.92f, true);
            }
        }
    };

    for (int stage = 0; stage < 3; ++stage) {
        paintStage(stage, baseSegs, stage == 0 ? 0.85f : stage == 1 ? 1.05f : 1.20f);
        if (stage >= 1) paintStage(stage, midSegs, stage == 1 ? 0.88f : 1.08f);
        if (stage >= 2) paintStage(stage, critSegs, 1.0f);

        // Small crisp central impact spall pit.
        int ox = stage * kRockTileStride + kRockTileExtrude;
        int oy = kRockTileExtrude;
        float pitR = 2.5f + float(stage) * 1.4f;
        for (int dy = -6; dy <= 6; ++dy) {
            for (int dx = -6; dx <= 6; ++dx) {
                float d = std::hypot(float(dx), float(dy));
                if (d <= pitR) {
                    plot(ox, oy, 62 + dx, 64 + dy, 8.f, 12.f, 20.f, 0.95f, false);
                } else if (d <= pitR + 1.0f && (dx + dy) > 0) {
                    plot(ox, oy, 62 + dx, 64 + dy, 196.f, 220.f, 250.f, 0.55f, false);
                }
            }
        }
        ExtrudeCell(px, kCrackAtlasW, ox, oy, kRockTileSize, kRockTileExtrude);
    }
    for (int h = 0; h < 2; ++h) {
        int hox = h * kRockTileStride + kRockTileExtrude;
        int hoy = kRockTileStride + kRockTileExtrude;
        ExtrudeCell(px, kCrackAtlasW, hox, hoy, kRockTileSize, kRockTileExtrude);
    }

    auto tex = xx::LoadTexture(px.data(), kCrackAtlasW, kCrackAtlasH, xx::TextureFormat::RGBA8);
    tex.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
    return tex;
}

} // namespace

void View::RebuildLightLut() {
    // The first solid cell is fully lit. At the selected depth light reaches zero.
    int const maxD = lightRange * 3;
    lightLut.fill(0.f);
    for (int d = 3; d < maxD; ++d) {
        lightLut[d] = std::pow(float(maxD - d) / float(maxD - 3), 1.55f);
    }
}

RGBA8 View::DeepCoreColor() const {
    return lightingEnabled ? kPitchBlack : kUnlitRock;
}

uint64_t View::StyleSignature() const {
    return (uint64_t(lightingEnabled ? 1u : 0u) << 16)
        | (uint64_t(weatheringEnabled ? 1u : 0u) << 17)
        | uint64_t(lightRange);
}

void View::SetLighting(bool enabled, int range) {
    range = std::clamp(range, MinLightRange, MaxLightRange);
    bool rangeChanged = (range != lightRange);
    if (enabled != lightingEnabled || rangeChanged) damagedTileColors.clear();
    lightingEnabled = enabled;
    lightRange = range;
    if (rangeChanged) RebuildLightLut();
}

void View::SetWeathering(bool enabled) {
    if (enabled != weatheringEnabled) damagedTileColors.clear();
    weatheringEnabled = enabled;
}

void View::SetSkyLayers(bool nebulaEnabled, bool farEnabled, bool nearEnabled, bool legacy) {
    skyNebulaEnabled = nebulaEnabled;
    skyFarEnabled = farEnabled;
    skyNearEnabled = nearEnabled;
    skyLegacy = legacy;
}

void View::EnsureFracturePlans(int shardCount) {
    int clamped = std::clamp(shardCount, Ship::MinFractureShards, Ship::MaxFractureShards);
    if (fracturePlans.requestedShards == clamped && fracturePlanVertBuf && fractureShardMetaBuf) return;

    fracturePlans = BuildFracturePlans(clamped);
    xx::DX12Buffer nextVerts;
    nextVerts.Init(UINT(fracturePlans.verts.size() * sizeof(FracturePlanVert)));
    nextVerts.Upload(fracturePlans.verts.data(), UINT(fracturePlans.verts.size() * sizeof(FracturePlanVert)));
    fracturePlanVertBuf = std::move(nextVerts);

    xx::DX12Buffer nextMetas;
    nextMetas.Init(UINT(fracturePlans.shards.size() * sizeof(FractureShardMeta)));
    nextMetas.Upload(fracturePlans.shards.data(), UINT(fracturePlans.shards.size() * sizeof(FractureShardMeta)));
    fractureShardMetaBuf = std::move(nextMetas);

    tileShardPipe.SetVertexBuffer(fracturePlanVertBuf, UINT(sizeof(FracturePlanVert)));
    tileShardPipe.SetBuffer(1, fractureShardMetaBuf);

    xx::CoutN("terraex2 fracture plans rebuilt: shards=", clamped,
              " plans=", Ship::FracturePlanCount,
              " totalShards=", fracturePlans.shards.size(),
              " totalVerts=", fracturePlans.verts.size(),
              " area=[", fracturePlans.minPlanArea, ", ", fracturePlans.maxPlanArea, "]",
              " buildMs=", fracturePlans.buildMs);
}

void View::Init(RGBA8 bgColor) {
    clearColor = bgColor;
    auto nebulaPixels = MakeNebulaPixels();
    std::vector<SkyStarInstance> legacyFarStars;
    std::vector<SkyStarInstance> stars;
    {
        auto legacyPx = nebulaPixels;
        AddFarStars(legacyPx, legacyFarStars);
        skyFar = LoadSkyTexture(legacyPx);
    }
    skyNear = CreateStarfieldNear(stars);
    skyStarCount = uint32_t(stars.size());
    if (!stars.empty()) {
        UINT bytes = UINT(stars.size() * sizeof(SkyStarInstance));
        skyStarBuf.Init(bytes);
        skyStarBuf.Upload(stars.data(), bytes);
    }
    skyStarPipe.Init(
        starfield_vs, starfield_ps,
        {
            xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
            xx::DX12Binding::SRV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        });
    craftTex = CreateMinerTexture();
    vfxAtlas = CreateVfxAtlas();
    rockDetailAtlas = CreateRockDetailAtlas();
    crackAtlas = CreateCrackAtlas();
    rockDetailPipe.Init(
        rock_detail_vs, rock_detail_ps,
        {
            xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_ALL),
            xx::DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
            xx::DX12Binding::Texture(1, D3D12_SHADER_VISIBILITY_PIXEL),
        });
    tileShardPipe.Init(
        tile_shard_vs, tile_shard_ps,
        {
            xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_ALL),
            xx::DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
            xx::DX12Binding::SRV(1, D3D12_SHADER_VISIBILITY_VERTEX),
        },
        {
            // Slot 0: static pre-uploaded convex Voronoi plan geometry
            {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0,  false},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 8,  false},
            {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT,       0, 16, false},
            {"TEXCOORD", 2, DXGI_FORMAT_R32_UINT,           0, 24, false},
            // Slot 1: per-tile instance attributes (1 instance = 1 shattered tile)
            {"TEXCOORD", 3, DXGI_FORMAT_R32G32_FLOAT,       1, 0,  true, 1},
            {"TEXCOORD", 4, DXGI_FORMAT_R32G32_FLOAT,       1, 8,  true, 1},
            {"TEXCOORD", 5, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, true, 1},
            {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, true, 1},
            {"TEXCOORD", 6, DXGI_FORMAT_R32G32_UINT,        1, 48, true, 1},
            {"TEXCOORD", 7, DXGI_FORMAT_R32G32_FLOAT,       1, 56, true, 1},
        },
        UINT(sizeof(FracturePlanVert)), UINT(sizeof(TileShardInstance)));
    for (auto& bucket : tileShardBuckets) bucket.reserve(16);
    EnsureFracturePlans(Ship::DefaultFractureShards);
    gpuParticles.Init(&vfxAtlas);
    starPanFarX = starPanFarY = 0.0;
    starPanNearX = starPanNearY = 0.0;
    hasPrevCam = false;
    RebuildLightLut();

    scratchPixels.fill(kTransparent);

    // Pre-allocate the entire GPU texture pool once at startup -> zero runtime CreateCommittedResource stalls.
    // The rock preview is pixel-art at high zoom. Nearest filtering keeps each
    // baked world cell as a crisp block; all RGB inputs remain world anchored.
    pool.clear();
    pool.resize(PoolSize);
    for (auto& slot : pool) {
        slot.tex = xx::LoadTexture(scratchPixels.data(), Terrain::ChunkSize, Terrain::ChunkSize, xx::TextureFormat::RGBA8);
        slot.tex.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
        slot.key = ~0ULL;
        slot.signature = 0;
        slot.lastUsedFrame = 0;
    }

    for (auto& fb : fallbackSlots) {
        fb.signature = 0;
        fb.flatSignature = 0;
        fb.empty = true;
        fb.deepFull = false;
    }

    keyToSlot.clear();
    keyToSlot.reserve(PoolSize * 2);
    visibleCells.reserve(512);
    missingBatch.reserve(512);
    drawList.reserve(512);
    frameCounter = 0;
}

void View::Reset() {
    damagedTileColors.clear();
    gpuParticles.Reset();
    gpuFrame.spawnFog.clear();
    gpuFrame.spawnSolid.clear();
    gpuFrame.clearPending = true;
    for (auto& s : pool) {
        s.key = ~0ULL;
        s.signature = 0;
        s.lastUsedFrame = 0;
    }
    for (auto& fb : fallbackSlots) {
        fb.signature = 0;
        fb.flatSignature = 0;
        fb.empty = true;
        fb.deepFull = false;
    }
    keyToSlot.clear();
    drawList.clear();
}

int View::AcquireSlot(uint64_t key) {
    auto it = keyToSlot.find(key);
    if (it != keyToSlot.end()) {
        pool[it->second].lastUsedFrame = frameCounter;
        return it->second;
    }
    int victim = -1;
    uint64_t oldest = ~0ULL;
    for (int i = 0; i < int(pool.size()); ++i) {
        if (pool[i].lastUsedFrame < oldest) {
            oldest = pool[i].lastUsedFrame;
            victim = i;
            if (oldest == 0) break;
        }
    }
    if (victim < 0 || pool[victim].lastUsedFrame == frameCounter) return -1;
    if (pool[victim].key != ~0ULL) keyToSlot.erase(pool[victim].key);
    pool[victim].key = key;
    pool[victim].signature = 0;
    pool[victim].lastUsedFrame = frameCounter;
    keyToSlot.emplace(key, victim);
    return victim;
}

void View::BakePixels(xx::Texture& tex, Terrain::Chunk const* grid[3][3], int lod, int cx, int cy) {
    constexpr int S = Terrain::ChunkSize; // 128
    if (!lightingEnabled && !weatheringEnabled) {
        BakeFlatPixels(tex, grid[1][1]);
        return;
    }

    uint32_t cellStep = uint32_t(Terrain::CellSize(lod));
    uint32_t baseX = uint32_t(cx * S);
    uint32_t baseY = uint32_t(cy * S);

    // Fast path: unlit weathered interior chunk surrounded completely by full rock -> skip Chamfer scan.
    if (!lightingEnabled && weatheringEnabled) {
        bool allFull = true;
        for (int gy = 0; gy < 3 && allFull; ++gy)
            for (int gx = 0; gx < 3; ++gx)
                if (!grid[gy][gx] || grid[gy][gx]->kind != Terrain::Kind::Full) { allFull = false; break; }
        if (allFull) {
            for (int y = 0; y < S; ++y) {
                RGBA8* dstRow = scratchPixels.data() + size_t(y) * S;
                for (int x = 0; x < S; ++x) {
                    dstRow[x] = ShadeRock(baseX + x, baseY + y, cellStep, true, nullptr, 1.f);
                }
            }
            tex.texture.Upload(scratchPixels.data(), S * 4, 0);
            return;
        }
    }

    int pad = lightingEnabled ? std::clamp(lightRange, MinLightRange, MaxLightRange) : 5;
    if (weatheringEnabled && pad < 5) pad = 5;
    uint8_t maxD = lightingEnabled ? uint8_t(std::clamp(lightRange, MinLightRange, MaxLightRange) * 3) : uint8_t(18);
    int W = S + 2 * pad;

    // 1. Unpack 3x3 chunk neighborhood into compact L1-resident distance buffer.
    for (int r = 0; r < W; ++r) {
        int gy = 1, ly = r - pad;
        if (ly < 0) { gy = 0; ly += S; }
        else if (ly >= S) { gy = 2; ly -= S; }

        uint8_t* row = distBuf.data() + size_t(r) * W;
        uint64_t leftHi = ChunkRowWord(grid[gy][0], ly, 1);
        uint64_t midLo = ChunkRowWord(grid[gy][1], ly, 0);
        uint64_t midHi = ChunkRowWord(grid[gy][1], ly, 1);
        uint64_t rightLo = ChunkRowWord(grid[gy][2], ly, 0);

        UnpackBits(row, (pad < 64) ? (leftHi >> (64 - pad)) : leftHi, pad, maxD);
        UnpackBits(row + pad, midLo, 64, maxD);
        UnpackBits(row + pad + 64, midHi, 64, maxD);
        UnpackBits(row + pad + S, rightLo, pad, maxD);
    }

    // 2. Two-pass Chamfer 3-4 distance-to-air transform (approximate Euclidean, exact across chunk seams).
    {
        uint8_t* row0 = distBuf.data();
        for (int c = 1; c < W; ++c) {
            if (uint8_t v = row0[c]) {
                int cand = int(row0[c - 1]) + 3;
                if (cand < v) row0[c] = uint8_t(cand);
            }
        }
        for (int r = 1; r < W; ++r) {
            uint8_t* prev = distBuf.data() + size_t(r - 1) * W;
            uint8_t* row = prev + W;
            if (uint8_t v = row[0]) {
                int best = std::min(int(v), std::min(int(prev[0]) + 3, int(prev[1]) + 4));
                row[0] = uint8_t(best);
            }
            for (int c = 1; c < W - 1; ++c) {
                if (uint8_t v = row[c]) {
                    int best = v;
                    int a = int(row[c - 1]) + 3;
                    int b = int(prev[c]) + 3;
                    int d1 = int(prev[c - 1]) + 4;
                    int d2 = int(prev[c + 1]) + 4;
                    if (a < best) best = a;
                    if (b < best) best = b;
                    if (d1 < best) best = d1;
                    if (d2 < best) best = d2;
                    row[c] = uint8_t(best);
                }
            }
            if (uint8_t v = row[W - 1]) {
                int best = std::min(int(v), std::min(int(row[W - 2]) + 3, std::min(int(prev[W - 1]) + 3, int(prev[W - 2]) + 4)));
                row[W - 1] = uint8_t(best);
            }
        }
    }
    {
        uint8_t* rowLast = distBuf.data() + size_t(W - 1) * W;
        for (int c = W - 2; c >= 0; --c) {
            if (uint8_t v = rowLast[c]) {
                int cand = int(rowLast[c + 1]) + 3;
                if (cand < v) rowLast[c] = uint8_t(cand);
            }
        }
        for (int r = W - 2; r >= pad; --r) {
            uint8_t* row = distBuf.data() + size_t(r) * W;
            uint8_t* next = row + W;
            if (uint8_t v = row[W - 1]) {
                int best = std::min(int(v), std::min(int(next[W - 1]) + 3, int(next[W - 2]) + 4));
                row[W - 1] = uint8_t(best);
            }
            for (int c = W - 2; c >= 1; --c) {
                if (uint8_t v = row[c]) {
                    int best = v;
                    int a = int(row[c + 1]) + 3;
                    int b = int(next[c]) + 3;
                    int d1 = int(next[c - 1]) + 4;
                    int d2 = int(next[c + 1]) + 4;
                    if (a < best) best = a;
                    if (b < best) best = b;
                    if (d1 < best) best = d1;
                    if (d2 < best) best = d2;
                    row[c] = uint8_t(best);
                }
            }
            if (uint8_t v = row[0]) {
                int best = std::min(int(v), std::min(int(row[1]) + 3, std::min(int(next[0]) + 3, int(next[1]) + 4)));
                row[0] = uint8_t(best);
            }
        }
    }

    // 3. Apply the same depth falloff with or without the weathered bevel.
    auto const& offsets = BevelOffsets();
    for (int y = 0; y < S; ++y) {
        uint8_t const* srcRow = distBuf.data() + size_t(y + pad) * W + pad;
        RGBA8* dstRow = scratchPixels.data() + size_t(y) * S;
        for (int x = 0; x < S; ++x) {
            uint8_t d = srcRow[x];
            if (d == 0) {
                dstRow[x] = kTransparent;
                continue;
            }
            if (lightingEnabled && d >= maxD) {
                dstRow[x] = kPitchBlack;
                continue;
            }

            BevelOffset const* hit = nullptr;
            if (weatheringEnabled && d <= 14) {
                uint8_t const* centerPtr = srcRow + x;
                for (auto const& o : offsets) {
                    if (centerPtr[int(o.dy) * W + int(o.dx)] == 0) {
                        hit = &o;
                        break;
                    }
                }
            }
            dstRow[x] = ShadeRock(baseX + x, baseY + y, cellStep, weatheringEnabled, hit, lightingEnabled ? lightLut[d] : 1.f);
        }
    }
    tex.texture.Upload(scratchPixels.data(), S * 4, 0);
}

void View::BakeFlatPixels(xx::Texture& tex, Terrain::Chunk const* center) {
    constexpr int S = Terrain::ChunkSize;
    RGBA8 solid = DeepCoreColor();
    if (!center || center->kind == Terrain::Kind::Empty) {
        scratchPixels.fill(kTransparent);
    } else if (center->kind == Terrain::Kind::Full) {
        scratchPixels.fill(solid);
    } else {
        auto const& bits = *center->bits;
        for (int y = 0; y < S; ++y) {
            RGBA8* dstRow = scratchPixels.data() + size_t(y) * S;
            for (int half = 0; half < 2; ++half) {
                uint64_t w = bits[size_t(y) * 2 + half];
                RGBA8* dst = dstRow + half * 64;
                if (!w) {
                    std::fill_n(dst, 64, kTransparent);
                } else if (w == ~0ULL) {
                    std::fill_n(dst, 64, solid);
                } else {
                    for (int i = 0; i < 64; ++i)
                        dst[i] = ((w >> i) & 1ULL) ? solid : kTransparent;
                }
            }
        }
    }
    tex.texture.Upload(scratchPixels.data(), S * 4, 0);
}

void View::EnsureFallback(Terrain& world, bool bakeShaded) {
    constexpr int lod = Terrain::FallbackLod;
    uint64_t styleSig = StyleSignature();
    uint64_t flatStyle = lightingEnabled ? 0x9e3779b97f4a7c15ULL : 0x517cc1b727220a95ULL;
    for (int cy = 0; cy < FallbackGrid; ++cy) {
        for (int cx = 0; cx < FallbackGrid; ++cx) {
            auto& fb = fallbackSlots[size_t(cy) * FallbackGrid + cx];
            Terrain::Chunk const* center = world.FindChunk(lod, cx, cy);
            if (!center || center->kind == Terrain::Kind::Empty) {
                fb.empty = true;
                fb.deepFull = false;
                fb.signature = 0;
                fb.flatSignature = 0;
                continue;
            }
            Terrain::Chunk const* grid[3][3]{};
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    grid[dy + 1][dx + 1] = (dx == 0 && dy == 0) ? center : world.FindChunk(lod, cx + dx, cy + dy);

            bool allFull = false;
            uint64_t sig = ComputeSignature(grid, styleSig, allFull);
            bool deepShortcut = allFull && (lightingEnabled || !weatheringEnabled);
            fb.empty = false;
            fb.deepFull = deepShortcut;
            if (deepShortcut) {
                fb.signature = sig;
                fb.flatSignature = 0;
                continue;
            }
            uint64_t flatSig = (center->revision ^ (uint64_t(center->kind) << 60) ^ flatStyle);
            if (!flatSig) flatSig = 1;
            bool needFlat = (fb.flatSignature != flatSig);
            bool needShaded = bakeShaded && (fb.signature != sig);
            if (needFlat || needShaded) {
                if (!fb.hasTex) {
                    fb.tex = xx::LoadTexture(scratchPixels.data(), Terrain::ChunkSize, Terrain::ChunkSize, xx::TextureFormat::RGBA8);
                    fb.tex.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
                    fb.flatTex = xx::LoadTexture(scratchPixels.data(), Terrain::ChunkSize, Terrain::ChunkSize, xx::TextureFormat::RGBA8);
                    fb.flatTex.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
                    fb.hasTex = true;
                }
                if (needFlat) {
                    BakeFlatPixels(fb.flatTex, center);
                    fb.flatSignature = flatSig;
                }
                if (needShaded) {
                    BakePixels(fb.tex, grid, lod, cx, cy);
                    fb.signature = sig;
                    ++bakedThisFrame;
                }
            }
        }
    }
}

void View::EmitFallback(int lod, int cx, int cy, float sx0, float sy0, float sw, float sh) {
    if (lod >= Terrain::FallbackLod) return;
    int d = Terrain::FallbackLod - lod;
    int acx = cx >> d;
    int acy = cy >> d;
    if (unsigned(acx) >= unsigned(FallbackGrid) || unsigned(acy) >= unsigned(FallbackGrid)) return;

    auto& fb = fallbackSlots[size_t(acy) * FallbackGrid + acx];
    if (fb.empty) return;
    ++visibleChunks;
    ++visibleFallback;

    auto white = xx::GameBase::instance->whiteTex.tex.pointer;
    if (fb.deepFull || !fb.hasTex) {
        drawList.push_back({white, {0, 0, 1, 1}, {sx0, sy0}, {sw, sh}, DeepCoreColor()});
        return;
    }

    uint16_t ux = 0, uy = 0, uw = 1;
    if (d <= Terrain::ChunkShift) {
        uw = uint16_t(Terrain::ChunkSize >> d);
        int mask = (1 << d) - 1;
        ux = uint16_t((cx & mask) * uw);
        uy = uint16_t((cy & mask) * uw);
    } else {
        int shift = d - Terrain::ChunkShift;
        ux = uint16_t((cx >> shift) & (Terrain::ChunkSize - 1));
        uy = uint16_t((cy >> shift) & (Terrain::ChunkSize - 1));
        uw = 1;
    }

    // Use rim-free smooth Linear flatTex (premultiplied alpha) so magnified fallback tiles never flash bright rim blocks.
    drawList.push_back({
        &fb.flatTex,
        {ux, uy, uw, uw},
        {sx0, sy0},
        {sw / float(uw), sh / float(uw)},
        xx::RGBA8_White
    });
}

void View::Prepare(Terrain& world, double camX, double camY, double scale, xx::XY window) {
    ++frameCounter;
    drawList.clear();
    detailDrawList.clear();
    visibleCells.clear();
    missingBatch.clear();
    visibleChunks = 0;
    visibleMixed = 0;
    visibleDeepFull = 0;
    visibleFallback = 0;
    bakedThisFrame = 0;

    // The sky follows window/UI display scaling like the rest of the scene and UI.
    double displayScale = std::max(0.1, double(xx::GameBase::instance ? xx::GameBase::instance->scale : 1.f));
    // Update scale-invariant starry sky parallax (smooth across all 24 LOD levels from 10.7B to 1px).
    if (hasPrevCam) {
        double avgScale = std::sqrt(std::max(1e-12, prevScale * scale));
        double dxPx = (camX - prevCamX) * avgScale;
        double dyPx = (camY - prevCamY) * avgScale;
        if (std::abs(dxPx) < 4000.0 && std::abs(dyPx) < 4000.0) {
            double panUnit = 1024.0 * displayScale;
            starPanFarX = Wrap01(starPanFarX + dxPx * (0.045 / panUnit));
            starPanFarY = Wrap01(starPanFarY + dyPx * (0.045 / panUnit));
            starPanNearX = Wrap01(starPanNearX + dxPx * (0.14 / panUnit));
            starPanNearY = Wrap01(starPanNearY + dyPx * (0.14 / panUnit));
        }
    }
    prevCamX = camX;
    prevCamY = camY;
    prevScale = scale;
    hasPrevCam = true;

    double logDrift = std::log2(std::max(scale, 1e-9)) * 0.004;
    skyScale = window / skyFar.size;
    skyTiling = window / (skyFar.size * float(displayScale));
    skyNearTiling = window / (skyNear.size * 0.85f * float(displayScale));
    skyOffFar = {float(Wrap01(starPanFarX + logDrift * 0.35)), float(Wrap01(starPanFarY - logDrift * 0.25))};
    skyOffNear = {float(Wrap01(starPanNearX - logDrift * 0.85)), float(Wrap01(starPanNearY + logDrift * 0.65))};

    // Keep native 1x terrain at LOD0. Using LOD1 at scale 1 makes every baked
    // texel cover a 2x2 screen block, which turns the contour into visible
    // stair steps. LOD0 still fits comfortably in the preallocated pool.
    int lod = 0;
    while (lod < Terrain::MaxLod && double(Terrain::ChunkWorldSize(lod)) * scale < 128.0) ++lod;
    activeLod = lod;

    EnsureFallback(world, lod == Terrain::FallbackLod);

    double chunkWorld = double(Terrain::ChunkWorldSize(lod));
    int nChunks = Terrain::ChunksPerAxis(lod);
    double left = camX - double(window.x) * 0.5 / scale;
    double top = camY - double(window.y) * 0.5 / scale;
    double right = camX + double(window.x) * 0.5 / scale;
    double bottom = camY + double(window.y) * 0.5 / scale;

    int cx0 = std::clamp(int(std::floor(left / chunkWorld)), 0, nChunks - 1);
    int cy0 = std::clamp(int(std::floor(top / chunkWorld)), 0, nChunks - 1);
    int cx1 = std::clamp(int(std::floor(right / chunkWorld)), 0, nChunks - 1);
    int cy1 = std::clamp(int(std::floor(bottom / chunkWorld)), 0, nChunks - 1);

    float halfW = window.x * 0.5f;
    float halfH = window.y * 0.5f;

    for (int cy = cy0; cy <= cy1; ++cy) {
        float sy0 = float(std::floor((double(cy) * chunkWorld - top) * scale));
        float sy1 = float(std::floor((double(cy + 1) * chunkWorld - top) * scale));
        float sh = sy1 - sy0;
        if (sh <= 0.f) continue;

        for (int cx = cx0; cx <= cx1; ++cx) {
            float sx0 = float(std::floor((double(cx) * chunkWorld - left) * scale));
            float sx1 = float(std::floor((double(cx + 1) * chunkWorld - left) * scale));
            float sw = sx1 - sx0;
            if (sw <= 0.f) continue;

            float dx = (sx0 + sw * 0.5f) - halfW;
            float dy = (sy0 + sh * 0.5f) - halfH;
            visibleCells.push_back({cx, cy, sx0, sy0, sw, sh, dx * dx + dy * dy});
        }
    }

    auto white = xx::GameBase::instance->whiteTex.tex.pointer;
    constexpr float invChunk = 1.f / float(Terrain::ChunkSize);
    RGBA8 deepColor = DeepCoreColor();
    uint64_t styleSig = StyleSignature();

    // Fast path for LOD == FallbackLod: draw straight from permanent fallbackSlots (0 LRU pressure).
    if (lod == Terrain::FallbackLod) {
        for (auto const& cell : visibleCells) {
            auto& fb = fallbackSlots[size_t(cell.cy) * FallbackGrid + cell.cx];
            if (fb.empty) continue;
            ++visibleChunks;
            if (fb.deepFull || !fb.hasTex) {
                ++visibleDeepFull;
                drawList.push_back({white, {0, 0, 1, 1}, {cell.sx0, cell.sy0}, {cell.sw, cell.sh}, deepColor});
            } else {
                ++visibleMixed;
                drawList.push_back({
                    &fb.tex,
                    {0, 0, uint16_t(Terrain::ChunkSize), uint16_t(Terrain::ChunkSize)},
                    {cell.sx0, cell.sy0},
                    {cell.sw * invChunk, cell.sh * invChunk},
                    xx::RGBA8_White
                });
            }
        }
        return;
    }

    // Center-first streaming priority so screen center sharpens first during rapid zoom/pan.
    std::sort(visibleCells.begin(), visibleCells.end(), [](VisibleCell const& a, VisibleCell const& b) {
        return a.dist2 < b.dist2;
    });

    // Pre-touch all visible already-cached GPU slots so LRU eviction never kicks a visible chunk.
    for (auto const& cell : visibleCells) {
        uint64_t key = ChunkKey{uint8_t(lod), cell.cx, cell.cy}.Pack();
        auto it = keyToSlot.find(key);
        if (it != keyToSlot.end()) pool[it->second].lastUsedFrame = frameCounter;
    }

    // Pass 1: collect bounded parallel generation batch (up to 32 unique chunks/frame -> < 0.35 ms across cores).
    constexpr size_t kMaxGenPerFrame = 32;
    auto pushMissing = [&](int mx, int my) {
        if (missingBatch.size() >= kMaxGenPerFrame) return;
        for (auto const& k : missingBatch)
            if (k.cx == mx && k.cy == my) return;
        missingBatch.push_back({uint8_t(lod), mx, my});
    };
    for (auto const& cell : visibleCells) {
        if (missingBatch.size() >= kMaxGenPerFrame) break;
        Terrain::Chunk const* center = world.TouchChunk(lod, cell.cx, cell.cy);
        if (!center) {
            pushMissing(cell.cx, cell.cy);
        } else if (center->kind == Terrain::Kind::Empty) {
            continue;
        }
        for (int dy = -1; dy <= 1 && missingBatch.size() < kMaxGenPerFrame; ++dy) {
            int ny = cell.cy + dy;
            if (unsigned(ny) >= unsigned(nChunks)) continue;
            for (int dx = -1; dx <= 1 && missingBatch.size() < kMaxGenPerFrame; ++dx) {
                if (dx == 0 && dy == 0) continue;
                int nx = cell.cx + dx;
                if (unsigned(nx) >= unsigned(nChunks)) continue;
                if (!world.TouchChunk(lod, nx, ny)) {
                    pushMissing(nx, ny);
                }
            }
        }
    }
    if (!missingBatch.empty()) {
        world.GenerateBatch(missingBatch);
    }

    // Pass 2: emit draw list with zero-latency modified re-bake, bounded cold bakes, and instant fallback.
    constexpr int kMaxColdBakesPerFrame = 24;
    int coldBaked = 0;

    for (auto const& cell : visibleCells) {
        Terrain::Chunk const* center = world.TouchChunk(lod, cell.cx, cell.cy);
        if (!center) {
            EmitFallback(lod, cell.cx, cell.cy, cell.sx0, cell.sy0, cell.sw, cell.sh);
            continue;
        }
        if (center->kind == Terrain::Kind::Empty) continue;

        Terrain::Chunk const* grid[3][3]{};
        bool neighborsReady = true;
        for (int dy = -1; dy <= 1 && neighborsReady; ++dy) {
            int ny = cell.cy + dy;
            for (int dx = -1; dx <= 1; ++dx) {
                int nx = cell.cx + dx;
                if (dx == 0 && dy == 0) {
                    grid[1][1] = center;
                } else if (unsigned(nx) < unsigned(nChunks) && unsigned(ny) < unsigned(nChunks)) {
                    Terrain::Chunk const* nb = world.TouchChunk(lod, nx, ny);
                    if (!nb) { neighborsReady = false; break; }
                    grid[dy + 1][dx + 1] = nb;
                }
            }
        }
        if (!neighborsReady) {
            EmitFallback(lod, cell.cx, cell.cy, cell.sx0, cell.sy0, cell.sw, cell.sh);
            continue;
        }

        bool allFull = false;
        uint64_t sig = ComputeSignature(grid, styleSig, allFull);
        if (allFull && (lightingEnabled || !weatheringEnabled)) {
            ++visibleChunks;
            ++visibleDeepFull;
            drawList.push_back({white, {0, 0, 1, 1}, {cell.sx0, cell.sy0}, {cell.sw, cell.sh}, deepColor});
            continue;
        }

        uint64_t key = ChunkKey{uint8_t(lod), cell.cx, cell.cy}.Pack();
        auto it = keyToSlot.find(key);
        int slotIdx = -1;
        if (it != keyToSlot.end()) {
            slotIdx = it->second;
            auto& slot = pool[slotIdx];
            slot.lastUsedFrame = frameCounter;
            if (slot.signature != sig) {
                BakePixels(slot.tex, grid, lod, cell.cx, cell.cy);
                slot.signature = sig;
                ++bakedThisFrame;
            }
        } else {
            if (coldBaked >= kMaxColdBakesPerFrame) {
                EmitFallback(lod, cell.cx, cell.cy, cell.sx0, cell.sy0, cell.sw, cell.sh);
                continue;
            }
            slotIdx = AcquireSlot(key);
            if (slotIdx < 0) {
                EmitFallback(lod, cell.cx, cell.cy, cell.sx0, cell.sy0, cell.sw, cell.sh);
                continue;
            }
            auto& slot = pool[slotIdx];
            BakePixels(slot.tex, grid, lod, cell.cx, cell.cy);
            slot.signature = sig;
            ++coldBaked;
            ++bakedThisFrame;
        }

        ++visibleChunks;
        ++visibleMixed;
        float tilePx = cell.sw * invChunk;
        if (tilePx >= 10.f) {
            detailDrawList.push_back({
                &pool[slotIdx].tex,
                cell.sx0, cell.sy0, cell.sw, cell.sh,
                uint32_t(cell.cx * Terrain::ChunkSize),
                uint32_t(cell.cy * Terrain::ChunkSize),
                tilePx
            });
        } else {
            drawList.push_back({
                &pool[slotIdx].tex,
                {0, 0, uint16_t(Terrain::ChunkSize), uint16_t(Terrain::ChunkSize)},
                {cell.sx0, cell.sy0},
                {tilePx, cell.sh * invChunk},
                xx::RGBA8_White
            });
        }
    }
}

void View::PrepareShip(Terrain& world, Ship& ship, Ship::Pose pose, double camX, double camY, double scale, xx::XY window,
                       bool showOverlay, Ship::ParticleMode particleMode, uint32_t simSteps) {
    using P = Ship::Particle;
    crackBack.clear();
    for (auto& bucket : tileShardBuckets) bucket.clear();
    vfxBack.clear();
    vfxFront.clear();
    vfxEmissive.clear();
    vfxHaze.clear();
    shipMotes.clear();
    shipLights.clear();
    shipRings.clear();
    overlayQuads.clear();
    hasShipQuad = false;
    fxHdrActive = xx::DXGetOutputInfo().hdrActive;
    // In HDR mode emissive front quads split into vfxEmissive so Draw() can apply kHdrEmissiveGain.
    // In SDR they stay in vfxFront to preserve the exact original batch and draw order.
    auto& vfxHot = fxHdrActive ? vfxEmissive : vfxFront;

    auto toScreen = [&](Vec2d p) -> xx::XY {
        return {
            float((p.x - camX) * scale + double(window.x) * 0.5),
            float((p.y - camY) * scale + double(window.y) * 0.5)
        };
    };
    // Fixed-pixel screen-space details (overlays, min thickness, caps, beacon) follow UI/display scaling.
    float uiScale = std::max(0.1f, float(xx::GameBase::instance ? xx::GameBase::instance->scale : 1.f));

    Vec2d dirD = pose.Forward();
    xx::XY dir{float(dirD.x), float(dirD.y)};
    xx::XY center = toScreen(pose.position);
    float s = float(scale * ship.sizeScale); // pixels per normalized rig unit
    float shipPxLen = float(ship.LengthCells() * scale);

    auto const& vpTop = ship.ActiveVfxParams();
    this->particleMode = particleMode;
    gpuFrameActive = (particleMode == Ship::ParticleMode::GpuQuarterRt);
    gpuFrame.hdrFxGain = fxHdrActive ? kHdrEmissiveGain : 1.f;
    if (gpuFrameActive) {
        gpuFrame.mode = particleMode;
        gpuFrame.camX = camX;
        gpuFrame.camY = camY;
        gpuFrame.scale = scale;
        gpuFrame.winW = uint32_t(std::max(1.f, std::round(window.x)));
        gpuFrame.winH = uint32_t(std::max(1.f, std::round(window.y)));
        gpuFrame.simSteps = simSteps;
        gpuFrame.timeScale = float(std::clamp(ship.fracturePlaySpeed, Ship::MinFracturePlaySpeed, Ship::MaxFracturePlaySpeed));
        gpuFrame.displayScale = uiScale;
        gpuFrame.fogGrowMul = std::clamp(vpTop.fogScale, 0.35f, 3.0f);
        gpuFrame.fogAlpha = vpTop.fogAlpha;
        gpuFrame.fogFrontAlpha = vpTop.fogFrontAlpha;
        gpuFrame.allowEmit = (shipPxLen >= 3.0f * uiScale);
        if (ship.gpuParticlesClearPending) {
            gpuFrame.clearPending = true;
            ship.gpuParticlesClearPending = false;
        }
        if (!ship.pendingGpuFog.empty()) {
            gpuFrame.spawnFog.insert(gpuFrame.spawnFog.end(), ship.pendingGpuFog.begin(), ship.pendingGpuFog.end());
            ship.pendingGpuFog.clear();
        }
        if (!ship.pendingGpuSolid.empty()) {
            gpuFrame.spawnSolid.insert(gpuFrame.spawnSolid.end(), ship.pendingGpuSolid.begin(), ship.pendingGpuSolid.end());
            ship.pendingGpuSolid.clear();
        }
    } else {
        gpuFrame.spawnFog.clear();
        gpuFrame.spawnSolid.clear();
        ship.pendingGpuFog.clear();
        ship.pendingGpuSolid.clear();
        if (ship.gpuParticlesClearPending) {
            gpuFrame.clearPending = true;
            ship.gpuParticlesClearPending = false;
        }
    }

    // When zoomed way out across the 1.07B map, show a clean beacon glow at the ship's position.
    if (shipPxLen < 3.0f * uiScale) {
        float margin = 32.f * uiScale;
        if (center.x >= -margin && center.x <= window.x + margin && center.y >= -margin && center.y <= window.y + margin) {
            shipLights.push_back({center, 14.f * uiScale, {78, 196, 255, 190}, 1.5f});
            float beacon = 4.f * uiScale;
            PushSolidMote(shipMotes, center, {beacon, beacon}, 0xe6fbff_rgb, 0.f);
        }
        return;
    }

    // 1. Damaged rock tile fracture overlays (micro-shake + progressive cracks + molten drill heat).
    auto sampleExactTileColor = [&](int lod, int64_t tx, int64_t ty) -> RGBA8 {
        if (!lightingEnabled && !weatheringEnabled) {
            return DeepCoreColor();
        }
        int d = lightingEnabled ? FractureLightDistance(world, lod, tx, ty, lightRange) : 0;
        if (lightingEnabled && d >= lightRange * 3) return kPitchBlack;
        BevelOffset const* hit = nullptr;
        if (weatheringEnabled && d <= 14) {
            for (auto const& o : BevelOffsets()) {
                if (!world.IsSolidAt(lod, tx + o.dx, ty + o.dy)) {
                    hit = &o;
                    break;
                }
            }
        }
        return ShadeRock(uint32_t(tx), uint32_t(ty), uint32_t(Terrain::CellSize(lod)), weatheringEnabled,
                         hit, lightingEnabled ? lightLut[d] : 1.f);
    };

    if (damagedTileColors.size() > 2048) damagedTileColors.clear();
    bool cacheColors = (ship.vfxStyle == Ship::VfxStyle::Fracture);

    constexpr xx::XY kShakeOffsets[Ship::hitInterval]{{-1.f, 0.f}, {1.f, -1.f}, {1.f, 0.f}, {0.f, 1.f}, {-1.f, -0.5f}};
    int const crackHoldTicks = ship.CrackHoldTicks();
    int const crackFadeTicks = ship.CrackFadeTicks();
    int hotTileGlows = 0;
    for (auto const& [key, d] : ship.damagedTiles) {
        if (cacheColors && damagedTileColors.find(key) == damagedTileColors.end()) {
            damagedTileColors.emplace(key, sampleExactTileColor(d.lod, d.tx, d.ty));
        }
        double cellStep = double(Terrain::CellSize(d.lod));
        xx::XY pos = toScreen({(double(d.tx) + 0.5) * cellStep, (double(d.ty) + 0.5) * cellStep});
        float cull = 48.f * uiScale;
        if (pos.x < -cull || pos.x > window.x + cull || pos.y < -cull || pos.y > window.y + cull) continue;

        float tilePx = float(cellStep * scale);
        // Keep fractures strictly bound to the tile size.
        float drawPx = tilePx;
        if (drawPx < 2.0f * uiScale) continue;

        int age = ship.ticks - d.lastHitTick;
        float fade = 1.f;
        if (age > crackHoldTicks) {
            float t = std::clamp(float(age - crackHoldTicks) / float(crackFadeTicks), 0.f, 1.f);
            // Smoothstep fade-out so cracks dissolve seamlessly to zero before removal.
            fade = 1.f - t * t * (3.f - 2.f * t);
        }
        if (fade <= 0.002f) continue;

        if (age >= 0 && age < Ship::hitInterval) {
            float amp = std::clamp(drawPx * 0.025f, 0.5f * uiScale, 2.5f * uiScale);
            pos += kShakeOffsets[age] * amp;
        }

        float ratio = std::clamp(float(d.damage) / float(std::max<uint16_t>(1, d.maxHp)), 0.f, 1.f);
        int stage = (ratio < 1.f / 3.f) ? 0 : (ratio < 2.f / 3.f ? 1 : 2);
        // Deterministic quarter-turn orientation per tile so adjacent cracks look organic.
        float rot = float(((d.tx * 73856093LL) ^ (d.ty * 19349663LL)) & 3) * 1.5707963f;
        RGBA8 crackTint{
            uint8_t(std::clamp(int(225.f + 30.f * d.heat), 0, 255)),
            uint8_t(std::clamp(int(215.f + 35.f * d.heat), 0, 255)),
            uint8_t(std::clamp(int(230.f - 45.f * d.heat), 0, 255)),
            255
        };
        // Smooth opacity & crossfade driven by exact damage/maxHp ratio so high-HP tiles progress visibly.
        float crackVis = 0.50f + 0.50f * ratio;
        float stageFade = fade * crackVis;
        float crackScale = drawPx / float(kRockTileSize);
        crackBack.emplace_back().Fill(kUvCrackHi[stage], pos, crackScale, rot, xx::Premultiply(crackTint, stageFade));
        if (stage < 2) {
            float nextEdge = float(stage + 1) / 3.f;
            float blend = std::clamp((ratio - (nextEdge - 0.14f)) / 0.14f, 0.f, 1.f);
            blend = blend * blend * (3.f - 2.f * blend);
            if (blend > 0.01f) {
                crackBack.emplace_back().Fill(kUvCrackHi[stage + 1], pos, crackScale, rot, xx::Premultiply(crackTint, stageFade * blend));
            }
        }
        float heatScale = std::clamp((ratio - 0.25f) / 0.75f, 0.f, 1.f);
        if (stage >= 1 && d.heat > 0.02f && heatScale > 0.01f) {
            uint8_t h = uint8_t(std::clamp(int(d.heat * fade * heatScale * 255.f), 0, 255));
            if (h > 0) crackBack.emplace_back().Fill(kUvCrackHeatHi[stage - 1], pos, crackScale, rot, {h, h, h, h});
        }

        if (d.heat > 0.25f && hotTileGlows < 16 && shipLights.size() < 64) {
            uint8_t ga = uint8_t(std::clamp(int(d.heat * fade * 88.f), 0, 255));
            if (ga > 0) {
                shipLights.push_back({pos, drawPx * 1.10f, {255, 128, 36, ga}, 1.05f});
                ++hotTileGlows;
            }
        }
    }

    auto const& vp = ship.ActiveVfxParams();
    float sparkMul = std::clamp(vp.sparkIntensity, 0.f, 1.5f);

    // 1b. GPU-instanced exact-area Voronoi polygon fracture plans (Fracture VFX style).
    fractureFrontRatio = float(std::clamp(ship.fractureFrontRatio, Ship::MinFractureFrontRatio, Ship::MaxFractureFrontRatio));
    fractureShardDrag = float(std::clamp(ship.fractureShardDrag, Ship::MinFractureShardDrag, Ship::MaxFractureShardDrag));
    if (ship.vfxStyle == Ship::VfxStyle::Fracture || !ship.tileFractures.empty()) {
        EnsureFracturePlans(ship.fractureShardCount);
    }
    if (!ship.tileFractures.empty()) {
        for (auto& tf : ship.tileFractures) {
            if (!tf.colorReady) {
                TileKey tkey{uint8_t(tf.lod), int32_t(tf.tx), int32_t(tf.ty)};
                RGBA8 c{};
                if (auto it = damagedTileColors.find(tkey); it != damagedTileColors.end()) {
                    c = it->second;
                    damagedTileColors.erase(it);
                } else {
                    c = sampleExactTileColor(tf.lod, tf.tx, tf.ty);
                }
                tf.baseR = c.r;
                tf.baseG = c.g;
                tf.baseB = c.b;
                tf.colorReady = true;
            }

            float tilePx = float(tf.cellStep * scale);
            if (tilePx < 1.5f * uiScale) continue;

            xx::XY tilePos = toScreen({double(tf.tx) * tf.cellStep, double(tf.ty) * tf.cellStep});
            float cullPad = tilePx * 4.5f;
            if (tilePos.x < -cullPad || tilePos.x > window.x + cullPad ||
                tilePos.y < -cullPad || tilePos.y > window.y + cullPad) continue;

            size_t pIdx = size_t(tf.planIndex) % Ship::FracturePlanCount;
            tileShardBuckets[pIdx].push_back({
                tilePos.x, tilePos.y,
                tf.impactDx, tf.impactDy,
                tilePx, tf.age, 1.0f / float(std::max(1, tf.maxLife)), tf.burstScale,
                float(tf.baseR) * (1.f / 255.f),
                float(tf.baseG) * (1.f / 255.f),
                float(tf.baseB) * (1.f / 255.f),
                std::clamp(tf.heat, 0.f, 1.5f),
                uint32_t(tf.tx), uint32_t(tf.ty),
                tf.seedPhase,
                float(std::clamp(ship.fractureShardOpacity, Ship::MinFractureShardOpacity, Ship::MaxFractureShardOpacity))
            });
        }
    }

    // Active drill-face friction glow when grinding rock (scaled by tile size, not ship size).
    if (ship.drillHeat > 0.05f && ship.vfxStyle != Ship::VfxStyle::Minimal && sparkMul > 0.01f) {
        float drillTilePx = float(double(Terrain::CellSize(ship.PhysLod())) * scale);
        if (drillTilePx >= 1.5f * uiScale) {
            xx::XY cPos = toScreen(ship.drillContactPos);
            bool isCrystal = (ship.vfxStyle == Ship::VfxStyle::Crystal);
            bool isSand = (ship.vfxStyle == Ship::VfxStyle::Sandstorm);
            uint8_t a1 = uint8_t(std::clamp(int(ship.drillHeat * (isSand ? 185.f : 155.f) * sparkMul), 0, 255));
            uint8_t a2 = uint8_t(std::clamp(int(ship.drillHeat * 185.f * sparkMul), 0, 255));
            if (isCrystal) {
                shipLights.push_back({cPos, drillTilePx * 1.75f, {64, 206, 255, a1}, 1.45f});
                shipLights.push_back({cPos, drillTilePx * 0.90f, {208, 248, 255, a2}, 1.35f});
            } else {
                shipLights.push_back({cPos, drillTilePx * (isSand ? 2.15f : 1.65f), {255, 134, 42, a1}, 1.45f});
                shipLights.push_back({cPos, drillTilePx * 0.90f, {255, 224, 140, a2}, 1.35f});
            }
        }
    }

    // 2. Shatter impact flashes (additive warm/cyan glows; toned down in Fracture mode to prevent shard whiteout).
    if (sparkMul > 0.01f) {
        float flashMul = (ship.vfxStyle == Ship::VfxStyle::Fracture) ? 0.28f : 1.0f;
        for (auto const& fl : ship.impactFlashes) {
            if (shipLights.size() >= 84) break;
            xx::XY pos = toScreen(fl.position);
            float cull = 128.f * uiScale;
            if (pos.x < -cull || pos.x > window.x + cull || pos.y < -cull || pos.y > window.y + cull) continue;
            float t = float(fl.life) / float(std::max(1, fl.maxLife));
            float rad = float(fl.radius * scale) * (0.65f + 0.55f * (1.f - t));
            if (rad < 2.f * uiScale) continue;
            uint8_t a = uint8_t(std::clamp(int(t * t * 220.f * sparkMul * flashMul), 0, 255));
            RGBA8 col = fl.hot ? RGBA8{255, 178, 86, a} : RGBA8{110, 228, 255, a};
            shipLights.push_back({pos, rad, col, 1.55f});
            if (fl.hot && t > 0.45f) {
                float starPx = rad * 0.68f * t;
                float sm = std::min(1.25f, sparkMul * flashMul);
                RGBA8 coreCol{ClampU8(255.f * t * sm), ClampU8(236.f * t * sm), ClampU8(175.f * t * sm), ClampU8(48.f * t * sm)};
                vfxHot.emplace_back().Fill(kUvStar, pos, starPx / 32.f, float(fl.life) * 0.2f, coreCol);
            }
        }
    }

    // 3. Expanding shatter shockwave rings (always visible except organic Sandstorm) + optional hull collision rings.
    if (ship.shockRingsEnabled && ship.vfxStyle != Ship::VfxStyle::Sandstorm && vp.shakeScale > 0.01f) {
        float ringAlphaMul = std::clamp(vp.shakeScale, 0.f, 1.4f);
        for (auto const& sr : ship.shockRings) {
            xx::XY pos = toScreen(sr.position);
            float r = float(sr.radius * scale);
            if (r < 2.f * uiScale || pos.x < -r || pos.x > window.x + r || pos.y < -r || pos.y > window.y + r) continue;
            float t = float(sr.life) / float(std::max(1, sr.maxLife));
            float thick = std::max(1.4f * uiScale, r * 0.16f * t);
            float inner = std::clamp(1.f - thick / r, 0.f, 0.99f);
            RGBA8 base = (sr.kind == 0) ? RGBA8{255, 206, 118, 255} : RGBA8{120, 236, 255, 255};
            base.a = ClampU8(t * 210.f * ringAlphaMul);
            shipRings.push_back({pos, r, inner, base});
        }
    }

    if (showOverlay) {
        auto addRing = [&](Vec2d worldCenter, double worldRadius, RGBA8 color, float thickPx = 2.2f) {
            float r = float(worldRadius * scale);
            if (r < uiScale) return;
            xx::XY pos = toScreen(worldCenter);
            float margin = 8.f * uiScale;
            if (pos.x < -r - margin || pos.x > window.x + r + margin || pos.y < -r - margin || pos.y > window.y + r + margin) return;
            shipRings.push_back({pos, r, std::clamp(1.f - thickPx * uiScale / r, 0.f, 0.99f), color});
        };
        auto addBoxOutline = [&](double wx0, double wy0, double wx1, double wy1, RGBA8 color, float t = 1.6f) {
            xx::XY p0 = toScreen({wx0, wy0});
            xx::XY p1 = toScreen({wx1, wy1});
            float w = p1.x - p0.x;
            float h = p1.y - p0.y;
            float cx = (p0.x + p1.x) * 0.5f;
            float cy = (p0.y + p1.y) * 0.5f;
            float th = t * uiScale;
            overlayQuads.emplace_back().Fill({0, 0, 1, 1}, {cx, p0.y}, {w, th}, 0.f, color);
            overlayQuads.emplace_back().Fill({0, 0, 1, 1}, {cx, p1.y}, {w, th}, 0.f, color);
            overlayQuads.emplace_back().Fill({0, 0, 1, 1}, {p0.x, cy}, {th, h}, 0.f, color);
            overlayQuads.emplace_back().Fill({0, 0, 1, 1}, {p1.x, cy}, {th, h}, 0.f, color);
        };

        auto const& rig = pose.BaseRig();
        int physLod = ship.PhysLod();
        double cellStep = double(Terrain::CellSize(physLod));
        auto cutters = rig.Cutters();
        Vec2d c0 = pose.position + cutters[0].center * ship.sizeScale;
        double r0 = cutters[0].radius * ship.sizeScale;
        Vec2d c1 = pose.position + cutters[1].center * ship.sizeScale;
        double r1 = cutters[1].radius * ship.sizeScale;
        double reachMargin = Ship::DrillReachMargin * ship.sizeScale;
        double reach0 = r0 + reachMargin;
        double reach1 = r1 + reachMargin;

        // Visible/nearby solid tile collision shapes at physLod:
        // - Green box: exact AABB used by Resolve() and Drill() (circle-vs-AABB)
        // - Magenta circle: inscribed r=0.5*step circle used by SweepCutterDistance()
        // - Yellow center dot: tile center reference
        // - Bright red: tile AABB currently overlapping a drill attack ring (r + DrillReachMargin)
        float cellPx = float(cellStep * scale);
        if (cellPx >= 10.f) {
            double halfW = double(window.x) * 0.5 / scale;
            double halfH = double(window.y) * 0.5 / scale;
            int64_t maxAxis = Terrain::MapSize / int64_t(Terrain::CellSize(physLod));
            int64_t tx0 = std::clamp(int64_t(std::floor((camX - halfW) / cellStep)) - 1, int64_t(0), maxAxis - 1);
            int64_t tx1 = std::clamp(int64_t(std::floor((camX + halfW) / cellStep)) + 1, int64_t(0), maxAxis - 1);
            int64_t ty0 = std::clamp(int64_t(std::floor((camY - halfH) / cellStep)) - 1, int64_t(0), maxAxis - 1);
            int64_t ty1 = std::clamp(int64_t(std::floor((camY + halfH) / cellStep)) + 1, int64_t(0), maxAxis - 1);
            // Focus the overlay around the ship when the visible tile span is large, but always
            // cover the whole ship footprint (about 50 LOD tiles long at max size) plus margin.
            int64_t shipSpan = int64_t(std::ceil(ship.LengthCells() / cellStep)) + 24;
            int64_t maxSpan = std::max<int64_t>(22, shipSpan);
            if ((tx1 - tx0) > maxSpan || (ty1 - ty0) > maxSpan) {
                int64_t stx = int64_t(std::floor(pose.position.x / cellStep));
                int64_t sty = int64_t(std::floor(pose.position.y / cellStep));
                int64_t halfSpan = maxSpan / 2;
                tx0 = std::max(tx0, stx - halfSpan);
                tx1 = std::min(tx1, stx + halfSpan);
                ty0 = std::max(ty0, sty - halfSpan);
                ty1 = std::min(ty1, sty + halfSpan);
            }
            auto circleHitsAabb = [](Vec2d c, double r, double bx0, double by0, double bx1, double by1) {
                double dx = c.x - std::clamp(c.x, bx0, bx1);
                double dy = c.y - std::clamp(c.y, by0, by1);
                return dx * dx + dy * dy <= r * r;
            };
            int drawnTiles = 0;
            // Large enough for the full focused tile window (75*75 = 5625) without truncation.
            constexpr int kMaxOverlayTiles = 8192;
            for (int64_t ty = ty0; ty <= ty1 && drawnTiles < kMaxOverlayTiles; ++ty) {
                for (int64_t tx = tx0; tx <= tx1 && drawnTiles < kMaxOverlayTiles; ++tx) {
                    if (!world.IsSolidAt(physLod, tx, ty)) continue;
                    double bx0 = double(tx) * cellStep;
                    double by0 = double(ty) * cellStep;
                    double bx1 = bx0 + cellStep;
                    double by1 = by0 + cellStep;
                    Vec2d tc{bx0 + 0.5 * cellStep, by0 + 0.5 * cellStep};
                    bool inDrillReach = circleHitsAabb(c0, reach0, bx0, by0, bx1, by1) ||
                                        circleHitsAabb(c1, reach1, bx0, by0, bx1, by1);

                    RGBA8 boxCol = inDrillReach ? RGBA8{255, 76, 76, 240} : RGBA8{86, 255, 148, 200};
                    RGBA8 ringCol = inDrillReach ? RGBA8{255, 108, 72, 235} : RGBA8{255, 118, 220, 195};
                    RGBA8 dotCol = inDrillReach ? RGBA8{255, 96, 96, 255} : RGBA8{255, 255, 176, 235};
                    addBoxOutline(bx0, by0, bx1, by1, boxCol, inDrillReach ? 2.4f : 1.5f);
                    addRing(tc, cellStep * 0.5, ringCol, inDrillReach ? 2.4f : 1.6f);
                    float dotSz = std::clamp(cellPx * 0.045f, 3.5f * uiScale, 7.0f * uiScale);
                    overlayQuads.emplace_back().Fill({0, 0, 1, 1}, toScreen(tc), {dotSz, dotSz}, 0.f, dotCol);
                    ++drawnTiles;
                }
            }
        }

        // Ship rear hull (cyan), front cutters (amber), and concentric Drill() reach (red, 1.15x cutter radius).
        for (auto const& c : std::span{rig.hull}.first<2>()) {
            addRing(pose.position + c.center * ship.sizeScale, c.radius * ship.sizeScale, 0x67dbff_rgb);
        }
        for (auto const& c : cutters) {
            double r = c.radius * ship.sizeScale;
            addRing(pose.position + c.center * ship.sizeScale, r, 0xffbd44_rgb);
            addRing(pose.position + c.center * ship.sizeScale, r + reachMargin, {255, 92, 92, 220}, 1.8f);
        }
    }

    // 4. Miner sprite & engine candle-flame plume.
    float phase = float(ship.ticks) * 0.025f;
    int frame = (ship.ticks / (ship.drilling ? 2 : 9)) % 4;
    float nozzleOff = float(ship.NozzleOffset() * scale);
    float pixel = float(ship.MinerPixel() * scale);
    xx::XY nozzle = center - dir * nozzleOff;

    shipQuad.Fill({0, uint16_t(frame * kMinerHeight), kMinerWidth, kMinerHeight},
                  nozzle + dir * (float(kMinerWidth) * 0.5f * pixel), pixel, float(pose.heading));
    hasShipQuad = true;

    float power = ship.exhaust;
    float unitScale = s * float(Ship::BaseLength / 2.70);
    shipLights.push_back({nozzle, unitScale * std::lerp(0.85f, 1.35f, power), {38, 142, 255, 150}, 1.6f});

    float L = unitScale * std::lerp(0.35f, 1.75f, power) * (1.f + 0.035f * std::sin(phase * 5.f));
    float W = unitScale * std::lerp(0.26f, 0.90f, power);
    auto tongue = [&](float lenF, float widF, RGBA8 color) {
        float tl = L * lenF, tw = W * widF;
        constexpr float ts[5]{0.10f, 0.28f, 0.47f, 0.66f, 0.83f};
        constexpr float ws[5]{0.70f, 1.00f, 0.86f, 0.56f, 0.22f};
        constexpr float ls[5]{0.32f, 0.36f, 0.34f, 0.32f, 0.24f};
        for (int i = 0; i < 5; ++i)
            PushSolidMote(shipMotes, nozzle - dir * (tl * ts[i]), {tl * ls[i], tw * ws[i]}, color, float(pose.heading));
    };
    tongue(1.00f, 1.00f, 0x2b8ef0_rgb);
    tongue(0.84f, 0.76f, 0x4fc4ff_rgb);
    tongue(0.64f, 0.56f, 0xa8f0ff_rgb);
    tongue(0.46f, 0.38f, 0xffffff_rgb);

    shipLights.push_back({nozzle - dir * (L * 0.18f), W * 1.35f, {38, 125, 255, 115}, 1.35f});
    shipLights.push_back({nozzle - dir * (L * 0.14f), W * 0.95f, {90, 200, 255, 140}, 1.5f});
    shipLights.push_back({nozzle - dir * (L * 0.10f), W * 0.62f, {235, 250, 255, 200}, 1.2f});

    // 5. Batched particles (dedicated fogParticles -> vfxBack/vfxHaze; solid/spark particles -> vfxFront/shipMotes).
    auto emitParticles = [&](std::vector<P> const& pool) {
        for (auto const& p : pool) {
        xx::XY pos = toScreen(p.position);
        float margin = (p.kind == P::SandFog) ? std::max(360.f * uiScale, float(p.size * scale) * 0.65f) : 120.f * uiScale;
        if (pos.x < -margin || pos.x > window.x + margin || pos.y < -margin || pos.y > window.y + margin) continue;
        float t = float(p.life) / float(std::max(1, p.maxLife));
        float fade = std::min(1.f, t * 2.4f);

        switch (p.kind) {
        case P::Dust: {
            float pSize = float(p.size * scale) * (1.20f - 0.25f * t);
            if (pSize < 1.2f * uiScale || vp.fogAlpha <= 0.004f) continue;
            RGBA8 tint = (p.variant & 4) ? RGBA8{86, 84, 92, 255}
                       : (p.variant & 2) ? RGBA8{216, 174, 128, 255}
                                         : RGBA8{148, 174, 206, 255};
            float maxA = vp.fogAlpha * ((p.variant & 2) ? 0.76f : (p.variant & 4) ? 0.80f : 0.82f);
            float alpha = std::min(1.f, t * 1.8f) * std::clamp(maxA, 0.f, 1.f);
                vfxBack.emplace_back().Fill(kUvDust[p.variant & 1], pos, pSize / 32.f, p.rotation, xx::Premultiply(tint, alpha));
            break;
        }
        case P::SandFog: {
            float pSize = float(p.size * scale);
            if (pSize < 2.0f * uiScale) continue;
            bool isFront = (p.variant & 8u) != 0u;
            float baseA = isFront ? vp.fogFrontAlpha : vp.fogAlpha;
            if (baseA <= 0.004f) continue;
            float age = 1.f - t;
            float env = std::min(1.f, age * 6.0f) * std::min(1.f, t * 2.1f);
            uint8_t pal = (p.variant >> 1) & 3u;
            RGBA8 tint = (pal == 0) ? RGBA8{176, 150, 120, 255}
                       : (pal == 1) ? RGBA8{214, 174, 124, 255}
                       : (pal == 2) ? RGBA8{236, 202, 150, 255}
                                    : RGBA8{74, 78, 88, 255};
            float alpha = env * std::clamp(baseA, 0.f, 1.f);
                auto& target = isFront ? vfxHaze : vfxBack;
                target.emplace_back().Fill(kUvSandCloud[p.variant & 1u], pos, pSize / 64.f, p.rotation, xx::Premultiply(tint, alpha));
            break;
        }
        case P::Grit: {
            float pSize = float(p.size * scale) * (0.55f + 0.45f * fade);
            if (pSize < 2.0f * uiScale) continue;
            RGBA8 tint = (p.variant & 2u) ? RGBA8{224, 192, 152, 255}
                       : (p.variant & 4u) ? RGBA8{172, 232, 255, 255}
                                          : RGBA8{166, 186, 212, 255};
            vfxFront.emplace_back().Fill(kUvGrit[p.variant & 1u], pos, pSize / 64.f, p.rotation, xx::Premultiply(tint, fade * 0.92f));
            break;
        }
        case P::Debris: {
            float pSize = float(p.size * scale) * (0.45f + 0.55f * fade);
            if (pSize < 1.2f * uiScale) continue;
            bool moltenRock = (p.variant & 4u) != 0u;
            float hot = moltenRock ? std::max(0.f, (t - 0.35f) * 1.6f) : std::max(0.f, (t - 0.72f) * 3.5f);
            RGBA8 tint{
                uint8_t(std::clamp(int((moltenRock ? 245.f : 232.f) + 18.f * hot), 0, 255)),
                uint8_t(std::clamp(int((moltenRock ? 186.f : 235.f) - 24.f * hot), 0, 255)),
                uint8_t(std::clamp(int((moltenRock ? 140.f : 248.f) - 72.f * hot), 0, 255)),
                255
            };
            (moltenRock ? vfxHot : vfxFront).emplace_back().Fill(kUvBoulder[p.variant & 3], pos, pSize / 32.f, p.rotation, xx::Premultiply(tint, fade));
            break;
        }
        case P::Shard: {
            float pSize = float(p.size * scale) * (0.4f + 0.6f * fade);
            if (pSize < 1.0f * uiScale) continue;
            RGBA8 base = (p.variant == 0) ? RGBA8{128, 240, 255, 255} : RGBA8{255, 192, 92, 255};
            RGBA8 col{
                uint8_t(float(base.r) * fade),
                uint8_t(float(base.g) * fade),
                uint8_t(float(base.b) * fade),
                uint8_t(165.f * fade) // bright crystal sheen with partial additive pop
            };
            vfxHot.emplace_back().Fill(kUvShard[p.variant & 1], pos, pSize / 32.f, p.rotation, col);
            break;
        }
        case P::Spark: {
            double spd = std::hypot(p.velocity.x, p.velocity.y);
            float rawLenPx = float((p.size * 0.75 + spd * 0.032) * scale);
            float lenPx = std::min(rawLenPx, 44.f * uiScale) * (0.35f + 0.65f * t);
            if (lenPx < 1.0f * uiScale) continue;
            float widPx = std::max(0.8f * uiScale, float(p.size * 0.24 * scale) * (0.45f + 0.55f * t));
            RGBA8 base;
            if (p.variant == 1) {
                base = (t > 0.55f) ? RGBA8{235, 252, 255, 255} : RGBA8{92, 220, 255, 255};
            } else if (t > 0.68f) {
                base = RGBA8{255, 250, 212, 255};
            } else if (t > 0.35f) {
                base = RGBA8{255, 196, 68, 255};
            } else {
                base = RGBA8{255, 96, 26, 255};
            }
            // Low alpha under premultiplied blend -> blazing additive streak in the exact same draw call!
            RGBA8 col{
                uint8_t(float(base.r) * fade),
                uint8_t(float(base.g) * fade),
                uint8_t(float(base.b) * fade),
                uint8_t(42.f * fade)
            };
            vfxHot.emplace_back().Fill(kUvSpark, pos, {lenPx / 64.f, widPx / 32.f}, p.rotation, col);
            break;
        }
        case P::Ember: {
            float pSize = float(p.size * scale) * 2.1f * fade;
            if (pSize < 1.0f * uiScale) continue;
            bool cyanEmber = (p.variant & 2u) != 0u;
            RGBA8 base = cyanEmber
                ? ((t > 0.5f) ? RGBA8{216, 250, 255, 255} : RGBA8{86, 214, 255, 255})
                : ((t > 0.5f) ? RGBA8{255, 224, 118, 255} : RGBA8{255, 114, 34, 255});
            RGBA8 col{
                uint8_t(float(base.r) * fade),
                uint8_t(float(base.g) * fade),
                uint8_t(float(base.b) * fade),
                uint8_t(56.f * fade)
            };
            vfxHot.emplace_back().Fill(kUvStar, pos, pSize / 32.f, p.rotation, col);
            if (t > 0.55f && shipLights.size() < 96) {
                RGBA8 glow = cyanEmber ? RGBA8{92, 220, 255, uint8_t(70.f * fade)} : RGBA8{255, 140, 42, uint8_t(75.f * fade)};
                shipLights.push_back({pos, pSize * 1.45f, glow, 1.4f});
            }
            break;
        }
        case P::Exhaust: {
            float exFade = std::min(1.f, float(p.life) * 0.06f);
            float pSize = float(p.size * scale) * exFade;
            if (pSize < 0.4f * uiScale) continue;
            float normSize = float(p.size / ship.HalfWidthCells());
            int bucket = int(p.rotation * 1.9f) % 5;
            RGBA8 color = normSize > 0.125f ? (bucket == 0 ? 0xbef6ff_rgb : 0xf2ffff_rgb) :
                          bucket == 0 ? 0x49adff_rgb : bucket == 1 ? 0x7fdcff_rgb : 0xd0f8ff_rgb;
            if (normSize > 0.105f && shipLights.size() < 96)
                shipLights.push_back({pos, pSize * 3.6f, {60, 175, 255, 90}, 1.6f});
            PushSolidMote(shipMotes, pos, {pSize * 1.15f, pSize * 1.15f}, xx::Premultiply(color, exFade), p.rotation);
            break;
        }
        }
        }
    };
    if (!gpuFrameActive) {
        emitParticles(ship.fogParticles);
        emitParticles(ship.particles);
    }
}

void View::DrawSkyStars(bool nearLayer, xx::GameBase& game) {
    uint32_t starCount = skyStarCount;
    if (starCount == 0) return;
    double winW = std::max(1.0, double(game.windowSize.x));
    double winH = std::max(1.0, double(game.windowSize.y));
    // Both layers reuse the same generated star catalog; the near layer is
    // slightly enlarged (1.15x) and pans faster to create the parallax depth.
    constexpr double kFarScale = 1.0;
    constexpr double kNearScale = 1.15;
    double displayScale = std::max(0.1, double(game.scale));
    double layerScale = (nearLayer ? kNearScale : kFarScale) * displayScale;
    double tilePx = 1024.0 * layerScale;
    double texelPx = layerScale;
    xx::XY off = nearLayer ? skyOffNear : skyOffFar;
    double offX = std::clamp(double(off.x), 0.0, 1.0);
    double offY = std::clamp(double(off.y), 0.0, 1.0);
    double spill = 7.5 * texelPx; // quad overhang across tile borders (px)
    int minTx = int(std::floor(offX - spill / tilePx));
    int maxTx = int(std::ceil(offX + winW / tilePx + spill / tilePx)) - 1;
    int minTy = int(std::floor(offY - spill / tilePx));
    int maxTy = int(std::ceil(offY + winH / tilePx + spill / tilePx)) - 1;
    uint32_t cols = uint32_t(std::max(1, maxTx - minTx + 1));
    uint32_t rows = uint32_t(std::max(1, maxTy - minTy + 1));
    uint64_t totalInstances = uint64_t(starCount) * cols * rows;
    if (totalInstances == 0 || totalInstances > 0x7FFFFFFFull) return;

    struct StarCB {
        float invWin[2];
        float offset[2];
        float tilePx;
        float texelPx;
        float invStarCount;
        float invCols;
        int32_t tileMin[2];
        uint32_t cols;
        uint32_t starCount;
    };
    static_assert(sizeof(StarCB) == 48);
    StarCB cb{
        {2.f / float(winW), 2.f / float(winH)},
        {float(offX), float(offY)},
        float(tilePx),
        float(texelPx),
        1.f / float(starCount),
        1.f / float(cols),
        {minTx, minTy},
        cols,
        starCount
    };
    xx::DX12SetDepth(false, false);
    xx::DX12SetRasterizer(D3D12_CULL_MODE_NONE);
    // Premultiplied-alpha blend handles both PMA near stars and additive far points (alpha=0).
    xx::DX12SetBlend(game.blendDefault);
    skyStarPipe.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    skyStarPipe.SetBuffer(0, skyStarBuf);
    skyStarPipe.SetConstants(0, &cb, sizeof(cb), true, false);
    skyStarPipe.Draw(4u, UINT(totalInstances), 0u);
    game.drawVerts += int32_t(totalInstances * 4u);
    ++game.drawCall;
}

void View::Draw() {
    auto& game = *xx::GameBase::instance;
    // 1. Deep-space parallax sky.
    auto& qSky = game.Quad();
    if (skyLegacy) {
        // Original fullscreen layers (nebula + far micro-stars baked together, near stars baked).
        // Legacy mode is a complete comparison path and ignores the three new-layer toggles.
        qSky.DrawTilingOffset(&skyFar, skyFar.Rect(), {0.f, 0.f}, {0.f, 0.f}, skyScale, skyTiling, skyOffFar);
        qSky.DrawTilingOffset(&skyNear, skyNear.Rect(), {0.f, 0.f}, {0.f, 0.f}, skyScale, skyNearTiling, skyOffNear);
    } else {
        // Split nebula layer is temporarily hidden; both star layers reuse one generated catalog.
        if (skyFarEnabled || skyNearEnabled) {
            game.ShaderEnd();
            if (skyFarEnabled) DrawSkyStars(false, game);
            if (skyNearEnabled) DrawSkyStars(true, game);
            xx::DX12SetBlend(game.blendDefault);
        }
    }

    // 2. Asteroid terrain chunks (premultiplied alpha over starry sky using engine default blend state).
    if (!drawList.empty()) {
        auto& q = game.QuadSimple();
        for (auto const& item : drawList) {
            q.Alloc(item.tex, 1, xx::QuadAnchorMode::TopLeft)->Fill(item.rect, item.pos, item.scale, 0.f, item.color);
        }
    }
    if (!detailDrawList.empty()) {
        game.ShaderEnd();
        struct RockDetailCB {
            float rect[4];
            float invWin[2];
            float tilePx;
            float detailFade;
            uint32_t cellBase[2];
            uint32_t chunkSize;
            uint32_t atlasStride;
        };
        float winW = std::max(1.f, game.windowSize.x);
        float winH = std::max(1.f, game.windowSize.y);
        xx::DX12SetDepth(false, false);
        xx::DX12SetRasterizer(D3D12_CULL_MODE_NONE);
        xx::DX12SetBlend(game.blendDefault);
        xx::DX12BindTexture(1, rockDetailAtlas);
        rockDetailPipe.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        for (auto const& item : detailDrawList) {
            float t = std::clamp((item.tilePx - 10.f) / 22.f, 0.f, 1.f);
            float detailFade = t * t * (3.f - 2.f * t);
            RockDetailCB cb{
                {item.sx0, item.sy0, item.sw, item.sh},
                {2.f / winW, 2.f / winH},
                item.tilePx,
                detailFade,
                {item.cellBaseX, item.cellBaseY},
                uint32_t(Terrain::ChunkSize),
                uint32_t(kRockTileStride)
            };
            xx::DX12BindTexture(0, *item.tex);
            rockDetailPipe.SetConstants(0, &cb, sizeof(cb), true, true);
            rockDetailPipe.Draw(4u, 1u);
            game.drawVerts += 6;
            ++game.drawCall;
        }
    }

    // 3. Damaged rock fractures (128x128 Nearest crackAtlas) + CPU swirling dust/back fog (vfxAtlas Linear).
    auto white = game.whiteTex.tex.pointer;
    if (!crackBack.empty()) {
        auto& q = game.Quad();
        std::copy(crackBack.begin(), crackBack.end(), q.Alloc(&crackAtlas, int(crackBack.size())));
    }
    if (!vfxBack.empty()) {
        auto& q = game.Quad();
        std::copy(vfxBack.begin(), vfxBack.end(), q.Alloc(&vfxAtlas, int(vfxBack.size())));
    }

    if (gpuFrameActive) {
        game.ShaderEnd();
        gpuParticles.PrepareFrame(gpuFrame);
        gpuFrame.clearPending = false;
        gpuFrame.simSteps = 0u;
        // 3b. Back dust & sandstorm clouds (Combo A 1/4-RT or Combo B tile-binned early-out).
        gpuParticles.DrawFogLayer(false);
    }

    // 3c / 5a. GPU-instanced exact-area Voronoi fracture plans split into back (behind ship) and front (occluding ship).
    bool anyFractures = false;
    for (auto const& bucket : tileShardBuckets) {
        if (!bucket.empty()) { anyFractures = true; break; }
    }
    auto drawFracturePass = [&](bool frontPass) {
        if (!anyFractures || !fracturePlanVertBuf || !fractureShardMetaBuf) return;
        if (frontPass && fractureFrontRatio <= 0.001f) return;
        if (!frontPass && fractureFrontRatio >= 0.999f) return;
        game.ShaderEnd();
        struct TileShardCB {
            float invWin[2];
            uint32_t atlasStride;
            float shardWidthTile;
            float frontRatio;
            uint32_t passIsFront;
            float linearDrag;
            float angularDrag;
        };
        float winW = std::max(1.f, game.windowSize.x);
        float winH = std::max(1.f, game.windowSize.y);
        float shardWidthTile = 1.f / std::sqrt(float(std::max(1, fracturePlans.requestedShards)));
        float linearDrag = std::clamp(fractureShardDrag, 0.f, float(Ship::MaxFractureShardDrag));
        float angularDrag = linearDrag * float(Ship::DefaultFractureShardSpinDrag / Ship::DefaultFractureShardDrag);
        TileShardCB cb{
            {2.f / winW, 2.f / winH},
            uint32_t(kRockTileStride),
            shardWidthTile,
            fractureFrontRatio,
            frontPass ? 1u : 0u,
            linearDrag,
            angularDrag
        };
        xx::DX12SetDepth(false, false);
        xx::DX12SetRasterizer(D3D12_CULL_MODE_NONE);
        xx::DX12SetBlend(game.blendDefault);
        xx::DX12BindTexture(0, rockDetailAtlas);
        tileShardPipe.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        tileShardPipe.SetConstants(0, &cb, sizeof(cb), true, true);
        tileShardPipe.SetVertexBuffer(fracturePlanVertBuf, UINT(sizeof(FracturePlanVert)));
        tileShardPipe.SetBuffer(1, fractureShardMetaBuf);
        for (size_t p = 0; p < Ship::FracturePlanCount; ++p) {
            auto const& bucket = tileShardBuckets[p];
            if (bucket.empty()) continue;
            auto const& range = fracturePlans.plans[p];
            if (range.vertCount == 0u) continue;
            tileShardPipe.UpdateInstances(bucket.data(), UINT(bucket.size()));
            tileShardPipe.Draw(range.vertCount, UINT(bucket.size()), range.firstVert);
            game.drawVerts += int32_t(range.vertCount * bucket.size());
            ++game.drawCall;
        }
    };
    drawFracturePass(false);

    // 4. Engine & drill/shatter glows, exhaust plume, and miner ship sprite.
    {
        auto& q = game.Quad();
        float const glowGain = fxHdrActive ? kHdrGlowGain : 1.f;
        for (auto const& light : shipLights) {
            q.DrawGlow(light.pos, light.radius, light.color, 2, 0, light.intensity, glowGain);
        }
        if (!shipMotes.empty()) {
            if (fxHdrActive) {
                xx::Shader_QuadExtra ex;
                ex.colorMult = kHdrMoteGain;
                auto* dst = q.Alloc(white, int(shipMotes.size()), xx::QuadMode::Normal, xx::QuadAnchorMode::Center, &ex);
                std::copy(shipMotes.begin(), shipMotes.end(), dst);
            } else {
                std::copy(shipMotes.begin(), shipMotes.end(), q.Alloc(white, int(shipMotes.size())));
            }
        }
    }
    if (gpuFrameActive) {
        game.ShaderEnd();
        gpuParticles.DrawSolidLayer(true);
    }
    if (hasShipQuad) {
        *game.Quad().Alloc(&craftTex, 1) = shipQuad;
    }

    // 5a. Foreground fracture shards occluding the ship hull (ratio set by slider 0..1).
    drawFracturePass(true);

    // 5. Foreground shatter boulders, grit sprays, shards, velocity spark streaks, and glowing embers.
    if (gpuFrameActive) {
        game.ShaderEnd();
        gpuParticles.DrawSolidLayer(false);
        // 6. Foreground billowing sandstorm haze veil.
        gpuParticles.DrawFogLayer(true);
    } else {
        auto& q = game.Quad();
        if (!vfxFront.empty()) {
            std::copy(vfxFront.begin(), vfxFront.end(), q.Alloc(&vfxAtlas, int(vfxFront.size())));
        }
        // HDR-only emissive split (impact stars, molten debris, shards, sparks, embers): RGB boosted above paper white.
        if (!vfxEmissive.empty()) {
            xx::Shader_QuadExtra ex;
            ex.colorMult = fxHdrActive ? kHdrEmissiveGain : 1.f;
            auto* dst = q.Alloc(&vfxAtlas, int(vfxEmissive.size()), xx::QuadMode::Normal, xx::QuadAnchorMode::Center, &ex);
            std::copy(vfxEmissive.begin(), vfxEmissive.end(), dst);
        }
        // 6. Foreground billowing sandstorm haze veil (1 batched vfxAtlas draw call when active).
        if (!vfxHaze.empty()) {
            std::copy(vfxHaze.begin(), vfxHaze.end(), q.Alloc(&vfxAtlas, int(vfxHaze.size())));
        }
    }

    // 7. Shatter shockwave rings + optional hull/tile collision overlay.
    if (!shipRings.empty()) {
        auto& q = game.Quad();
        float const ringGain = fxHdrActive ? kHdrRingGain : 1.f;
        for (auto const& r : shipRings) {
            q.DrawRing(r.pos, r.radius, r.inner, r.color, 0.f, 0.f, 0.5f, 0.f, ringGain);
        }
    }
    if (!overlayQuads.empty()) {
        auto& q = game.Quad();
        std::copy(overlayQuads.begin(), overlayQuads.end(), q.Alloc(white, int(overlayQuads.size())));
    }
}

} // namespace terraex2
