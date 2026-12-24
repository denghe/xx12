#include "terrain.h"
#include "xx_rnd.h"

namespace terra {
namespace {

using namespace xx::literals;
using xx::RGBA8;
constexpr int W = Terrain::width, H = Terrain::height, T = Terrain::tile;
constexpr int seaLevel = 30;

// Smooth value noise on a wrapping lattice, sampled at different scales below.
struct Noise {
    float values[128][128];

    explicit Noise(xx::Rnd& rnd) {
        for (auto& row : values) for (auto& v : row) v = rnd.Next(-1.f, 1.f);
    }

    float operator()(float x, float y) const {
        int i = int(x), j = int(y);
        auto smooth = [](float t) { return t * t * (3 - 2 * t); };
        float u = smooth(x - i), v = smooth(y - j);
        auto row = [&](int r) {
            return std::lerp(values[r & 127][i & 127], values[r & 127][(i + 1) & 127], u);
        };
        return std::lerp(row(j), row(j + 1), v);
    }
};

// A low-resolution backdrop seen only through empty space above the surface.
xx::Texture MakeSky(Noise const& noise) {
    constexpr int w = W * 4, h = (seaLevel + 16) * 4;
    std::vector<RGBA8> pixels(w * h);
    for (int x = 0; x < w; ++x) {
        int farY = 87 + int(18 * noise(x / 38.f, 52) + 7 * noise(x / 11.f, 45));
        int nearY = 107 + int(14 * noise(x / 26.f, 40) + 4 * noise(x / 7.f, 48));
        for (int y = 0; y < h; ++y) {
            float t = std::min(1.f, y / 105.f);
            RGBA8 c{ uint8_t(51 + 174 * t), uint8_t(125 + 116 * t), uint8_t(198 + 41 * t), 255 };
            int dx = x - (w / 2 + 86), dy = y - 73;
            float cloud = noise(x / 27.f, y / 5.f) + 0.3f * noise(x / 8.f, y / 3.f);
            if (cloud > 0.69f) c = 0xe6f8ff_rgb;
            if (cloud > 0.83f) c = 0xfffdf2_rgb;
            if (dx * dx + dy * dy < 12 * 12) c = 0xfff7c4_rgb;
            if (y >= farY) c = 0x91bfd1_rgb;
            if (y >= nearY) c = 0x5498aa_rgb;
            pixels[y * w + x] = c;
        }
    }
    return xx::LoadTexture(pixels.data(), w, h, xx::TextureFormat::RGBA8);
}

// Sky and cave are empty cells with different backgrounds. Surface is a dirt skin.
enum Cell : uint8_t { Sky, Cave, Surface, Copper, Iron, Silver, Gold, Dirt };
constexpr int variants = 8;
enum Edge { Top = 1, Bottom = 2, Left = 4, Right = 8 };
constexpr int atlasCount = (Dirt + 16) * variants;
static_assert(atlasCount <= 256);

xx::Texture MakeAtlas(xx::Rnd& rnd) {
    constexpr int stride = atlasCount * T;
    std::vector<RGBA8> pixels(stride * T);
    // Shadow, midtone and highlight of each mineral inclusion.
    constexpr RGBA8 ores[][3] = {
        { 0x923927_rgb, 0xee7440_rgb, 0xffc18b_rgb },
        { 0x303346_rgb, 0x607896_rgb, 0xa0b8c9_rgb },
        { 0x567790_rgb, 0xb4e1ed_rgb, 0xf5ffff_rgb },
        { 0xb16620_rgb, 0xffbb25_rgb, 0xfff49a_rgb },
    };
    for (int index = variants; index < atlasCount; ++index) {
        int kind = index / variants;
        auto pixel = [&](int x, int y) -> RGBA8& { return pixels[y * stride + index * T + x]; };
        bool cave = kind == Cave;
        for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
            pixel(x, y) = cave ? 0x201b30_rgb : 0x89513e_rgb;
        }
        // Small irregular clods, with occasional light-catching upper edges.
        for (int i = 0; i < 16; ++i) {
            int x = rnd.Next(T), y = rnd.Next(T), length = rnd.Next(2, 6);
            RGBA8 body = cave ? 0x251f36_rgb : (rnd.Next<bool>() ? 0x774235_rgb : 0x995d43_rgb);
            for (int j = 0; j < length; ++j) {
                pixel((x + j) % T, y) = body;
                if (j && j < length - 1) pixel((x + j) % T, (y + 1) % T) = body;
            }
            if (!cave && i % 3 == 0) pixel(x, y) = 0xb77852_rgb;
        }
        if (cave) continue;
        if (kind == Surface) {
            for (int x = 0; x < T; ++x) {
                int depth = rnd.Next(3, 6);
                for (int y = 0; y < depth; ++y) {
                    pixel(x, y) = y == 0 ? 0xc2e45a_rgb : y == depth - 1 ? 0x43592c_rgb : 0x76ae38_rgb;
                }
                pixel(x, depth) = 0x633a2e_rgb;
            }
        } else if (kind >= Dirt) {
            int edges = kind - Dirt;
            for (int i = 0; i < T; ++i) {
                if (edges & Top) pixel(i, 0) = 0xb3724c_rgb;
                if (edges & Bottom) pixel(i, T - 1) = 0x4d2c2b_rgb;
                if (edges & Left) pixel(0, i) = 0x603530_rgb;
                if (edges & Right) pixel(T - 1, i) = 0x603530_rgb;
            }
        } else {
            auto& colors = ores[kind - Copper];
            int skip = rnd.Next(6);
            for (int i = 0; i < 4; ++i) {
                if (i == skip) continue;
                int r = rnd.Next(2, 4);
                int cx = r + (i % 2) * 7 + rnd.Next(9 - 2 * r);
                int cy = r + (i / 2) * 7 + rnd.Next(9 - 2 * r);
                for (int y = -r; y <= r; ++y) for (int x = -r; x <= r; ++x) {
                    if (std::abs(x) + std::abs(y) > r + 1) continue;
                    pixel(cx + x, cy + y) = colors[y == -r || x + y < -r + 1 ? 2 : x + y < r - 1 ? 1 : 0];
                }
            }
        }
    }
    return xx::LoadTexture(pixels.data(), stride, T, xx::TextureFormat::RGBA8);
}

} // namespace

void Terrain::Generate(uint64_t seed) {
    xx::Rnd rnd;
    rnd.SetSeed(seed);
    Noise noise(rnd);
    std::array<int, W> surface;
    std::vector<Cell> cells(W * H, Sky);
    for (int x = 0; x < W; ++x) {
        surface[x] = seaLevel + int(std::round(7 * noise(x / 39.f, 0) + 4 * noise(x / 13.f, 1)
                                            + 1.5f * noise(x / 5.f, 2)));
        cells[surface[x] * W + x] = Surface;
        for (int y = surface[x] + 1; y < H; ++y) {
            // Carve winding tunnels along noise contours, leaving a solid roof and floor.
            float field = noise(x / 16.f, y / 10.f) + 0.36f * noise(x / 6.f, y / 5.f)
                        + 0.12f * noise(x / 3.f, y / 2.f);
            bool hollow = y > surface[x] + 4 && y < H - 2 && std::abs(field) < 0.145f;
            cells[y * W + x] = hollow ? Cave : Dirt;
        }
    }
    start = { size.x * 0.5f, (surface[W / 2] + 8) * T };

    // Grow short veins through solid soil. Richer deposits become common at depth.
    for (int i = 0; i < W * (H - seaLevel) / 110; ++i) {
        int x = rnd.Next(W), y = rnd.Next(surface[x] + 3, H);
        int roll = rnd.Next(100) + std::min(40, (y - surface[x]) / 3);
        Cell ore = roll < 43 ? Copper : roll < 78 ? Iron : roll < 98 ? Silver : Gold;
        int dx = rnd.Next<bool>() ? 1 : -1;
        for (int n = rnd.Next(3, 9); n && x >= 0 && x < W && y > 0 && y < H - 1; --n) {
            if (cells[y * W + x] != Dirt) break;
            cells[y * W + x] = ore;
            if (rnd.Next<bool>() && cells[(y + 1) * W + x] == Dirt) cells[(y + 1) * W + x] = ore;
            x += dx;
            y += rnd.Next(-1, 2);
        }
    }

    // Shader_Tiled reads one atlas index and one RGBA multiplier per cell.
    std::vector<std::array<uint8_t, 2>> tiles(W * H);
    for (int i = 0; i < W * H; ++i) {
        int kind = cells[i];
        if (kind == Dirt) {
            int edges = 0;
            if (i >= W && cells[i - W] == Cave) edges |= Top;
            if (i + W < W * H && cells[i + W] == Cave) edges |= Bottom;
            if (i % W && cells[i - 1] <= Cave) edges |= Left;
            if (i % W < W - 1 && cells[i + 1] <= Cave) edges |= Right;
            kind += edges;
        }
        tiles[i] = { uint8_t(kind * variants + rnd.Next(variants)), 255 };
    }
    sky = MakeSky(noise);
    atlas = MakeAtlas(rnd);
    sky.SetParm(xx::TextureFilter::Nearest);
    atlas.SetParm(xx::TextureFilter::Nearest);
    map = xx::LoadTiledTexture(tiles.data(), W, H, { W, H });
}

} // namespace terra
