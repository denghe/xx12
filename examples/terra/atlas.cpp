#include "materials.h"
#include "bc6h.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

namespace terra {
namespace {

// Fixed seed, independent of world generation and save games.
uint32_t state = 12497;
std::array<Pixel, materialCount> overviewTotals{};
std::array<uint32_t, materialCount> overviewSamples{};
int Random(int n) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return int(state % n);
}
Pixel Color(uint32_t c) { return {int(c >> 16), int(c >> 8 & 255), int(c & 255)}; }
Pixel Mix(Pixel a, Pixel b, int percent) {
    auto channel = [=](int x, int y) { return x + (y - x) * percent / 100; };
    return {channel(a.r,b.r), channel(a.g,b.g), channel(a.b,b.b)};
}
Pixel Shade(Pixel c, int light) {
    return light < 0 ? Mix(c, {}, -light) : Mix(c, {255,250,235}, light);
}

constexpr int N = tilePixels;
struct Tile {
    Pixel pixels[N * N];
    Pixel& At(int x, int y) { return pixels[y * N + x]; }

    void Rock(Pixel base, Pixel accent, bool bands, bool cave) {
        // Staggered bedding, with small chips crossing the strata.
        for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
            int layer = (y + int(3 * std::sin(.098175f * x) + 2 * std::sin(.19635f * x)) + N) % 16;
            int vein = bands ? (layer < 2 ? 45 : layer < 5 ? 26 : layer == 15 ? -16 : 0) : 0;
            At(x,y) = Shade(Mix(base, accent, vein), Random(7) - 4);
        }
        for (int i = 0; i < 130; ++i) {
            int cx = Random(N), cy = Random(N), w = 1 + Random(i < 28 ? 9 : 4);
            int h = 1 + Random(1 + w / 2), tilt = Random(3) - 1;
            int amount = Random(100) - 55;
            for (int j = -h; j <= h; ++j) for (int k = -w; k <= w; ++k) {
                int d = std::abs(k) * h + std::abs(j) * w;
                if (d > w * h + w / 2) continue;
                auto& p = At((cx + k + N) % N, (cy + j + k * tilt / 4 + N) % N);
                auto color = amount > 0 ? Mix(base, accent, amount) : Shade(base, amount / 2);
                bool rim = d >= w*h - w/3;
                int light = rim && j < 0 && k <= 0 ? 13 : rim && j > 0 ? -20 : 0;
                p = Mix(p, Shade(color, cave ? light / 4 : light), bands ? 42 : 85);
            }
        }
    }

    void Grass(Pixel green) {
        for (int x = 0; x < N; ++x) {
            int h = 11 + int(3 * std::sin(.19635f * x)) + Random(5);
            if (Random(5) == 0) {
                int u = x;
                for (int y = h; y < h + 18; ++y) {
                    u = (u + Random(3) - 1 + N) % N;
                    At(u,y) = Shade({192,122,61}, 10 - y);
                }
            }
            for (int y = 0; y <= h; ++y) {
                int light = y < 2 ? 44 : y < 6 ? 6 : y < h - 3 ? -12 : -38;
                At(x,y) = y == h ? Pixel{73,45,38} : Shade(green, light + Random(19) - 9);
            }
        }
    }

    // Bevelled nuggets, cut stones and elongated six-sided crystal points.
    void Inclusion(int cx, int cy, int w, int h, int lean, Pixel c, Pattern pattern) {
        bool crystal = pattern == Pattern::Crystal, metal = pattern == Pattern::Metal;
        for (int j = -h - 2; j <= h + 3; ++j) for (int i = -w - 2; i <= w + 2; ++i) {
            int x = cx + i + j * lean / h, y = cy + j;
            if (x < 0 || y < 0 || x >= N || y >= N) continue;
            int u = i * 100 / w, v = j * 100 / h, a = std::abs(u), b = std::abs(v);
            int d = std::max({a, b, (a + b) * 2 / 3});
            if (crystal) d = std::max(a, b + a / 3);
            if (metal) d += ((i + j + 40) / 3 % 3) * 6;
            auto& p = At(x,y);
            if (d > 100) {
                if (d < 119) p = Shade(p, -58);
                continue;
            }
            int light;
            if (crystal) {
                light = u < -30 ? 24 : u < 18 ? -4 : -42;
                if (v < -60 + a / 4) light = u < 0 ? 70 : 34;
                if (v > 45) light -= 22;
                if (std::abs(u + 30) < 8) light = 68;
            } else if (metal) {
                light = v < -35 ? 36 : u + v < 15 ? 4 : -32;
                light += Random(15) - 7;
            } else {
                light = b > a ? (v < 0 ? 44 : -38) : (u < 0 ? 15 : -24);
                if (a + b < 72) light = u + v < -16 ? 28 : -5;
                if (std::abs(a - b) < 8 && v < 0) light = 77;
            }
            if (d > 86) light = u + v < -22 ? 73 : -54;
            p = Shade(c, light);
            if (light >= 68) p = Mix(p, {367,361,350}, 44);
        }
    }

    void Paint(int id) {
        auto [name, pattern, ground, tint] = materials[id];
        auto base = Color(ground), accent = Color(tint);
        bool stone = pattern == Pattern::Rock || pattern == Pattern::Bands;
        Rock(base, stone ? accent : Mix(base, accent, 32), pattern == Pattern::Bands, id == Cave);
        if (stone) return;
        if (pattern == Pattern::Grass) { Grass(accent); return; }
        if (pattern == Pattern::Geode) {
            int cx = 28 + Random(8), cy = 28 + Random(8);
            for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
                float a = std::atan2(float(y-cy), float(x-cx));
                int r = int(std::hypot(float(x-cx), float(y-cy)) + 2*std::sin(5*a) + std::sin(9*a));
                if (r > 26) continue;
                int light = r > 23 ? -52 : r > 21 ? 44 : r > 18 ? -14 : r > 16 ? 65 : -30;
                At(x,y) = r < 11 ? Shade(base,-55) : Shade(accent, light + Random(15) - 7);
            }
            for (int i = 0; i < 11; ++i) {
                float a = i * .5712f;
                Inclusion(cx + int(13*std::cos(a)), cy + int(13*std::sin(a)), 3 + Random(4), 4 + Random(4), 1, accent, Pattern::Gem);
            }
        } else if (pattern == Pattern::Crystal) {
            Inclusion(17,37, 8, 15 + Random(6), 8, accent, pattern);
            Inclusion(46,37, 9, 14 + Random(8), -7, accent, pattern);
            Inclusion(30 + Random(6),28, 9 + Random(4), 22 + Random(5), Random(9)-4, accent, pattern);
            Inclusion(26,46, 6, 11, 4, accent, pattern);
        } else {
            int count = pattern == Pattern::Metal ? 9 : 4;
            int pitch = count == 9 ? 21 : 32, skip = Random(count + 2);
            for (int i = 0; i < count; ++i) {
                if (i == skip) continue;
                int x = (i % (N / pitch)) * pitch + pitch / 2 + Random(9) - 4;
                int y = (i / (N / pitch)) * pitch + pitch / 2 + Random(9) - 4;
                int r = pitch / 2 - 7 + Random(6);
                Inclusion(x,y,r,r + Random(5) - 2,Random(5) - 2,accent,pattern);
            }
        }
        if (pattern != Pattern::Metal) {
            int x = 12 + Random(40), y = 9 + Random(32);
            for (int i = -6; i <= 6; ++i) {
                Pixel spark = Mix(accent, {395,389,378}, 100 - 14*std::abs(i));
                At(x,y+i) = spark;
                At(x+i/2,y) = spark;
            }
        }
    }

    void Rim(int mask, bool grass) {
        for (int i = 0; i < N; ++i) for (int j = 0; j < 4; ++j) {
            auto edge = [&](int x, int y, int light) { At(x,y) = Shade(At(x,y), light * (4-j) / 4); };
            if ((mask & Top) && !grass) edge(i,j,45);
            if (mask & Bottom) edge(i,N-1-j,-65);
            if (mask & Left) edge(j,i,-28);
            if (mask & Right) edge(N-1-j,i,-49);
        }
    }

    void Shrink(int n) {
        for (int y = 0; y < n; y += 2) for (int x = 0; x < n; x += 2) {
            At(x/2,y/2) = Mix(Mix(At(x,y), At(x+1,y), 50), Mix(At(x,y+1), At(x+1,y+1), 50), 50);
        }
    }
};

using Image = std::vector<Block>;
void BakeAtlas(std::ofstream& file) {
    std::array<Image,levels> atlas;
    for (int l = 0; l < levels; ++l) atlas[l].resize((atlasWidth >> (l+2)) * (atlasHeight >> (l+2)), Block{3,0});
    for (int id = Cave; id < materialCount; ++id) for (int v = 0; v < variants; ++v) {
        Tile base;
        base.Paint(id);
        for (auto p : base.pixels) {
            overviewTotals[id].r += p.r;
            overviewTotals[id].g += p.g;
            overviewTotals[id].b += p.b;
        }
        overviewSamples[id] += uint32_t(std::size(base.pixels));
        for (int mask = 0; mask < 16; ++mask) {
            Tile tile = base;
            tile.Rim(mask, id == Surface);
            for (int l = 0; l < levels; ++l) {
                int side = N >> (l+2), stride = atlasCols * side;
                for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
                    int offset = (id*side + y)*stride + v*side + x;
                    bool changed = ((mask & Top) && !y) || ((mask & Bottom) && y == side-1)
                                || ((mask & Left) && !x) || ((mask & Right) && x == side-1);
                    atlas[l][offset + mask*variants*side] = mask && !changed ? atlas[l][offset]
                        : EncodeBlock(&tile.At(x*4,y*4), N);
                }
                if (l + 1 < levels) tile.Shrink(N >> l);
            }
        }
    }
    for (auto& data : atlas) file.write(reinterpret_cast<char*>(data.data()), data.size()*sizeof(Block));
}

void BakeOverviewPalette(std::ofstream& file) {
    std::array<uint8_t, overviewPaletteBytes> palette{};
    auto sky = materials[Sky].base;
    palette[Sky * 4 + 0] = uint8_t(sky >> 16);
    palette[Sky * 4 + 1] = uint8_t(sky >> 8);
    palette[Sky * 4 + 2] = uint8_t(sky);
    palette[Sky * 4 + 3] = 255;
    for (int id = Cave; id < materialCount; ++id) {
        auto average = [id](int Pixel::*channel) {
            return std::clamp(overviewTotals[id].*channel / int(overviewSamples[id]), 0, 255);
        };
        palette[id * 4 + 0] = uint8_t(average(&Pixel::r));
        palette[id * 4 + 1] = uint8_t(average(&Pixel::g));
        palette[id * 4 + 2] = uint8_t(average(&Pixel::b));
        palette[id * 4 + 3] = 255;
    }
    file.write(reinterpret_cast<char const*>(palette.data()), palette.size());
}

void BakeSky(std::ofstream& file) {
    std::vector<Pixel> sky(skyWidth * skyHeight);
    for (int x = 0; x < skyWidth; ++x) {
        float a = x * 6.2831853f / skyWidth;
        int farY = 83 + int(13*std::sin(9*a) + 7*std::cos(23*a) + 3*std::sin(71*a));
        int nearY = 106 + int(12*std::cos(13*a) + 4*std::sin(47*a));
        for (int y = 0; y < skyHeight; ++y) {
            auto c = Mix(Color(0x3873ce), Color(0xffebba), std::min(100, y));
            float clouds = std::sin(9*a+y*.07f) + std::cos(15*a-y*.13f) + .4f*std::sin(47*a+y*.45f);
            if (clouds > 1.34f) c = Mix(c, Color(0xfff9ec), clouds > 1.48f ? 92 : 56);
            if (y >= farY) c = Color(0x90afcc);
            if (y >= nearY) c = Color(0x4a8da2);
            sky[y*skyWidth+x] = c;
        }
    }
    for (int y = 0; y < skyHeight; y += 4) for (int x = 0; x < skyWidth; x += 4) {
        auto block = EncodeBlock(&sky[y*skyWidth+x], skyWidth);
        file.write(reinterpret_cast<char*>(&block), sizeof(block));
    }
}

} // namespace
} // namespace terra

int wmain(int argc, wchar_t** argv) try {
    using namespace terra;
    if (argc > 2) { std::fprintf(stderr, "Usage: terra_atlas [output.bc6h]\n"); return 1; }
    std::filesystem::path path = argc == 2 ? std::filesystem::path(argv[1]) : std::filesystem::path(argv[0]).parent_path() / assetName;
    auto temp = path;
    temp += L".tmp";
    std::ofstream out;
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.open(temp, std::ios::binary);
    out.write(reinterpret_cast<char const*>(assetHeader.data()), sizeof(assetHeader));
    BakeAtlas(out);
    BakeOverviewPalette(out);
    BakeSky(out);
    out.close();
    std::filesystem::rename(temp, path);
    std::printf("Terra BC6H: %d materials, %dx%d, %d levels + sky\n", materialCount, atlasWidth, atlasHeight, levels);
    return 0;
} catch (std::exception const& e) {
    std::fprintf(stderr, "terra_atlas: %s\n", e.what());
    return 1;
}
