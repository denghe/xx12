#include "tiles.h"
#include <algorithm>
#include <cmath>

namespace terraex {
using namespace xx::literals;
namespace {

// Rotate a prototype about the cell centre. Adjacent cells always share a full edge.
Shape Outline(int mask, std::initializer_list<xx::XY> points, int turns = 0) {
    auto rotate = [turns](xx::XY p) {
        for (int i = 0; i < turns; ++i) p = {1-p.y,p.x};
        return p;
    };
    Shape result;
    auto a = rotate(*(points.end()-1));
    for (auto p : points) {
        auto b = rotate(p), d = b-a;
        auto n = xx::XY{d.y,-d.x}/std::sqrt(Dot(d,d));
        int side = !d.x ? (a.x ? Right : Left) : !d.y ? (a.y ? Down : Up) : 0;
        result.edges[result.count++] = {a,d,n,1/Dot(d,d),!(mask & side)};
        a = b;
    }
    return result;
}

Shape MakeShape(int mask) {
    if (!mask) return Outline(mask, {{.25,0},{.75,0},{1,.25},{1,.75},{.75,1},{.25,1},{0,.75},{0,.25}});
    for (int i = 0; i < 4; ++i) {
        if (mask == (Up << i))
            return Outline(mask, {{0,0},{1,0},{1,.625},{.625,1},{.375,1},{0,.625}},i);
        if (mask == ((1 << i) | (1 << ((i+1)%4))))
            return Outline(mask, {{0,0},{1,0},{1,1}},i);
    }
    // Opposing neighbours expose two parallel edges, three expose one, four none.
    return Outline(mask, {{0,0},{1,0},{1,1},{0,1}});
}

} // namespace

std::array<Shape,16> const shapes = [] {
    std::array<Shape,16> result;
    for (int i = 0; i < 16; ++i) result[i] = MakeShape(i);
    return result;
}();

bool Shape::Contains(xx::XY p) const {
    for (int i = 0; i < count; ++i) {
        auto& e = edges[i];
        if (Dot(p-e.start,e.normal) > 0) return false;
    }
    return true;
}

bool Shape::Intersect(xx::XY center, float radius, Contact& hit) const {
    // Inside: leave through the closest face. Outside: project onto finite
    // segments, including both endpoints (a plane alone gives false corner hits).
    float margin = -2.f, best = 1e20f;
    xx::XY closest{}, normal{};
    for (int i = 0; i < count; ++i) {
        auto& e = edges[i];
        auto d = center-e.start;
        float distance = Dot(d,e.normal);
        if (distance > radius) return false;
        if (distance > margin) { margin = distance; normal = e.normal; }
        auto point = e.start + e.delta*std::clamp(Dot(d,e.delta)*e.inverseLengthSquared,0.f,1.f);
        float sq = Dot(center-point,center-point);
        if (sq < best) { best = sq; closest = point; }
    }
    if (margin <= 0) hit = {center-normal*margin,normal,radius-margin};
    else {
        if (best > radius*radius) return false;
        float distance = std::sqrt(best);
        hit = {closest,distance > 0 ? (center-closest)/distance : normal,radius-distance};
    }
    return true;
}

TileAtlas::TileAtlas() {
    // A one-texel chipped lip, two bevel tones, then the speckled rock face.
    // Vary the shading, not the coverage, at the joins between tiles.
    constexpr int chips[]{0,1,1,0,0,0,1,0};
    for (int mask = 0; mask < 16; ++mask) {
        auto& shape = shapes[mask];
        auto rect = Rect(mask);
        // Duplicate the nearest texel on every side and corner, including alpha.
        // Rect() only exposes the interior, so the rendered size stays 8x8.
        for (int j = -extrude; j < tile+extrude; ++j) for (int i = -extrude; i < tile+extrude; ++i) {
            int x = std::clamp(i,0,tile-1), y = std::clamp(j,0,tile-1);
            xx::XY p{(x+.5f)/tile,(y+.5f)/tile};
            if (!shape.Contains(p)) continue;
            int index = (rect.y+j)*width + rect.x+i;
            float depth = 10;
            for (int edge = 0; edge < shape.count; ++edge) {
                auto& e = shape.edges[edge];
                if (!e.exposed) continue;
                float d = Dot(e.start-p,e.normal)*tile;
                int u = e.delta.x ? x : y;
                if (!e.delta.x || !e.delta.y) d -= chips[u]*.85f;
                depth = std::min(depth,d);
            }
            int k = x + y*8;
            bool fleck = k == 6 || k == 18 || k == 37 || k == 48 || k == 59;
            bool bright = (x*7+y*9+mask)%5 > 1;
            rock[index] = depth < 0 ? 0x303540_rgb : depth < .68f ? (bright ? 0xb5bec3_rgb : 0x818b91_rgb) :
                          depth < 1.75f ? 0x747e87_rgb : depth < (bright ? 2.7f : 3.4f) ? 0x424a54_rgb :
                          fleck ? 0x383e48_rgb : 0x20242c_rgb;
            cave[index] = depth < .7f ? 0x2b2c31_rgb : depth < 2.1f ? 0x171a20_rgb :
                          fleck ? 0x10141a_rgb : 0x07090d_rgb;
            if (depth < .6f) continue;
            if (k == 13 || k == 26 || k == 36) ore[index] = 0xfff6da_rgb;
            if (k == 18 || k == 27 || k == 37 || k == 44) ore[index] = 0xbababa_rgb;
            if (k == 21 || k == 34 || k == 45 || k == 51) ore[index] = 0x686868_rgb;
        }
    }
}

} // namespace terraex
