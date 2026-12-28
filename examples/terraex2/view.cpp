#include "view.h"
#include <algorithm>
#include <cmath>

namespace terraex2 {
using namespace xx::literals;
namespace {

using xx::RGBA8;

// 6-level depth palette from 4-pass 64-bit word-parallel erosion.
// Level 5 (deep interior) is uniform so DeepFull whiteTex quads match Mixed chunks with zero seam.
constexpr RGBA8 kPalette[6]{
    0x0b0f17_rgb, // 0: empty (overridden by clearColor)
    0x9eaab4_rgb, // 1: bright exposed rim (1px)
    0x697582_rgb, // 2: bevel step 2
    0x414a56_rgb, // 3: upper rock
    0x272e38_rgb, // 4: dark rock
    0x161b22_rgb  // 5: deep core (matches DeepFull solid quads)
};

inline RGBA8 ShadePixel(int level, int x, int y, RGBA8 bg) {
    if (level == 0) return bg;
    if (level == 5) return kPalette[5];
    RGBA8 c = kPalette[level];
    if (level >= 2) {
        int d = int(((uint32_t(x) * 73u ^ uint32_t(y) * 151u) & 3u)) - 1;
        c.r = uint8_t(int(c.r) + d * 3);
        c.g = uint8_t(int(c.g) + d * 3);
        c.b = uint8_t(int(c.b) + d * 3);
    }
    return c;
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

} // namespace

void View::Init(RGBA8 bgColor) {
    clearColor = bgColor;
    pool.clear();
    pool.reserve(PoolSize);
    keyToSlot.clear();
    drawList.reserve(512);
    frameCounter = 0;
}

void View::Reset() {
    for (auto& s : pool) {
        s.key = ~0ULL;
        s.signature = 0;
        s.lastUsedFrame = 0;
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
    if (int(pool.size()) < PoolSize) {
        int idx = int(pool.size());
        auto& slot = pool.emplace_back();
        slot.tex = xx::LoadTexture(scratchPixels.data(), Terrain::ChunkSize, Terrain::ChunkSize, xx::TextureFormat::RGBA8);
        slot.tex.SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
        slot.key = key;
        slot.signature = 0;
        slot.lastUsedFrame = frameCounter;
        keyToSlot.emplace(key, idx);
        return idx;
    }
    // Evict least-recently-used slot.
    int victim = 0;
    uint64_t oldest = pool[0].lastUsedFrame;
    for (int i = 1; i < int(pool.size()); ++i) {
        if (pool[i].lastUsedFrame < oldest) {
            oldest = pool[i].lastUsedFrame;
            victim = i;
        }
    }
    if (pool[victim].key != ~0ULL) keyToSlot.erase(pool[victim].key);
    pool[victim].key = key;
    pool[victim].signature = 0;
    pool[victim].lastUsedFrame = frameCounter;
    keyToSlot.emplace(key, victim);
    return victim;
}

void View::BakeChunk(TextureSlot& slot, Terrain const&, int, int, int, Terrain::Chunk const* grid[3][3]) {
    constexpr int S = Terrain::ChunkSize; // 128
    std::array<std::array<uint64_t, 3>, 136> p0{}, p1{}, p2{}, p3{}, p4{};

    // Fill 136x136 padded bitfield (4-bit halo on each side from the 3x3 neighbor grid).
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

    // 4-pass alternating 8/4-neighbor erosion -> smooth rounded 5-step depth shading in ~1 us.
    Erode8(p0, p1);
    Erode4(p1, p2);
    Erode8(p2, p3);
    Erode4(p3, p4);

    // Emit 128x128 RGBA8 pixels using 64-bit fast paths.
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
                std::fill_n(dst, 64, clearColor);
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
                dst[i] = ShadePixel(lvl, xBase + i, y, clearColor);
            }
        }
    }
    slot.tex.texture.Upload(scratchPixels.data(), S * 4, 0);
}

void View::Prepare(Terrain& world, double camX, double camY, double scale, xx::XY window) {
    ++frameCounter;
    drawList.clear();
    visibleChunks = 0;
    visibleMixed = 0;
    visibleDeepFull = 0;
    bakedThisFrame = 0;

    // Pick LOD so each 128-cell chunk stays >= 128 screen pixels wide (native 1:1 at scale >= 1).
    int lod = 0;
    while (lod < Terrain::MaxLod && double(Terrain::ChunkWorldSize(lod)) * scale < 128.0) ++lod;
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

    auto white = xx::GameBase::instance->whiteTex.tex.pointer;
    constexpr float invChunk = 1.f / float(Terrain::ChunkSize);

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

            Terrain::Chunk const* center = world.GetChunk(lod, cx, cy);
            if (!center || center->kind == Terrain::Kind::Empty) continue;
            ++visibleChunks;

            // Gather 3x3 neighbor pointers and compute signature.
            Terrain::Chunk const* grid[3][3]{};
            bool allFull = (center->kind == Terrain::Kind::Full);
            uint64_t sig = 1469598103934665603ULL;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    Terrain::Chunk const* nb = (dx == 0 && dy == 0) ? center : world.GetChunk(lod, cx + dx, cy + dy);
                    grid[dy + 1][dx + 1] = nb;
                    if (!nb || nb->kind != Terrain::Kind::Full) allFull = false;
                    uint64_t rev = nb ? (nb->revision ^ (uint64_t(nb->kind) << 60)) : 0ULL;
                    sig ^= rev + 0x9e3779b97f4a7c15ULL + (sig << 6) + (sig >> 2);
                }
            }
            if (!sig) sig = 1;

            // DeepFull fast path: zero chunk texture slot, zero bake, zero upload!
            if (allFull) {
                ++visibleDeepFull;
                drawList.push_back({white, {0, 0, 1, 1}, {sx0, sy0}, {sw, sh}, kPalette[5]});
                continue;
            }

            ++visibleMixed;
            uint64_t key = ChunkKey{uint8_t(lod), cx, cy}.Pack();
            int slotIdx = AcquireSlot(key);
            auto& slot = pool[slotIdx];
            if (slot.signature != sig) {
                BakeChunk(slot, world, lod, cx, cy, grid);
                slot.signature = sig;
                ++bakedThisFrame;
            }
            drawList.push_back({
                &slot.tex,
                {0, 0, uint16_t(Terrain::ChunkSize), uint16_t(Terrain::ChunkSize)},
                {sx0, sy0},
                {sw * invChunk, sh * invChunk},
                xx::RGBA8_White
            });
        }
    }
}

void View::Draw() {
    if (drawList.empty()) return;
    auto& game = *xx::GameBase::instance;
    // Opaque direct write (no alpha blend): skips 4K ROP read-modify-write.
    game.BlendFunc({xx::BlendFactor::One, xx::BlendFactor::Zero, xx::BlendOp::Add});
    auto& q = game.QuadSimple();
    for (auto const& item : drawList) {
        q.Alloc(item.tex, 1, xx::QuadAnchorMode::TopLeft)->Fill(item.rect, item.pos, item.scale, 0.f, item.color);
    }
    game.BlendFunc(game.blendDefault);
}

} // namespace terraex2
