#include "view.h"
#include <algorithm>
#include <cmath>

namespace terraex2 {
using namespace xx::literals;
namespace {

using xx::RGBA8;

// Starlit cosmic asteroid basalt palette (premultiplied alpha; 0 = fully transparent starry sky).
constexpr RGBA8 kTransparent{0, 0, 0, 0};

constexpr RGBA8 kPalette[6]{
    kTransparent, // 0: empty space (shows parallax starry nebula behind)
    0x98badc_rgb, // 1: cool starlight outer rim (1px)
    0x566c88_rgb, // 2: moonlit bevel step 2
    0x313e54_rgb, // 3: deep-space basalt
    0x1c2536_rgb, // 4: shadowed asteroid iron
    0x0e131e_rgb  // 5: abyssal core (matches DeepFull solid quads)
};

inline RGBA8 ShadePixel(int level, int x, int y) {
    if (level == 0) return kTransparent;
    if (level == 5) return kPalette[5];
    RGBA8 c = kPalette[level];
    if (level >= 2) {
        int d = int(((uint32_t(x) * 73u ^ uint32_t(y) * 151u) & 3u)) - 1;
        c.r = uint8_t(std::clamp(int(c.r) + d * 3, 0, 255));
        c.g = uint8_t(std::clamp(int(c.g) + d * 3, 0, 255));
        c.b = uint8_t(std::clamp(int(c.b) + d * 4, 0, 255));
    }
    return c;
}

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

inline void Erode4(std::array<std::array<uint64_t, 3>, 136> const& src,
                   std::array<std::array<uint64_t, 3>, 136>& dst) {
    dst[0] = {};
    dst[135] = {};
    for (int r = 1; r < 135; ++r) {
        uint64_t p0 = src[r][0], p1 = src[r][1], p2 = src[r][2];
        uint64_t l0 = (p0 << 1);
        uint64_t l1 = (p1 << 1) | (p0 >> 63);
        uint64_t l2 = (p2 << 1) | (p1 >> 63);
        uint64_t r0 = (p0 >> 1) | (p1 << 63);
        uint64_t r1 = (p1 >> 1) | (p2 << 63);
        uint64_t r2 = (p2 >> 1);
        dst[r][0] = p0 & l0 & r0 & src[r - 1][0] & src[r + 1][0];
        dst[r][1] = p1 & l1 & r1 & src[r - 1][1] & src[r + 1][1];
        dst[r][2] = p2 & l2 & r2 & src[r - 1][2] & src[r + 1][2];
    }
}

inline void Erode8(std::array<std::array<uint64_t, 3>, 136> const& src,
                   std::array<std::array<uint64_t, 3>, 136>& dst) {
    std::array<std::array<uint64_t, 3>, 136> h{};
    for (int r = 0; r < 136; ++r) {
        uint64_t p0 = src[r][0], p1 = src[r][1], p2 = src[r][2];
        uint64_t l0 = (p0 << 1);
        uint64_t l1 = (p1 << 1) | (p0 >> 63);
        uint64_t l2 = (p2 << 1) | (p1 >> 63);
        uint64_t r0 = (p0 >> 1) | (p1 << 63);
        uint64_t r1 = (p1 >> 1) | (p2 << 63);
        uint64_t r2 = (p2 >> 1);
        h[r][0] = p0 & l0 & r0;
        h[r][1] = p1 & l1 & r1;
        h[r][2] = p2 & l2 & r2;
    }
    dst[0] = {};
    dst[135] = {};
    for (int r = 1; r < 135; ++r) {
        dst[r][0] = h[r][0] & h[r - 1][0] & h[r + 1][0];
        dst[r][1] = h[r][1] & h[r - 1][1] & h[r + 1][1];
        dst[r][2] = h[r][2] & h[r - 1][2] & h[r + 1][2];
    }
}

inline uint64_t ChunkRowWord(Terrain::Chunk const* c, int row, int half) {
    if (!c || c->kind == Terrain::Kind::Empty) return 0ULL;
    if (c->kind == Terrain::Kind::Full) return ~0ULL;
    return (*c->bits)[size_t(row) * 2 + half];
}

inline uint64_t ComputeSignature(Terrain::Chunk const* grid[3][3], bool& allFull) {
    allFull = (grid[1][1] && grid[1][1]->kind == Terrain::Kind::Full);
    uint64_t sig = 1469598103934665603ULL;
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

} // namespace

void View::Init(RGBA8 bgColor) {
    clearColor = bgColor;
    skyFar = CreateStarfieldFar();
    skyNear = CreateStarfieldNear();
    starPanFarX = starPanFarY = 0.0;
    starPanNearX = starPanNearY = 0.0;
    hasPrevCam = false;

    scratchPixels.fill(kTransparent);

    // Pre-allocate the entire GPU texture pool once at startup -> zero runtime CreateCommittedResource stalls.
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
    for (auto& s : pool) {
        s.key = ~0ULL;
        s.signature = 0;
        s.lastUsedFrame = 0;
    }
    for (auto& fb : fallbackSlots) {
        fb.signature = 0;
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

void View::BakePixels(xx::Texture& tex, Terrain::Chunk const* grid[3][3]) {
    constexpr int S = Terrain::ChunkSize; // 128
    std::array<std::array<uint64_t, 3>, 136> p0{}, p1{}, p2{}, p3{}, p4{};

    for (int r = 0; r < 136; ++r) {
        int gy = 1, ly = r - 4;
        if (ly < 0) { gy = 0; ly += S; }
        else if (ly >= S) { gy = 2; ly -= S; }

        uint64_t leftHi = ChunkRowWord(grid[gy][0], ly, 1);
        uint64_t midLo = ChunkRowWord(grid[gy][1], ly, 0);
        uint64_t midHi = ChunkRowWord(grid[gy][1], ly, 1);
        uint64_t rightLo = ChunkRowWord(grid[gy][2], ly, 0);

        p0[r][0] = (leftHi >> 60) | (midLo << 4);
        p0[r][1] = (midLo >> 60) | (midHi << 4);
        p0[r][2] = (midHi >> 60) | ((rightLo & 0xFULL) << 4);
    }

    Erode8(p0, p1);
    Erode4(p1, p2);
    Erode8(p2, p3);
    Erode4(p3, p4);

    for (int y = 0; y < S; ++y) {
        int r = y + 4;
        RGBA8* dstRow = scratchPixels.data() + size_t(y) * S;
        for (int half = 0; half < 2; ++half) {
            auto extract = [&](std::array<std::array<uint64_t, 3>, 136> const& plane) -> uint64_t {
                return (plane[r][half] >> 4) | (plane[r][half + 1] << 60);
            };
            uint64_t b0 = extract(p0);
            RGBA8* dst = dstRow + half * 64;
            if (!b0) {
                std::fill_n(dst, 64, kTransparent);
                continue;
            }
            uint64_t b4 = extract(p4);
            if (b4 == ~0ULL) {
                std::fill_n(dst, 64, kPalette[5]);
                continue;
            }
            uint64_t b1 = extract(p1);
            uint64_t b2 = extract(p2);
            uint64_t b3 = extract(p3);
            int xBase = half * 64;
            for (int i = 0; i < 64; ++i) {
                int lvl = int((b0 >> i) & 1ULL) + int((b1 >> i) & 1ULL) +
                          int((b2 >> i) & 1ULL) + int((b3 >> i) & 1ULL) + int((b4 >> i) & 1ULL);
                dst[i] = ShadePixel(lvl, xBase + i, y);
            }
        }
    }
    tex.texture.Upload(scratchPixels.data(), S * 4, 0);
}

void View::BakeFlatPixels(xx::Texture& tex, Terrain::Chunk const* center) {
    constexpr int S = Terrain::ChunkSize;
    if (!center || center->kind == Terrain::Kind::Empty) {
        scratchPixels.fill(kTransparent);
    } else if (center->kind == Terrain::Kind::Full) {
        scratchPixels.fill(kPalette[5]);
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
                    std::fill_n(dst, 64, kPalette[5]);
                } else {
                    for (int i = 0; i < 64; ++i)
                        dst[i] = ((w >> i) & 1ULL) ? kPalette[5] : kTransparent;
                }
            }
        }
    }
    tex.texture.Upload(scratchPixels.data(), S * 4, 0);
}

void View::EnsureFallback(Terrain& world) {
    constexpr int lod = Terrain::FallbackLod;
    for (int cy = 0; cy < FallbackGrid; ++cy) {
        for (int cx = 0; cx < FallbackGrid; ++cx) {
            auto& fb = fallbackSlots[size_t(cy) * FallbackGrid + cx];
            Terrain::Chunk const* center = world.FindChunk(lod, cx, cy);
            if (!center || center->kind == Terrain::Kind::Empty) {
                fb.empty = true;
                fb.deepFull = false;
                fb.signature = 0;
                continue;
            }
            Terrain::Chunk const* grid[3][3]{};
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    grid[dy + 1][dx + 1] = (dx == 0 && dy == 0) ? center : world.FindChunk(lod, cx + dx, cy + dy);

            bool allFull = false;
            uint64_t sig = ComputeSignature(grid, allFull);
            fb.empty = false;
            fb.deepFull = allFull;
            if (allFull) {
                fb.signature = sig;
                continue;
            }
            if (fb.signature != sig) {
                if (!fb.hasTex) {
                    fb.tex = xx::LoadTexture(scratchPixels.data(), Terrain::ChunkSize, Terrain::ChunkSize, xx::TextureFormat::RGBA8);
                    fb.tex.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
                    fb.flatTex = xx::LoadTexture(scratchPixels.data(), Terrain::ChunkSize, Terrain::ChunkSize, xx::TextureFormat::RGBA8);
                    fb.flatTex.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
                    fb.hasTex = true;
                }
                BakePixels(fb.tex, grid);
                BakeFlatPixels(fb.flatTex, center);
                fb.signature = sig;
                ++bakedThisFrame;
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
        drawList.push_back({white, {0, 0, 1, 1}, {sx0, sy0}, {sw, sh}, kPalette[5]});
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

    EnsureFallback(world);

    // Pick LOD so each 128-cell chunk stays >= 144 screen pixels wide (1.125..2.25 px/cell, <= 448 chunks on 4K < PoolSize).
    int lod = 0;
    while (lod < Terrain::MaxLod && double(Terrain::ChunkWorldSize(lod)) * scale < 144.0) ++lod;
    activeLod = lod;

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

    // Fast path for LOD == FallbackLod: draw straight from permanent fallbackSlots (0 LRU pressure).
    if (lod == Terrain::FallbackLod) {
        for (auto const& cell : visibleCells) {
            auto& fb = fallbackSlots[size_t(cell.cy) * FallbackGrid + cell.cx];
            if (fb.empty) continue;
            ++visibleChunks;
            if (fb.deepFull || !fb.hasTex) {
                ++visibleDeepFull;
                drawList.push_back({white, {0, 0, 1, 1}, {cell.sx0, cell.sy0}, {cell.sw, cell.sh}, kPalette[5]});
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
        uint64_t sig = ComputeSignature(grid, allFull);
        if (allFull) {
            ++visibleChunks;
            ++visibleDeepFull;
            drawList.push_back({white, {0, 0, 1, 1}, {cell.sx0, cell.sy0}, {cell.sw, cell.sh}, kPalette[5]});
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
                BakePixels(slot.tex, grid);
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
            BakePixels(slot.tex, grid);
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

void View::Draw() {
    auto& game = *xx::GameBase::instance;
    // 1. Deep-space parallax starry nebula sky (2 fullscreen tiled quads).
    auto& qSky = game.Quad();
    qSky.DrawTilingOffset(&skyFar, skyFar.Rect(), {0.f, 0.f}, {0.f, 0.f}, skyScale, skyTiling, skyOffFar);
    qSky.DrawTilingOffset(&skyNear, skyNear.Rect(), {0.f, 0.f}, {0.f, 0.f}, skyScale, skyNearTiling, skyOffNear);

    // 2. Asteroid terrain chunks (premultiplied alpha over starry sky using engine default blend state).
    if (drawList.empty()) return;
    auto& q = game.QuadSimple();
    for (auto const& item : drawList) {
        q.Alloc(item.tex, 1, xx::QuadAnchorMode::TopLeft)->Fill(item.rect, item.pos, item.scale, 0.f, item.color);
    }
}

} // namespace terraex2
