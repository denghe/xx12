#include "minerals.h"
#include "../terra/bc6h.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

namespace {
using namespace terra_star;
using namespace terra_star::minerals;
using terra::Pattern;
constexpr float tau = 6.283185307f;
struct Color { float r, g, b; };
struct Pixel { uint8_t r, g, b, a; };
using Image = std::vector<Pixel>;

Color RGB(uint32_t c) { return {float(c>>16), float((c>>8)&255), float(c&255)}; }
Color operator*(Color a, float t) { return {a.r*t,a.g*t,a.b*t}; }
Color operator+(Color a, Color b) { return {a.r+b.r,a.g+b.g,a.b+b.b}; }
Color Mix(Color a, Color b, float t) { return a*(1-t)+b*t; }
uint8_t Byte(float f) { return uint8_t(std::clamp(f+.5f,0.f,255.f)); }
Pixel Pack(Color c, float a=1) { return {Byte(c.r*a),Byte(c.g*a),Byte(c.b*a),Byte(255*a)}; }

float Random(unsigned seed) {
    seed ^= seed >> 16; seed *= 0x7feb352du;
    seed ^= seed >> 15; seed *= 0x846ca68bu;
    return float(seed ^ (seed >> 16)) / 4294967296.f;
}

// The substrate has no up direction or perimeter. Fine specks, fault lines
// and mottled deposits vary per tile; the shader adds continuous world grain.
Pixel Ground(terra::Cell id, unsigned variant, int x, int y) {
    if (id == terra::Sky) return {};
    auto m = terra::materials[id];
    Color base = RGB(m.base), vein = RGB(m.accent);
    if (HasTreasure(id)) {
        base = Mix(RGB(0x333447), base, .12f);
        vein = RGB(0x73738a);
    }
    if (m.pattern == Pattern::Grass) base = RGB(0x3e6139);
    unsigned seed = id*7919 + variant*313;
    auto noise = [&](int step) {
        return Random(seed + (x/step)*107u + (y/step)*1831u + step*31u) - .5f;
    };
    float n = .45f*noise(8) + .35f*noise(4) + .24f*noise(2) + .13f*noise(1);
    float t = .08f + .28f*n;
    if (m.pattern == Pattern::Bands) {
        // Periodic phase at the four borders, with per-variant bends inside.
        float u = tau*(x+.5f)/size, v = tau*(y+.5f)/size;
        float seam = std::sin(u+2*v+std::sin(u)*.8f + std::sin(v+variant)*std::sin(v)*(1-std::cos(u))*.6f + n*.7f);
        if (seam > .77f) t += seam > .94f ? .23f : .09f;
    }
    if (noise(2) > .46f) t += .21f;
    if (m.pattern == Pattern::Grass) t += n > .04f ? .42f : .08f;
    return Pack(Mix(base,vein,t) * (.88f + .27f*n));
}

// Orthographic sections of minerals, looking straight at their crowns.
// All silhouettes are built in the tile plane. Dark girdles and the small
// contact shadows are separate: only the jewel moves when the rock breaks.
struct Jewel {
    Pattern pattern;
    Color body, ink, gleam;
    unsigned seed;
    float rotation, offsetX, offsetY, radius;
    int sides, satellites;

    Jewel(terra::Cell id, unsigned v) {
        auto m = terra::materials[id];
        pattern = m.pattern;
        auto pigment = RGB(m.accent);
        body = {pigment.r*pigment.r/255, pigment.g*pigment.g/255, pigment.b*pigment.b/255};
        ink = Mix(RGB(0x030614),RGB(m.base),.20f);
        gleam = Mix(body,RGB(0xfffff5),.74f);
        seed = id*1471+v*101;
        rotation = Random(seed)*tau;
        offsetX = (Random(seed+1)-.5f)*12;
        offsetY = (Random(seed+2)-.5f)*12;
        radius = 14.f+Random(seed+3)*5.f;
        sides = 5 + id%4;
        satellites = v%4;
    }

    // Polar coordinates relative to the perimeter of a regular polygon.
    Pixel Cut(float x, float y, float r, int count, float angle, unsigned salt) const {
        float sector = tau/count;
        float a = std::atan2(y,x)-angle;
        int k = int(std::floor(a/sector+.5f));
        float f = a/sector-k;
        float normal = angle+k*sector;
        float light = -.63f*std::cos(normal) - .77f*std::sin(normal);
        unsigned face = (k+2*count)%count;
        float jitter = Random(seed+salt+face*37);
        float d = std::sqrt(x*x+y*y)*std::cos(f*sector) / (r*std::cos(sector*.5f));
        if (pattern == Pattern::Metal || pattern == Pattern::Geode)
            d += .055f*std::sin(5*a)+.036f*std::cos(9*a+salt);
        if (d > 1+1.65f/r) return {};
        if (d > 1) return Pack(ink);
        Color dark = Mix(ink,body,.19f);
        Color c;
        if (pattern == Pattern::Geode) {
            // Agate rings and angular druse around a dark, broken central pocket.
            float rim = .39f + .21f*jitter - .16f*std::abs(f);
            if (d > .90f) c = Mix(dark,gleam,.22f+.12f*light);
            else if (d > .77f) c = Mix(ink,body,.52f);
            else if (d > .70f) c = Mix(body,gleam,.40f);
            else if (d > rim) c = f > 0 ? Mix(body,gleam,jitter*.91f) : Mix(dark,body,jitter);
            else c = d > rim-.14f ? dark : ink;
        } else if (pattern == Pattern::Metal) {
            float bevel = .61f + f*.27f;
            float streak = (x*.47f+y)/r;
            if (d > bevel) c = light > .24f ? Mix(body,gleam,light*.85f) : Mix(dark,body,.38f+.36f*light);
            else if (streak < -.24f) c = gleam;
            else if (streak > .18f) c = Mix(dark,body,.47f+.35f*jitter);
            else c = Mix(body,gleam,.06f+.12f*jitter);
        } else if (pattern == Pattern::Crystal) {
            // A hexagonal prism viewed down its axis, with a small offset apex.
            float slope = .61f + .38f*light + .21f*(jitter-.5f);
            c = light>.56f ? Mix(body,gleam,.62f*light) : Mix(dark,body,slope);
            if (d < .18f) c = gleam;
            else if (d > .84f-.34f*std::abs(f)) c = light > 0 ? dark : Mix(body,gleam,-light*.64f);
            else if (f < -.35f) c = Mix(c,gleam,.56f);
        } else {
            // Brilliant cut: flat table, triangular crown facets and girdle.
            float triangle = .45f+.94f*std::abs(f);
            if (d < .43f) c = Mix(body,gleam,.09f-.15f*(x+y)/r);
            else if (d < triangle) c = f < 0 ? Mix(body,gleam,.18f+.6f*jitter) : Mix(dark,body,.12f+.45f*jitter);
            else c = light > .22f ? Mix(body,gleam,.24f+.65f*light) : Mix(dark,body,.47f+.38f*light);
        }
        if (d > .89f && light > .53f) c = gleam;
        return Pack(c);
    }

    Pixel Paint(int px, int py) const {
        float x = px+.5f-size*.5f-offsetX, y = py+.5f-size*.5f-offsetY;
        if (pattern == Pattern::Metal || pattern == Pattern::Crystal) {
            // A compact nugget or crystal group. Satellite tips sit on all
            // sides of the central stone, never on a horizontal baseline.
            bool metal = pattern == Pattern::Metal;
            int n = metal ? 8 : 6;
            float r = radius*(satellites ? .69f : 1.f);
            float v = y*std::cos(rotation) - x*std::sin(rotation);
            float squash = metal ? 1.53f : 1.08f;
            auto main = Cut(x-v*(squash-1)*std::sin(rotation),y+v*(squash-1)*std::cos(rotation),r,n,rotation,0);
            if (main.a) return main;
            for (int j = 0; j < satellites; ++j) {
                float a = rotation+j*2.36f+Random(seed+j+8)*.78f;
                float distance = r*(1.04f+Random(seed+j+4)*.21f);
                auto part = Cut(x-distance*std::cos(a), y-distance*std::sin(a),
                                r*(.32f+.30f*Random(seed+j+12)), n, a+.39f, j+1);
                if (part.a) return part;
            }
            return {};
        }
        return Cut(x,y,radius,pattern == Pattern::Geode ? 13 : sides,rotation,0);
    }
};

void Store(Image& dest, Image const& frame, int id, int variant, int level) {
    int n = size>>level, e = extrude>>level, pitch = width>>level;
    int left = (variant*stride+extrude)>>level, top = (id*stride+extrude)>>level;
    for (int y=-e; y<n+e; ++y) for (int x=-e; x<n+e; ++x)
        dest[(top+y)*pitch+left+x] = frame[std::clamp(y,0,n-1)*n+std::clamp(x,0,n-1)];
}

void Shrink(Image& frame, int n) {
    for (int y=0; y<n; y+=2) for (int x=0; x<n; x+=2) {
        auto p = &frame[y*n+x];
        auto avg = [=](uint8_t Pixel::*channel) {
            return uint8_t((p[0].*channel + p[1].*channel + p[n].*channel + p[n+1].*channel + 2)/4);
        };
        frame[(y/2)*(n/2)+x/2] = {avg(&Pixel::r),avg(&Pixel::g),avg(&Pixel::b),avg(&Pixel::a)};
    }
}

void Bake(std::ofstream& out) {
    std::array<Image,levels> ground, jewels;
    std::array<Pixel,terra::materialCount> palette{};
    for (int l=0; l<levels; ++l) {
        ground[l].resize((width>>l)*(height>>l));
        jewels[l].resize(ground[l].size());
    }
    for (int id=1; id<terra::materialCount; ++id) {
        auto cell = terra::Cell(id);
        Color total{};
        for (int v=0; v<terra::variants; ++v) {
            Image base(size*size), top(size*size);
            Jewel jewel(cell,v);
            int area = 0;
            for (int y=0; y<size; ++y) for (int x=0; x<size; ++x) {
                int i = y*size+x;
                base[i] = Ground(cell,v,x,y);
                if (HasTreasure(cell)) top[i] = jewel.Paint(x,y);
                if (top[i].a) {
                    if (!x || !y || x==size-1 || y==size-1) throw std::runtime_error("clipped jewel");
                    ++area;
                }
                auto p = top[i].a ? top[i] : base[i];
                total = total + Color{float(p.r),float(p.g),float(p.b)};
            }
            if ((area > 150) != HasTreasure(cell)) throw std::runtime_error("invalid treasure mask");
            for (int l=0; l<levels; ++l) {
                Store(ground[l],base,id,v,l);
                Store(jewels[l],top,id,v,l);
                if (l+1<levels) { Shrink(base,size>>l); Shrink(top,size>>l); }
            }
        }
        auto average = total*(1.f/(size*size*terra::variants));
        if (HasTreasure(cell)) average = Mix(average,RGB(terra::materials[id].accent),.35f);
        palette[id] = Pack(average);
    }
    out.write(reinterpret_cast<char const*>(header.data()), sizeof(header));
    for (int l=0; l<levels; ++l) {
        int w=width>>l, h=height>>l;
        std::vector<terra::Block> blocks;
        blocks.reserve(w*h/16);
        for (int y=0; y<h; y+=4) for (int x=0; x<w; x+=4) {
            terra::Pixel pixels[16];
            for (int i=0; i<16; ++i) {
                auto p = ground[l][(y+i/4)*w+x+i%4];
                pixels[i] = {p.r,p.g,p.b};
            }
            blocks.push_back(terra::EncodeBlock(pixels,4));
        }
        out.write(reinterpret_cast<char const*>(blocks.data()), blocks.size()*sizeof(terra::Block));
    }
    for (auto& image : jewels) out.write(reinterpret_cast<char const*>(image.data()), image.size()*sizeof(Pixel));
    out.write(reinterpret_cast<char const*>(palette.data()), sizeof(palette));
}
} // namespace

int wmain(int argc, wchar_t** argv) try {
    if (argc != 2) return 1;
    std::filesystem::path path(argv[1]), temp = path;
    temp += L".tmp";
    std::ofstream out;
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.open(temp, std::ios::binary);
    Bake(out);
    out.close();
    std::filesystem::rename(temp,path);
    std::printf("Terra Star Ship 2: %d materials x %d variants, ground + treasure, %d levels\n",
                terra::materialCount,terra::variants,minerals::levels);
    return 0;
} catch (std::exception const& e) {
    std::fprintf(stderr,"Mineral atlas: %s\n",e.what());
    return 1;
}
