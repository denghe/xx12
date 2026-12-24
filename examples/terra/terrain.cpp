#include "terrain.h"
#include "xx_gamebase.h"
#include "xx_rnd.h"
#include <fstream>

namespace terra {
namespace {

using xx::RGBA8;
constexpr int W = Terrain::width, H = Terrain::height, T = Terrain::tile;
constexpr int seaLevel = 30;

// A world-space lattice keeps terrain continuous across chunk boundaries.
uint32_t Mix(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}

struct Noise {
    uint32_t seed;

    explicit Noise(uint64_t s) : seed(Mix(uint32_t(s)) ^ uint32_t(s >> 32)) {}
    static float Smooth(float t) { return t * t * (3 - 2 * t); }
    float Value(int x, int y) const {
        return Mix(seed ^ (x * 0x9e3779b9u + y * 0x85ebca6bu)) * (2.f / 4294967296.f) - 1.f;
    }

    float operator()(float x, float y) const {
        int i = int(x), j = int(y);
        float u = Smooth(x - i), v = Smooth(y - j);
        auto row = [&](int r) {
            return std::lerp(Value(i, r), Value(i + 1, r), u);
        };
        return std::lerp(row(j), row(j + 1), v);
    }

    // Interpolate each lattice column once per row instead of four hashes per cell.
    template<int X, int Y>
    void AddRow(float* row, int y, float amplitude) const {
        int j = y / Y;
        float v = Smooth(float(y % Y) / Y);
        auto column = [&](int i) {
            float a = Value(i, j);
            return (a + v * (Value(i, j + 1) - a)) * amplitude;
        };
        float a = column(0);
        for (int x = 0; x < W; x += X) {
            float b = column(x / X + 1);
            for (int k = 0; k < X && x + k < W; ++k)
                row[x + k] += a + Smooth(float(k) / X) * (b - a);
            a = b;
        }
    }
};

// Emphasize deposits on the overview using the offline baker's palette.
constexpr auto palette = [] {
    std::array<RGBA8, cellCount> colors{};
    for (int i = 0; i < cellCount; ++i) {
        auto& m = materials[MaterialId(Cell(i))];
        auto c = m.pattern == Pattern::Rock || m.pattern == Pattern::Bands || i == Sky ? m.base : m.accent;
        colors[i] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c), 255};
    }
    return colors;
}();

} // namespace

void Terrain::Generate() {
    Noise noise(seed);
    Noise strata(seed ^ 0xa31bc9d2);
    std::vector<int> surface(W);
    for (int x = 0; x < W; ++x) {
        surface[x] = seaLevel + int(std::round(7 * noise(x / 39.f, 0) + 4 * noise(x / 13.f, 1)
                                            + 1.5f * noise(x / 5.f, 2)));
    }
    start = { size.x * 0.5f, (surface[W / 2] + 8) * T };
    // Rows are independent. Workers only write to their own chunk rows.
    std::atomic<int> nextRow{};
    auto generate = [&] {
        std::vector<float> field(W), rock(W), folds(W);
        for (;;) {
            int cy = nextRow++;
            if (cy >= rows) break;
            for (int y = cy * side; y < std::min(H, (cy + 1) * side); ++y) {
                std::fill(field.begin(), field.end(), 0.f);
                noise.AddRow<16, 10>(field.data(), y, 1.f);
                noise.AddRow<6, 5>(field.data(), y, 0.36f);
                noise.AddRow<3, 2>(field.data(), y, 0.12f);
                std::fill(rock.begin(), rock.end(), 0.f);
                strata.AddRow<48, 18>(rock.data(), y, 1.f);
                strata.AddRow<13, 6>(rock.data(), y, .23f);
                std::fill(folds.begin(), folds.end(), 0.f);
                strata.AddRow<620, 390>(folds.data(), y, 1.f);
                strata.AddRow<175, 130>(folds.data(), y, .34f);
                float deep = std::clamp((y - 65) / 300.f, 0.f, 1.f);
                for (int x = 0; x < W; ++x) {
                    int depth = y - surface[x];
                    bool hollow = depth > 4 && y < H - 2 && std::abs(field[x]) < 0.145f;
                    Cell kind = depth < 0 ? Sky : depth == 0 ? Surface : hollow ? Cave : Dirt;
                    if (kind == Dirt && depth > 3 && depth + rock[x]*6 > 7) {
                        // Broad folds break up the horizontal repeat on the overview.
                        float stratum = y + 24 + rock[x]*14 + deep * (folds[x]*290 - (y-65)*.78f);
                        int layer = int(stratum / 10 + 48);
                        kind = Cell(firstRock + layer % (firstMetal - firstRock));
                    }
                    chunks[Id(x, y)].cells[Index(x, y)] = kind;
                }
            }
        }
    };
    std::vector<std::jthread> workers;
    auto threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    for (unsigned i = 1; i < threads; ++i) workers.emplace_back(generate);
    generate();
    workers.clear(); // Join before growing veins across chunk boundaries.

    // All families occur near the surface. Crystals become more common at depth.
    // Veins are partitioned into fixed X-strips. A worker owns one strip, so it
    // can update cells directly without locks; a vein stops at the strip edge.
    auto host = [](Cell c) { return c == Dirt || (c >= firstRock && c < firstMetal); };
    constexpr int stripCount = 8;
    std::atomic<int> nextStrip{};
    auto growVeins = [&] {
        for (;;) {
            int strip = nextStrip.fetch_add(1, std::memory_order_relaxed);
            if (strip >= stripCount) return;
            int x0 = strip * W / stripCount, x1 = (strip + 1) * W / stripCount;
            xx::Rnd rnd;
            rnd.SetSeed(seed ^ (uint64_t(strip + 1) * 0x9e3779b97f4a7c15ull));
            int attempts = (x1 - x0) * (H - seaLevel) / 66;
            for (int i = 0; i < attempts; ++i) {
                int x = rnd.Next(x0, x1), y = rnd.Next(surface[x] + 3, H);
                int roll = rnd.Next(100);
                if (roll >= 11) roll += std::min(14, (y - surface[x]) / 25);
                Cell ore = Cell(roll < 11 ? rnd.Next(int(Copper), int(Gold)+1) : roll < 39 ? rnd.Next(firstMetal, firstGem)
                                : roll < 74 ? rnd.Next(firstGem, firstCrystal) : rnd.Next(firstCrystal, materialCount));
                int dx = rnd.Next<bool>() ? 1 : -1;
                for (int n = rnd.Next(3, 9); n && x >= x0 && x < x1 && y > 0 && y < H - 1; --n) {
                    if (!host(Get(x, y))) break;
                    chunks[Id(x, y)].cells[Index(x, y)] = ore;
                    if (rnd.Next<bool>() && host(Get(x, y + 1))) chunks[Id(x, y + 1)].cells[Index(x, y + 1)] = ore;
                    x += dx;
                    y += rnd.Next(-1, 2);
                }
            }
        }
    };
    std::vector<std::jthread> veinWorkers;
    auto veinThreads = std::clamp(std::thread::hardware_concurrency(), 1u, unsigned(stripCount));
    for (unsigned i = 1; i < veinThreads; ++i) veinWorkers.emplace_back(growVeins);
    growVeins();
    veinWorkers.clear();
}

Area Area::Brush(int x, int y, int radius) {
    return { std::max(0, x - radius), std::max(0, y - radius),
             std::min(W, x + radius + 1), std::min(H, y + radius + 1) };
}

void Terrain::Dig(Area area) {
    for (int y = area.y0; y < area.y1; ++y) {
        for (int x = area.x0; x < area.x1; ++x) {
            auto& chunk = chunks[Id(x, y)];
            auto& cell = chunk.cells[Index(x, y)];
            if (Empty(cell)) continue;
            cell = Cave;
            ++chunk.revision;
            chunk.renderDirty = chunk.overviewDirty = overviewDirty = true;
            // A neighbouring chunk may change visually without needing a save.
            if (x > 0 && x % side == 0) chunks[Id(x - 1, y)].renderDirty = true;
            if (x + 1 < W && (x + 1) % side == 0) chunks[Id(x + 1, y)].renderDirty = true;
            if (y > 0 && y % side == 0) chunks[Id(x, y - 1)].renderDirty = true;
            if (y + 1 < H && (y + 1) % side == 0) chunks[Id(x, y + 1)].renderDirty = true;
        }
    }
}

uint16_t Terrain::TileIndex(int x, int y) const {
    Cell kind = MaterialId(Get(x, y));
    // BC6H has no alpha. TiledEx renders an out-of-range index as transparent.
    if (kind == Sky) return UINT16_MAX;
    int edges = 0;
    if (!Empty(kind)) {
        if (y && Empty(Get(x, y - 1))) edges |= Top;
        if (y + 1 < H && Empty(Get(x, y + 1))) edges |= Bottom;
        if (x && Empty(Get(x - 1, y))) edges |= Left;
        if (x + 1 < W && Empty(Get(x + 1, y))) edges |= Right;
    }
    auto variant = Mix(uint32_t(seed) ^ uint32_t(y * W + x)) % variants;
    return uint16_t(kind * atlasCols + edges * variants + variant);
}

void TerrainView::LoadAssets() {
    std::wstring exe(32768, L'\0');
    auto n = GetModuleFileNameW(nullptr, exe.data(), DWORD(exe.size()));
    if (!n || n >= exe.size()) throw std::runtime_error("Terra: cannot locate executable");
    exe.resize(n);
    std::ifstream file(std::filesystem::path(exe).parent_path() / assetName, std::ios::binary);
    auto header = assetHeader;
    if (!file.read(reinterpret_cast<char*>(header.data()), sizeof(header)) || header != assetHeader)
        throw std::runtime_error("Terra: missing or incompatible terra.bc6h");
    std::vector<char> blocks;
    auto load = [&](xx::Texture& tex, int w, int h, int count) {
        tex.texture.Init(w, h, DXGI_FORMAT_BC6H_UF16, false, 1, {}, count);
        tex.size = {w,h};
        tex.SetParm(xx::TextureFilter::Linear);
        for (int l = 0; l < count; ++l, w /= 2, h /= 2) {
            blocks.resize(w * h); // 16 bytes per 4x4 block, all levels are block-aligned.
            if (!file.read(blocks.data(), blocks.size())) throw std::runtime_error("Terra: truncated terra.bc6h");
            tex.texture.Upload(blocks.data(), w / 4 * 16, l);
        }
    };
    load(atlas, atlasWidth, atlasHeight, levels);
    load(sky, skyWidth, skyHeight, 1);
    sky.SetParm(xx::TextureFilter::Linear, xx::TextureFilter::Linear, xx::TextureWrap::Repeat, xx::TextureWrap::Clamp);
    tiles.resize(Terrain::side * Terrain::side);
}

void TerrainView::BuildOverview(Terrain& world) {
    constexpr int step = overviewStep, side = Terrain::side, w = W / step, h = H / step;
    static_assert(W % step == 0 && H % step == 0 && side % step == 0);
    overviewPixels.resize(w * h);
    for (int id = 0; id < int(world.chunks.size()); ++id) {
        auto& chunk = world.chunks[id];
        if (!chunk.overviewDirty) continue;
        int ox = id % Terrain::cols * side, oy = id / Terrain::cols * side;
        for (int y = 0; y < side && oy + y < H; y += step) {
            for (int x = 0; x < side && ox + x < W; x += step) {
                unsigned r{}, g{}, b{};
                for (int dy = 0; dy < step; ++dy) for (int dx = 0; dx < step; ++dx) {
                    auto c = palette[chunk.cells[(y + dy) * side + x + dx]];
                    r += c.r; g += c.g; b += c.b;
                }
                constexpr int count = step * step;
                overviewPixels[(oy + y) / step * w + (ox + x) / step] = {
                    uint8_t(r / count), uint8_t(g / count), uint8_t(b / count), 255 };
            }
        }
        chunk.overviewDirty = false;
    }
    world.overviewDirty = false;
}

void TerrainView::Update(Terrain& world, xx::Camera const& camera) {
    constexpr int side = Terrain::side, cols = Terrain::cols, pixels = side * T;
    scale = camera.scale;
    origin = camera.ToScreenPos({});
    auto from = camera.original + camera.offset;
    auto to = camera.original - camera.offset;
    int x0 = std::max(0, int(from.x / pixels)), y0 = std::max(0, int(from.y / pixels));
    int x1 = std::min(cols, int(std::ceil(to.x / pixels)));
    int y1 = std::min(Terrain::rows, int(std::ceil(to.y / pixels)));
    visible.clear();
    if (T * scale < 1.f || (x1 - x0) * (y1 - y0) > 128) {
        constexpr int w = W / overviewStep, h = H / overviewStep;
        bool changed = world.overviewDirty;
        if (changed) BuildOverview(world);
        if (!overview.texture) {
            overview = xx::LoadTexture(overviewPixels.data(), w, h, xx::TextureFormat::RGBA8);
            overview.SetParm(xx::TextureFilter::Linear);
        } else if (changed) overview.texture.Upload(overviewPixels.data(), w * sizeof(RGBA8));
        return;
    }
    skyScale = { Terrain::size.x * scale / sky.size.x, 4.f * scale };
    skyTiling = { Terrain::size.x / (sky.size.x * 4), 1 };
    constexpr float ratio = float(tilePixels) / T;
    atlasScale = scale / ratio;
    mipLevel = std::clamp(std::round(-std::log2(atlasScale)), 0.f, float(levels-1));
    // Retain one warm ring, without growing the GPU cache during long drags.
    std::erase_if(maps, [&](auto const& entry) {
        int cx = entry.first % cols, cy = entry.first / cols;
        return cx < x0 - 1 || cy < y0 - 1 || cx > x1 || cy > y1;
    });
    for (int cy = y0; cy < y1; ++cy) for (int cx = x0; cx < x1; ++cx) {
        int id = cy * cols + cx, ox = cx * side, oy = cy * side;
        int w = std::min(side, W - ox), h = std::min(side, H - oy);
        auto& chunk = world.chunks[id];
        auto& map = maps[id];
        if (!map.texture || chunk.renderDirty) {
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
                tiles[y * w + x] = world.TileIndex(ox + x, oy + y);
            if (!map.texture) map = xx::LoadTiledTextureEx(tiles.data(), w, h);
            else map.texture.Upload(tiles.data(), w * sizeof(uint16_t));
            chunk.renderDirty = false;
        }
        xx::XY center{ (ox + w * .5f) * T, (oy + h * .5f) * T };
        visible.push_back({ id, (center - from) * ratio });
    }
}

void TerrainView::Draw() {
    auto& game = *xx::GameBase::instance;
    if (visible.empty()) {
        game.Quad().Draw(&overview, overview.Rect(), origin, 0, overviewStep * T * scale);
        return;
    }
    game.Quad().DrawEx(&sky, sky.Rect(), origin, 0, skyScale, skyTiling);
    auto& shader = game.TiledEx();
    for (auto& v : visible) {
        auto item = shader.Alloc(&atlas, &maps.at(v.id));
        item->Fill(v.pos, atlasScale, tilePixels);
        item->mipLevel = mipLevel;
    }
}

} // namespace terra
