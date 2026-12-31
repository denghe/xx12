#include "tile_fracture.h"
#include "universe.h"
#include "xx_rnd.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <utility>

namespace terra_star {
namespace {

using xx::XY;

constexpr float quantScale = 2048.f;

float Dot(XY a, XY b) { return a.x*b.x + a.y*b.y; }
double Cross(XY a, XY b) { return double(a.x)*b.y - double(a.y)*b.x; }
double Cross(XY a, XY b, XY c) { return Cross(b-a, c-a); }
float Dist2(XY a, XY b) {
    float dx = a.x-b.x, dy = a.y-b.y;
    return dx*dx + dy*dy;
}

float Quant(float v) {
    return std::clamp(std::round(v*quantScale)/quantScale, 0.f, 1.f);
}

XY Quantize(XY p) {
    return {Quant(p.x), Quant(p.y)};
}

int QCoord(float v) {
    return int(std::lround(std::clamp(v, 0.f, 1.f)*quantScale));
}

uint64_t EdgeKey(XY a, XY b) {
    int ax = QCoord(a.x), ay = QCoord(a.y), bx = QCoord(b.x), by = QCoord(b.y);
    if (ax > bx || (ax == bx && ay > by)) {
        std::swap(ax, bx);
        std::swap(ay, by);
    }
    return (uint64_t(ax) << 36) | (uint64_t(ay) << 24)
         | (uint64_t(bx) << 12) | uint64_t(by);
}

bool OnBoundary(XY a, XY b) {
    int ax = QCoord(a.x), ay = QCoord(a.y), bx = QCoord(b.x), by = QCoord(b.y);
    const int m = int(quantScale);
    return (ax == 0 && bx == 0) || (ax == m && bx == m)
        || (ay == 0 && by == 0) || (ay == m && by == m);
}

std::vector<XY> ClipHalfPlane(std::vector<XY> const& poly, XY normal, float c) {
    std::vector<XY> out;
    if (poly.empty()) return out;
    out.reserve(poly.size() + 2);
    int n = int(poly.size());
    for (int i = 0; i < n; ++i) {
        XY a = poly[i], b = poly[(i+1)%n];
        float da = Dot(normal, a) - c;
        float db = Dot(normal, b) - c;
        bool ina = da <= 1e-7f, inb = db <= 1e-7f;
        if (ina) out.push_back(a);
        if (ina != inb) {
            float t = da / (da - db);
            out.push_back(a + (b-a)*t);
        }
    }
    std::vector<XY> clean;
    for (auto p : out) {
        if (clean.empty() || Dist2(clean.back(), p) > 1e-10f) clean.push_back(p);
    }
    if (clean.size() > 1 && Dist2(clean.front(), clean.back()) <= 1e-10f) clean.pop_back();
    return clean;
}

std::vector<XY> MakeJaggedEdge(XY a, XY b, xx::Rnd& rnd, float jaggedness) {
    std::vector<XY> points{a};
    XY d = b - a;
    float length = std::hypot(d.x, d.y);
    if (length < .015f) {
        points.push_back(b);
        return points;
    }
    XY normal{-d.y/length, d.x/length};
    int bends = 1 + (rnd.Next<float>() < .55f ? 1 : 0);
    float jag = std::clamp(jaggedness, 0.f, 3.f);
    float amplitude = std::min(.065f, .032f * jag * std::min(1.f, length*3.f));
    for (int k = 1; k <= bends; ++k) {
        float t = float(k) / float(bends + 1);
        float offset = rnd.Next(-amplitude, amplitude);
        XY p = a + d*t + normal*offset;
        p.x = std::clamp(p.x, .003f, .997f);
        p.y = std::clamp(p.y, .003f, .997f);
        points.push_back(p);
    }
    points.push_back(b);
    return points;
}

bool PointInTriangle(XY p, XY a, XY b, XY c) {
    double c1 = Cross(b-a, p-a);
    double c2 = Cross(c-b, p-b);
    double c3 = Cross(a-c, p-c);
    return c1 >= -1e-7 && c2 >= -1e-7 && c3 >= -1e-7;
}

std::vector<std::array<XY, 3>> Triangulate(std::vector<XY> poly) {
    std::vector<XY> clean;
    for (auto p : poly) {
        if (clean.empty() || Dist2(clean.back(), p) > 1e-10f) clean.push_back(p);
    }
    if (clean.size() > 1 && Dist2(clean.front(), clean.back()) <= 1e-10f) clean.pop_back();
    if (clean.size() < 3) return {};
    double area = 0;
    for (size_t i = 0; i < clean.size(); ++i)
        area += Cross(clean[i], clean[(i+1)%clean.size()]);
    if (area < 0) std::reverse(clean.begin(), clean.end());
    std::vector<std::array<XY, 3>> triangles;
    while (clean.size() > 3) {
        bool clipped = false;
        size_t n = clean.size();
        for (size_t i = 0; i < n; ++i) {
            XY a = clean[(i+n-1)%n], b = clean[i], c = clean[(i+1)%n];
            if (Cross(a, b, c) <= 1e-9) continue;
            bool inside = false;
            for (size_t j = 0; j < n; ++j) {
                if (j == i || j == (i+n-1)%n || j == (i+1)%n) continue;
                if (PointInTriangle(clean[j], a, b, c)) { inside = true; break; }
            }
            if (inside) continue;
            triangles.push_back({a, b, c});
            clean.erase(clean.begin() + i);
            clipped = true;
            break;
        }
        if (!clipped) {
            // Numerical fallback for a degenerate sliver; fan the remainder.
            for (size_t k = 1; k + 1 < clean.size(); ++k)
                triangles.push_back({clean[0], clean[k], clean[k+1]});
            return triangles;
        }
    }
    if (clean.size() == 3) triangles.push_back({clean[0], clean[1], clean[2]});
    return triangles;
}

struct EdgeInfo {
    XY a, b;
    std::vector<XY> points;
    int uses{};
};

} // namespace

TileFracture MakeTileFracture(int x, int y, FractureSettings const& cfg) {
    xx::Rnd rnd;
    rnd.SetSeed(uint64_t(y)*Universe::width + x);
    TileFracture fracture;

    // A jittered Voronoi network supplies irregular polygonal cells and
    // their shared crack boundaries.
    int siteCount = std::clamp(int(std::lround(cfg.crackCells)), 3, 12);
    std::array<XY, 12> sites{};
    float minDistance = siteCount <= 6 ? .18f : siteCount <= 8 ? .15f : .12f;
    for (int i = 0; i < siteCount; ++i) {
        XY site{};
        for (int attempt = 0; attempt < 120; ++attempt) {
            site = {rnd.Next(.08f, .92f), rnd.Next(.08f, .92f)};
            bool ok = true;
            for (int j = 0; j < i; ++j) {
                if (Dist2(site, sites[j]) < minDistance*minDistance) { ok = false; break; }
            }
            if (ok) break;
        }
        sites[i] = site;
    }

    std::vector<std::vector<XY>> cells(siteCount);
    for (int i = 0; i < siteCount; ++i) {
        std::vector<XY> poly{{0,0},{1,0},{1,1},{0,1}};
        for (int j = 0; j < siteCount && !poly.empty(); ++j) {
            if (i == j) continue;
            XY n = sites[j] - sites[i];
            float c = (Dot(sites[j],sites[j]) - Dot(sites[i],sites[i])) * .5f;
            poly = ClipHalfPlane(poly, n, c);
        }
        std::vector<XY> clean;
        for (auto p : poly) {
            p = Quantize(p);
            if (clean.empty() || Dist2(clean.back(), p) > 1e-8f) clean.push_back(p);
        }
        if (clean.size() > 1 && Dist2(clean.front(), clean.back()) <= 1e-8f) clean.pop_back();
        cells[i] = std::move(clean);
    }

    std::map<uint64_t, EdgeInfo> edges;
    for (int i = 0; i < siteCount; ++i) {
        auto const& poly = cells[i];
        if (poly.size() < 3) continue;
        for (size_t k = 0; k < poly.size(); ++k) {
            XY a = poly[k], b = poly[(k+1)%poly.size()];
            if (OnBoundary(a, b)) continue;
            uint64_t key = EdgeKey(a, b);
            auto [it, inserted] = edges.try_emplace(key);
            if (inserted) {
                int ax = QCoord(a.x), ay = QCoord(a.y), bx = QCoord(b.x), by = QCoord(b.y);
                bool swap = ax > bx || (ax == bx && ay > by);
                XY ca = swap ? b : a, cb = swap ? a : b;
                it->second.a = ca;
                it->second.b = cb;
                it->second.points = MakeJaggedEdge(ca, cb, rnd, cfg.crackJaggedness);
            }
            ++it->second.uses;
        }
    }

    // Rebuild each cell boundary with the shared kinked crack points so
    // shard triangles match the visible crack polylines exactly.
    std::vector<std::vector<XY>> detailed(siteCount);
    for (int i = 0; i < siteCount; ++i) {
        auto const& poly = cells[i];
        if (poly.size() < 3) continue;
        auto& out = detailed[i];
        for (size_t k = 0; k < poly.size(); ++k) {
            XY a = poly[k], b = poly[(k+1)%poly.size()];
            out.push_back(a);
            if (OnBoundary(a, b)) continue;
            auto it = edges.find(EdgeKey(a, b));
            if (it == edges.end()) continue;
            auto const& pts = it->second.points;
            bool forward = Dist2(a, pts.front()) < Dist2(a, pts.back());
            if (forward) {
                for (size_t q = 1; q+1 < pts.size(); ++q) out.push_back(pts[q]);
            } else {
                for (int q = int(pts.size()) - 2; q >= 1; --q) out.push_back(pts[size_t(q)]);
            }
        }
    }

    // Every internal Voronoi edge is one crack line.
    std::vector<EdgeInfo const*> edgeList;
    edgeList.reserve(edges.size());
    for (auto const& [key, edge] : edges) {
        edgeList.push_back(&edge);
        TileCrackLine line;
        line.points = edge.points;
        line.width = 1.f;
        fracture.cracks.push_back(std::move(line));
    }

    // Short hairline branches inside pieces enrich the network.
    if (!edgeList.empty()) {
        int hairs = std::clamp(int(std::lround(cfg.crackBranches)), 0, 16);
        for (int h = 0; h < hairs; ++h) {
            auto const* edge = edgeList[rnd.Get() % edgeList.size()];
            if (edge->points.size() < 2) continue;
            size_t seg = rnd.Get() % (edge->points.size()-1);
            XY a = edge->points[seg], b = edge->points[seg+1];
            XY d = b - a;
            float length = std::hypot(d.x, d.y);
            if (length < .03f) continue;
            float t = rnd.Next(.25f, .75f);
            XY start = a + d*t;
            XY normal{-d.y/length, d.x/length};
            if (rnd.Next<float>() < .5f) normal = normal * -1.f;
            float angle = rnd.Next(-.65f, .65f);
            XY dir = normal*std::cos(angle) + d*(std::sin(angle)/length);
            float branchLength = rnd.Next(.07f, .16f);
            XY mid = start + dir*(branchLength*.5f) + XY{-dir.y,dir.x}*rnd.Next(-.02f,.02f);
            XY end = start + dir*branchLength;
            mid.x = std::clamp(mid.x, .01f, .99f);
            mid.y = std::clamp(mid.y, .01f, .99f);
            end.x = std::clamp(end.x, .01f, .99f);
            end.y = std::clamp(end.y, .01f, .99f);
            TileCrackLine line;
            line.points = {start, mid, end};
            line.width = .46f;
            fracture.cracks.push_back(std::move(line));
        }
    }

    // Assign the complete crack set to health stages: lines near one origin
    // open first, then the rest spread outward with finer branches later.
    XY origin{rnd.Next(.18f,.82f), rnd.Next(.18f,.82f)};
    struct Ranked { size_t index; float priority; };
    std::vector<Ranked> order;
    order.reserve(fracture.cracks.size());
    for (size_t i = 0; i < fracture.cracks.size(); ++i) {
        auto const& pts = fracture.cracks[i].points;
        XY mid = pts[pts.size()/2];
        float priority = std::hypot(mid.x-origin.x, mid.y-origin.y) + rnd.Next(-.08f,.08f);
        if (fracture.cracks[i].width < .7f) priority += .12f;
        order.push_back({i, priority});
    }
    std::sort(order.begin(), order.end(), [](Ranked const& a, Ranked const& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        return a.index < b.index;
    });
    int count = int(order.size());
    for (int rank = 0; rank < count; ++rank) {
        float stage = rank == 0 ? 0.f : .94f * float(rank) / float(std::max(1, count-1));
        fracture.cracks[order[rank].index].stage = stage;
    }
    std::sort(fracture.cracks.begin(), fracture.cracks.end(),
              [](TileCrackLine const& a, TileCrackLine const& b) { return a.stage < b.stage; });

    // Triangulate the complete cell partition; TileDebris moves each cell as
    // one rigid piece along these shared crack edges.
    for (auto& poly : detailed) {
        auto triangles = Triangulate(std::move(poly));
        if (!triangles.empty()) fracture.shards.push_back({std::move(triangles)});
    }
    return fracture;
}

} // namespace terra_star
