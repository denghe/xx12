#include "view.h"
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

// Seamless 1024x1024 deep-space cosmic nebula + distant micro-star dust.
xx::Texture CreateStarfieldFar() {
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

    // Distant micro-stars + dense Milky Way star dust.
    uint32_t seed = 0x57A8F1E1u;
    constexpr RGBA8 kMicroColors[5]{
        0x84b0e6_rgb, 0xb2cef2_rgb, 0xdce6f7_rgb, 0xe8d0a0_rgb, 0xb8a4dc_rgb
    };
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
    }

    auto tex = xx::LoadTexture(px.data(), W, W, xx::TextureFormat::RGBA8);
    tex.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Repeat);
    return tex;
}

// Seamless 1024x1024 foreground bright stars + diffraction flares (premultiplied RGBA8 over transparent).
xx::Texture CreateStarfieldNear() {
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

    // Medium crisp stars.
    for (int i = 0; i < 520; ++i) {
        int x = int((NextRand(seed) >> 16) & (W - 1));
        int y = int((NextRand(seed) >> 16) & (W - 1));
        RGBA8 sc = kStarPalette[i % 6];
        float intensity = 0.45f + 0.50f * float((NextRand(seed) >> 16) & 255u) / 255.f;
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

    auto tex = xx::LoadTexture(px.data(), W, W, xx::TextureFormat::RGBA8);
    tex.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Repeat);
    return tex;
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

struct RockMaterial {
    float brightness;
};

// Material is a property of the world cell. Brightness is quantized per larger
// world tile, while cracks are sampled on a coarser lattice so their paths have
// a deliberate stepped, pixel-art shape. Both scales grow with LOD to avoid
// turning a coarse overview into a sparse sample of high-frequency noise.
inline RockMaterial SampleRockMaterial(uint32_t px, uint32_t py, uint32_t cellStep) {
    // Keep the material attached to the rendered world cell. Large material
    // tiles made the zoomed preview look like a checkerboard of giant panels.
    uint32_t tileStep = std::max(1u, cellStep);
    uint32_t tileX = px / tileStep;
    uint32_t tileY = py / tileStep;
    float tileValue = RockHash21(tileX + 0x31u, tileY + 0xA7u);
    float brightness = 0.985f + 0.03f * (std::floor(tileValue * 4.f) / 3.f);

    return {brightness};
}

// Lighting is a stable world field. The terrain distance transform is allowed
// to describe the contour, but it must not recolor a solid pixel when a
// neighboring chunk is mined.
inline float StableRockLight(uint32_t px, uint32_t py, int lightRange) {
    float field = 0.94f + 0.06f * RockVNoise(double(px) * 0.0000012 + 17.0, double(py) * 0.0000012 + 29.0);
    float range = float(std::clamp(lightRange - View::MinLightRange, 0, View::MaxLightRange - View::MinLightRange)) /
        float(View::MaxLightRange - View::MinLightRange);
    return field * (0.90f + 0.10f * range);
}

// Rock pixels stay opaque. Nearest filtering preserves the deliberate stepped
// pixel blocks used by the zoomed reference; air remains transparent.
inline float RockContourCoverage(uint8_t d) {
    return d ? 1.f : 0.f;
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

} // namespace

void View::RebuildLightLut() {
    int maxD = lightRange * 3;
    lightLut[0] = {0.f, 0.f, 0.f, 0.f, 0.f};
    float denom = float(std::max(1, maxD - 3));
    for (int d = 1; d <= MaxLightRange * 3; ++d) {
        if (d >= maxD) {
            lightLut[d] = {0.f, 0.f, 0.f, 0.f, 0.f};
            continue;
        }
        float t = std::clamp(float(d - 3) / denom, 0.f, 1.f);
        float u = 1.f - t;
        float rimBoost = (d <= 4) ? (d == 3 ? 1.12f : 1.04f) : 1.f;
        float r = std::min(255.f, 158.f * std::pow(u, 2.15f) * rimBoost);
        float g = std::min(255.f, 196.f * std::pow(u, 1.92f) * rimBoost);
        float b = std::min(255.f, 236.f * std::pow(u, 1.68f) * rimBoost);
        float grain = 3.2f * std::pow(u, 1.35f);
        float atten = std::pow(u, 1.55f);
        lightLut[d] = {r, g, b, grain, atten};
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
    lightingEnabled = enabled;
    lightRange = range;
    if (rangeChanged) RebuildLightLut();
}

void View::SetWeathering(bool enabled) {
    weatheringEnabled = enabled;
}

void View::Init(RGBA8 bgColor) {
    clearColor = bgColor;
    skyFar = CreateStarfieldFar();
    skyNear = CreateStarfieldNear();
    craftTex = CreateMinerTexture();
    vfxAtlas = CreateVfxAtlas();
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

    static constexpr float kBayer[4]{-0.375f, 0.125f, 0.375f, -0.125f};
    constexpr float kBodyR = 0.21f, kBodyG = 0.24f, kBodyB = 0.29f;
    constexpr float kTintR = 192.f, kTintG = 200.f, kTintB = 216.f;
    uint32_t cellStep = uint32_t(Terrain::CellSize(lod));
    uint32_t basePx = uint32_t(int64_t(cx) * Terrain::ChunkWorldSize(lod));
    uint32_t basePy = uint32_t(int64_t(cy) * Terrain::ChunkWorldSize(lod));

    // Fast path: unlit weathered interior chunk surrounded completely by full rock -> skip Chamfer scan.
    if (!lightingEnabled && weatheringEnabled) {
        bool allFull = true;
        for (int gy = 0; gy < 3 && allFull; ++gy)
            for (int gx = 0; gx < 3; ++gx)
                if (!grid[gy][gx] || grid[gy][gx]->kind != Terrain::Kind::Full) { allFull = false; break; }
        if (allFull) {
            for (int y = 0; y < S; ++y) {
                RGBA8* dstRow = scratchPixels.data() + size_t(y) * S;
                uint32_t py = basePy + uint32_t(y) * cellStep;
                for (int x = 0; x < S; ++x) {
                    uint32_t px = basePx + uint32_t(x) * cellStep;
                    auto material = SampleRockMaterial(px, py, cellStep);
                    // A fully enclosed chunk has no visible edge. Its material
                    // brightness stays uniform; cracks are edge-only.
                    float grain = material.brightness;
                    uint32_t cellX = px / cellStep, cellY = py / cellStep;
                    float bayer = kBayer[((cellY & 1u) << 1) | (cellX & 1u)];
                    dstRow[x] = {
                        ClampU8(kBodyR * grain * kTintR + bayer),
                        ClampU8(kBodyG * grain * kTintG + bayer),
                        ClampU8(kBodyB * grain * kTintB + bayer),
                        255
                    };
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

    // 3. Shade center 128x128 tile.
    if (!weatheringEnabled) {
        // Smooth distance-falloff lighting mode.
        for (int y = 0; y < S; ++y) {
            uint8_t const* srcRow = distBuf.data() + size_t(y + pad) * W + pad;
            RGBA8* dstRow = scratchPixels.data() + size_t(y) * S;
            for (int x = 0; x < S; ++x) {
                uint8_t d = srcRow[x];
                if (d == 0) {
                    dstRow[x] = kTransparent;
                } else {
                    uint32_t px = basePx + uint32_t(x) * cellStep;
                    uint32_t worldPy = basePy + uint32_t(y) * cellStep;
                    auto material = SampleRockMaterial(px, worldPy, cellStep);
                    float atten = StableRockLight(px, worldPy, lightRange);
                    uint32_t cellX = px / cellStep, cellY = worldPy / cellStep;
                    float bayer = kBayer[((cellY & 1u) << 1) | (cellX & 1u)];
                    float coverage = RockContourCoverage(d);
                    float grain = material.brightness;
                    float r = 0.34f * grain * 192.f * atten;
                    float g = 0.38f * grain * 200.f * atten;
                    float b = 0.46f * grain * 216.f * atten;
                    dstRow[x] = {
                        ClampU8((r + bayer) * coverage),
                        ClampU8((g + bayer) * coverage),
                        ClampU8((b + bayer) * coverage),
                        ClampU8(255.f * coverage)
                    };
                }
            }
        }
    } else {
        // World-anchored TerraEx bevel. The distance field selects rock and
        // the nearest air direction selects edge relief; material itself is
        // still sampled from world coordinates.
        auto const& offsets = BevelOffsets();
        for (int y = 0; y < S; ++y) {
            uint8_t const* srcRow = distBuf.data() + size_t(y + pad) * W + pad;
            RGBA8* dstRow = scratchPixels.data() + size_t(y) * S;
            uint32_t py = basePy + uint32_t(y) * cellStep;
            for (int x = 0; x < S; ++x) {
                uint8_t d = srcRow[x];
                if (d == 0) {
                    dstRow[x] = kTransparent;
                    continue;
                }

                uint32_t px = basePx + uint32_t(x) * cellStep;
                auto material = SampleRockMaterial(px, py, cellStep);
                float grain = material.brightness;
                float r = kBodyR * grain;
                float g = kBodyG * grain;
                float b = kBodyB * grain;

                BevelOffset const* hit = nullptr;
                float split = 0.f;
                // Match the original bevel search, but use the current chunk's
                // distance buffer so the 3x3 neighborhood remains seam-safe.
                if (d <= 14) {
                    uint8_t const* centerPtr = srcRow + x;
                    for (auto const& o : offsets) {
                        if (centerPtr[int(o.dy) * W + int(o.dx)] == 0) {
                            hit = &o;
                            break;
                        }
                    }
                    if (hit) {
                        // Use a world-grid segment along the contour tangent.
                        // Sharing one seed across three cells makes the crack
                        // read as a short stepped path instead of isolated
                        // dark squares, while its world position stays stable
                        // when neighboring chunks are rebaked.
                        int64_t worldX = int64_t(px / cellStep);
                        int64_t worldY = int64_t(py / cellStep);
                        int tangentX = -int(hit->dy);
                        int tangentY = int(hit->dx);
                        int64_t along = worldX * tangentX + worldY * tangentY;
                        int64_t normal = worldX * int(hit->dx) + worldY * int(hit->dy);
                        int64_t segment = along / 3;
                        uint32_t seedX = uint32_t(segment) + uint32_t(normal * 0x9E3779B9u);
                        uint32_t seedY = uint32_t(normal) + uint32_t(segment * 0x85EBCA6Bu);
                        float segmentNoise = RockHash21(seedX, seedY);
                        float wear = RockVNoise(double(segment) * 0.13 + double(normal) * 0.018 + 31.0,
                                                double(normal) * 0.07 - double(segment) * 0.021 + 17.0);
                        float threshold = 0.74f + 0.12f * Smoothstep(0.24f, 0.78f, wear);
                        float splitCandidate = Smoothstep(threshold, threshold + 0.10f, segmentNoise);
                        // Cracks belong to the visible outer two bevel bands.
                        // Include diagonal lips so the cut follows a sloped
                        // contour; fade it before the body begins.
                        float rimFactor = std::clamp(1.f - hit->depth / 0.34f, 0.f, 1.f);
                        split = splitCandidate * rimFactor;
                    }
                }

                if (hit) {
                    float face = RockVNoise((double(px) + 0.5) * 0.32 + 11.0,
                                            (double(py) + 0.5) * 0.32 + 11.0);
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

                // Distance d controls only contour coverage. The RGB field is
                // anchored to the world pixel, so mining a neighbor cannot
                // recolor a rock pixel that remains present.
                float atten = lightingEnabled ? StableRockLight(px, py, lightRange) : 1.f;
                float coverage = RockContourCoverage(d);
                uint32_t cellX = px / cellStep, cellY = py / cellStep;
                float bayer = kBayer[((cellY & 1u) << 1) | (cellX & 1u)];
                dstRow[x] = {
                    ClampU8((r * kTintR * atten + bayer) * coverage),
                    ClampU8((g * kTintG * atten + bayer) * coverage),
                    ClampU8((b * kTintB * atten + bayer) * coverage),
                    ClampU8(255.f * coverage)
                };
            }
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
            bool deepShortcut = allFull && !lightingEnabled && !weatheringEnabled;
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
    visibleCells.clear();
    missingBatch.clear();
    visibleChunks = 0;
    visibleMixed = 0;
    visibleDeepFull = 0;
    visibleFallback = 0;
    bakedThisFrame = 0;

    // Update scale-invariant starry sky parallax (smooth across all 24 LOD levels from 10.7B to 1px).
    if (hasPrevCam) {
        double avgScale = std::sqrt(std::max(1e-12, prevScale * scale));
        double dxPx = (camX - prevCamX) * avgScale;
        double dyPx = (camY - prevCamY) * avgScale;
        if (std::abs(dxPx) < 4000.0 && std::abs(dyPx) < 4000.0) {
            starPanFarX = Wrap01(starPanFarX + dxPx * (0.045 / 1024.0));
            starPanFarY = Wrap01(starPanFarY + dyPx * (0.045 / 1024.0));
            starPanNearX = Wrap01(starPanNearX + dxPx * (0.14 / 1024.0));
            starPanNearY = Wrap01(starPanNearY + dyPx * (0.14 / 1024.0));
        }
    }
    prevCamX = camX;
    prevCamY = camY;
    prevScale = scale;
    hasPrevCam = true;

    double logDrift = std::log2(std::max(scale, 1e-9)) * 0.004;
    skyScale = window / skyFar.size;
    skyTiling = window / skyFar.size;
    skyNearTiling = window / (skyNear.size * 0.85f);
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
        if (allFull && !lightingEnabled && !weatheringEnabled) {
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
        drawList.push_back({
            &pool[slotIdx].tex,
            {0, 0, uint16_t(Terrain::ChunkSize), uint16_t(Terrain::ChunkSize)},
            {cell.sx0, cell.sy0},
            {cell.sw * invChunk, cell.sh * invChunk},
            xx::RGBA8_White
        });
    }
}

void View::PrepareShip(Terrain& world, Ship& ship, Ship::Pose pose, double camX, double camY, double scale, xx::XY window,
                       bool showOverlay, Ship::ParticleMode particleMode, uint32_t simSteps) {
    using P = Ship::Particle;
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

    Vec2d dirD = pose.Forward();
    xx::XY dir{float(dirD.x), float(dirD.y)};
    xx::XY center = toScreen(pose.position);
    float s = float(scale * ship.sizeScale); // pixels per base-ship unit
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
        gpuFrame.fogGrowMul = std::clamp(vpTop.fogScale, 0.35f, 3.0f);
        gpuFrame.fogAlpha = vpTop.fogAlpha;
        gpuFrame.fogFrontAlpha = vpTop.fogFrontAlpha;
        gpuFrame.allowEmit = (shipPxLen >= 3.0f);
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
    if (shipPxLen < 3.0f) {
        if (center.x >= -32.f && center.x <= window.x + 32.f && center.y >= -32.f && center.y <= window.y + 32.f) {
            shipLights.push_back({center, 14.f, {78, 196, 255, 190}, 1.5f});
            PushSolidMote(shipMotes, center, {4.f, 4.f}, 0xe6fbff_rgb, 0.f);
        }
        return;
    }

    // 1. Damaged rock tile fracture overlays (micro-shake + progressive cracks + molten drill heat).
    constexpr xx::XY kShakeOffsets[Ship::hitInterval]{{-1.f, 0.f}, {1.f, -1.f}, {1.f, 0.f}, {0.f, 1.f}, {-1.f, -0.5f}};
    int const crackHoldTicks = ship.CrackHoldTicks();
    int const crackFadeTicks = ship.CrackFadeTicks();
    int hotTileGlows = 0;
    for (auto const& [key, d] : ship.damagedTiles) {
        double cellStep = double(Terrain::CellSize(d.lod));
        xx::XY pos = toScreen({(double(d.tx) + 0.5) * cellStep, (double(d.ty) + 0.5) * cellStep});
        if (pos.x < -48.f || pos.x > window.x + 48.f || pos.y < -48.f || pos.y > window.y + 48.f) continue;

        float tilePx = float(cellStep * scale);
        // Keep fractures visibly crisp even when zoomed out around giant ships (10x..200x).
        float drawPx = std::max(tilePx * 1.16f, s * 0.26f);
        if (drawPx < 2.0f) continue;

        int age = ship.ticks - d.lastHitTick;
        float fade = 1.f;
        if (age > crackHoldTicks) {
            float t = std::clamp(float(age - crackHoldTicks) / float(crackFadeTicks), 0.f, 1.f);
            // Smoothstep fade-out so cracks dissolve seamlessly to zero before removal.
            fade = 1.f - t * t * (3.f - 2.f * t);
        }
        if (fade <= 0.002f) continue;

        if (age >= 0 && age < Ship::hitInterval) {
            float amp = std::clamp(drawPx * 0.08f, 1.2f, 3.6f);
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
        vfxBack.emplace_back().Fill(kUvCrack[stage], pos, drawPx / 32.f, rot, xx::Premultiply(crackTint, stageFade));
        if (stage < 2) {
            float nextEdge = float(stage + 1) / 3.f;
            float blend = std::clamp((ratio - (nextEdge - 0.14f)) / 0.14f, 0.f, 1.f);
            blend = blend * blend * (3.f - 2.f * blend);
            if (blend > 0.01f) {
                vfxBack.emplace_back().Fill(kUvCrack[stage + 1], pos, drawPx / 32.f, rot, xx::Premultiply(crackTint, stageFade * blend));
            }
        }
        float heatScale = std::clamp((ratio - 0.25f) / 0.75f, 0.f, 1.f);
        if (stage >= 1 && d.heat > 0.02f && heatScale > 0.01f) {
            uint8_t h = uint8_t(std::clamp(int(d.heat * fade * heatScale * 255.f), 0, 255));
            if (h > 0) vfxBack.emplace_back().Fill(kUvCrackHeat[stage - 1], pos, drawPx / 32.f, rot, {h, h, h, h});
        }

        if (d.heat > 0.25f && hotTileGlows < 16 && shipLights.size() < 64) {
            uint8_t ga = uint8_t(std::clamp(int(d.heat * fade * 135.f), 0, 255));
            if (ga > 0) {
                shipLights.push_back({pos, drawPx * 1.15f, {255, 138, 42, ga}, 1.35f});
                ++hotTileGlows;
            }
        }
    }

    auto const& vp = ship.ActiveVfxParams();
    float sparkMul = std::clamp(vp.sparkIntensity, 0.f, 1.5f);

    // Active drill-face friction glow when grinding rock.
    if (ship.drillHeat > 0.05f && ship.vfxStyle != Ship::VfxStyle::Minimal && sparkMul > 0.01f) {
        xx::XY cPos = toScreen(ship.drillContactPos);
        bool isCrystal = (ship.vfxStyle == Ship::VfxStyle::Crystal);
        bool isSand = (ship.vfxStyle == Ship::VfxStyle::Sandstorm);
        uint8_t a1 = uint8_t(std::clamp(int(ship.drillHeat * (isSand ? 185.f : 155.f) * sparkMul), 0, 255));
        uint8_t a2 = uint8_t(std::clamp(int(ship.drillHeat * 185.f * sparkMul), 0, 255));
        if (isCrystal) {
            shipLights.push_back({cPos, s * 1.75f, {64, 206, 255, a1}, 1.45f});
            shipLights.push_back({cPos, s * 0.90f, {208, 248, 255, a2}, 1.35f});
        } else {
            shipLights.push_back({cPos, s * (isSand ? 2.15f : 1.65f), {255, 134, 42, a1}, 1.45f});
            shipLights.push_back({cPos, s * 0.90f, {255, 224, 140, a2}, 1.35f});
        }
    }

    // 2. Shatter impact flashes (additive warm/cyan glows).
    if (sparkMul > 0.01f) {
        for (auto const& fl : ship.impactFlashes) {
            if (shipLights.size() >= 84) break;
            xx::XY pos = toScreen(fl.position);
            if (pos.x < -128.f || pos.x > window.x + 128.f || pos.y < -128.f || pos.y > window.y + 128.f) continue;
            float t = float(fl.life) / float(std::max(1, fl.maxLife));
            float rad = float(fl.radius * scale) * (0.65f + 0.55f * (1.f - t));
            if (rad < 2.f) continue;
            uint8_t a = uint8_t(std::clamp(int(t * t * 220.f * sparkMul), 0, 255));
            RGBA8 col = fl.hot ? RGBA8{255, 178, 86, a} : RGBA8{110, 228, 255, a};
            shipLights.push_back({pos, rad, col, 1.55f});
            if (fl.hot && t > 0.45f) {
                float starPx = rad * 0.68f * t;
                float sm = std::min(1.25f, sparkMul);
                RGBA8 coreCol{ClampU8(255.f * t * sm), ClampU8(236.f * t * sm), ClampU8(175.f * t * sm), ClampU8(48.f * t * sm)};
                vfxHot.emplace_back().Fill(kUvStar, pos, starPx / 32.f, float(fl.life) * 0.2f, coreCol);
            }
        }
    }

    // 3. Expanding shatter shockwave rings (always visible except organic Sandstorm) + optional hull collision rings.
    if (ship.vfxStyle != Ship::VfxStyle::Sandstorm && vp.shakeScale > 0.01f) {
        float ringAlphaMul = std::clamp(vp.shakeScale, 0.f, 1.4f);
        for (auto const& sr : ship.shockRings) {
            xx::XY pos = toScreen(sr.position);
            float r = float(sr.radius * scale);
            if (r < 2.f || pos.x < -r || pos.x > window.x + r || pos.y < -r || pos.y > window.y + r) continue;
            float t = float(sr.life) / float(std::max(1, sr.maxLife));
            float thick = std::max(1.4f, r * 0.16f * t);
            float inner = std::clamp(1.f - thick / r, 0.f, 0.99f);
            RGBA8 base = (sr.kind == 0) ? RGBA8{255, 206, 118, 255} : RGBA8{120, 236, 255, 255};
            base.a = ClampU8(t * 210.f * ringAlphaMul);
            shipRings.push_back({pos, r, inner, base});
        }
    }

    if (showOverlay) {
        auto addRing = [&](Vec2d worldCenter, double worldRadius, RGBA8 color, float thickPx = 2.2f) {
            float r = float(worldRadius * scale);
            if (r < 1.f) return;
            xx::XY pos = toScreen(worldCenter);
            if (pos.x < -r - 8.f || pos.x > window.x + r + 8.f || pos.y < -r - 8.f || pos.y > window.y + r + 8.f) return;
            shipRings.push_back({pos, r, std::clamp(1.f - thickPx / r, 0.f, 0.99f), color});
        };
        auto addBoxOutline = [&](double wx0, double wy0, double wx1, double wy1, RGBA8 color, float t = 1.6f) {
            xx::XY p0 = toScreen({wx0, wy0});
            xx::XY p1 = toScreen({wx1, wy1});
            float w = p1.x - p0.x;
            float h = p1.y - p0.y;
            float cx = (p0.x + p1.x) * 0.5f;
            float cy = (p0.y + p1.y) * 0.5f;
            overlayQuads.emplace_back().Fill({0, 0, 1, 1}, {cx, p0.y}, {w, t}, 0.f, color);
            overlayQuads.emplace_back().Fill({0, 0, 1, 1}, {cx, p1.y}, {w, t}, 0.f, color);
            overlayQuads.emplace_back().Fill({0, 0, 1, 1}, {p0.x, cy}, {t, h}, 0.f, color);
            overlayQuads.emplace_back().Fill({0, 0, 1, 1}, {p1.x, cy}, {t, h}, 0.f, color);
        };

        auto const& rig = pose.BaseRig();
        int physLod = ship.PhysLod();
        double cellStep = double(Terrain::CellSize(physLod));
        auto cutters = rig.Cutters();
        Vec2d c0 = pose.position + cutters[0].center * ship.sizeScale;
        double r0 = cutters[0].radius * ship.sizeScale;
        Vec2d c1 = pose.position + cutters[1].center * ship.sizeScale;
        double r1 = cutters[1].radius * ship.sizeScale;
        double reach0 = r0 * Ship::DrillReachScale;
        double reach1 = r1 * Ship::DrillReachScale;

        // Visible/nearby solid tile collision shapes at physLod:
        // - Green box: exact AABB used by Resolve() and Drill() (circle-vs-AABB)
        // - Magenta circle: inscribed r=0.5*step circle used by SweepCutterDistance()
        // - Yellow center dot: tile center reference
        // - Bright red: tile AABB currently overlapping a drill attack ring (r * DrillReachScale)
        float cellPx = float(cellStep * scale);
        if (cellPx >= 10.f) {
            double halfW = double(window.x) * 0.5 / scale;
            double halfH = double(window.y) * 0.5 / scale;
            int64_t maxAxis = Terrain::MapSize / int64_t(Terrain::CellSize(physLod));
            int64_t tx0 = std::clamp(int64_t(std::floor((camX - halfW) / cellStep)) - 1, int64_t(0), maxAxis - 1);
            int64_t tx1 = std::clamp(int64_t(std::floor((camX + halfW) / cellStep)) + 1, int64_t(0), maxAxis - 1);
            int64_t ty0 = std::clamp(int64_t(std::floor((camY - halfH) / cellStep)) - 1, int64_t(0), maxAxis - 1);
            int64_t ty1 = std::clamp(int64_t(std::floor((camY + halfH) / cellStep)) + 1, int64_t(0), maxAxis - 1);
            // If zoomed out enough to show > ~22x22 tiles, focus the overlay window around the ship so nearby tiles stay visible.
            constexpr int64_t kMaxSpan = 22;
            if ((tx1 - tx0) > kMaxSpan || (ty1 - ty0) > kMaxSpan) {
                int64_t stx = int64_t(std::floor(pose.position.x / cellStep));
                int64_t sty = int64_t(std::floor(pose.position.y / cellStep));
                int64_t halfSpan = kMaxSpan / 2;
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
            constexpr int kMaxOverlayTiles = 400;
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
                    float dotSz = std::clamp(cellPx * 0.045f, 3.5f, 7.0f);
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
            addRing(pose.position + c.center * ship.sizeScale, r * Ship::DrillReachScale, {255, 92, 92, 220}, 1.8f);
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
        float margin = (p.kind == P::SandFog) ? std::max(360.f, float(p.size * scale) * 0.65f) : 120.f;
        if (pos.x < -margin || pos.x > window.x + margin || pos.y < -margin || pos.y > window.y + margin) continue;
        float t = float(p.life) / float(std::max(1, p.maxLife));
        float fade = std::min(1.f, t * 2.4f);

        switch (p.kind) {
        case P::Dust: {
            float pSize = float(p.size * scale) * (1.20f - 0.25f * t);
            if (pSize < 1.2f || vp.fogAlpha <= 0.004f) continue;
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
            if (pSize < 2.0f) continue;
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
            if (pSize < 2.0f) continue;
            RGBA8 tint = (p.variant & 2u) ? RGBA8{224, 192, 152, 255}
                       : (p.variant & 4u) ? RGBA8{172, 232, 255, 255}
                                          : RGBA8{166, 186, 212, 255};
            vfxFront.emplace_back().Fill(kUvGrit[p.variant & 1u], pos, pSize / 64.f, p.rotation, xx::Premultiply(tint, fade * 0.92f));
            break;
        }
        case P::Debris: {
            float pSize = float(p.size * scale) * (0.45f + 0.55f * fade);
            if (pSize < 1.2f) continue;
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
            if (pSize < 1.0f) continue;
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
            float lenPx = std::clamp(float((p.size * 0.75 + spd * 0.032) * scale), 3.5f, 44.f) * (0.35f + 0.65f * t);
            float widPx = std::max(1.8f, float(p.size * 0.24 * scale) * (0.45f + 0.55f * t));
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
            float pSize = std::max(2.2f, float(p.size * scale) * 2.1f * fade);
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
            if (pSize < 0.4f) continue;
            float normSize = float(p.size / ship.sizeScale);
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

void View::Draw() {
    auto& game = *xx::GameBase::instance;
    // 1. Deep-space parallax starry nebula sky (2 fullscreen tiled quads).
    auto& qSky = game.Quad();
    qSky.DrawTilingOffset(&skyFar, skyFar.Rect(), {0.f, 0.f}, {0.f, 0.f}, skyScale, skyTiling, skyOffFar);
    qSky.DrawTilingOffset(&skyNear, skyNear.Rect(), {0.f, 0.f}, {0.f, 0.f}, skyScale, skyNearTiling, skyOffNear);

    // 2. Asteroid terrain chunks (premultiplied alpha over starry sky using engine default blend state).
    if (!drawList.empty()) {
        auto& q = game.QuadSimple();
        for (auto const& item : drawList) {
            q.Alloc(item.tex, 1, xx::QuadAnchorMode::TopLeft)->Fill(item.rect, item.pos, item.scale, 0.f, item.color);
        }
    }

    // 3. Damaged rock fractures (+ CPU swirling dust/back fog in CpuDirect mode).
    auto white = game.whiteTex.tex.pointer;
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
