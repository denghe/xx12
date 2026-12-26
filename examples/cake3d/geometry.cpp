#include "geometry.h"
#include "tables.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <span>

namespace cake {
using std::abs;
using std::max;
using std::min;

Vec3d Mesh::Pivot() const {
    Vec3d lo{10, 10, 10}, hi{-10, -10, -10};
    for (auto const& v : vertices) {
        Vec3d p = ToVec3d(v.position);
        lo = {min(lo.x, p.x), min(lo.y, p.y), min(lo.z, p.z)};
        hi = {max(hi.x, p.x), max(hi.y, p.y), max(hi.z, p.z)};
    }
    return {(lo.x + hi.x) * .5, lo.y, (lo.z + hi.z) * .5};
}

void Mesh::BuildPickBounds() {
    using namespace DirectX;
    pickBounds.resize((indices.size() + pickBatchIndices - 1) / pickBatchIndices);
    for (size_t start = 0; start < indices.size(); start += pickBatchIndices) {
        auto load = [&](size_t index) { return xx::LoadFloat3(vertices[indices[index]].position); };
        auto lo = load(start), hi = lo;
        auto end = min(start + pickBatchIndices, indices.size());
        for (size_t i = start + 1; i < end; ++i) {
            auto p = load(i);
            lo = XMVectorMin(lo, p);
            hi = XMVectorMax(hi, p);
        }
        // The exact picker keeps double precision. A small float-space margin
        // prevents a boundary triangle from being rejected by the broad phase.
        auto pad = XMVectorReplicate(.00002f);
        BoundingBox::CreateFromPoints(pickBounds[start / pickBatchIndices], XMVectorSubtract(lo, pad),
                                      XMVectorAdd(hi, pad));
    }
}

// As in the page's Raycaster, pick the undeformed triangles, including both sides.
std::optional<Hit> Ray::Intersect(Mesh const& mesh, Transform local) const {
    Vec3d o = local.rotation.Inverse(origin - local.position), d = local.rotation.Inverse(direction);
    auto originFloat = xx::LoadFloat3(ToFloat3(o));
    auto directionFloat = DirectX::XMVector3Normalize(xx::LoadFloat3(ToFloat3(d)));
    double nearest = std::numeric_limits<double>::infinity();
    Vec3d normal{};
    auto vertex = [&](size_t i) { return ToVec3d(mesh.vertices[mesh.indices[i]].position); };
    for (size_t start = 0; start < mesh.indices.size(); start += Mesh::pickBatchIndices) {
        float distanceToBox{};
        if (!mesh.pickBounds.empty() &&
            !mesh.pickBounds[start / Mesh::pickBatchIndices].Intersects(originFloat, directionFloat, distanceToBox))
            continue;
        auto end = min(start + Mesh::pickBatchIndices, mesh.indices.size());
        for (size_t i = start; i < end; i += 3) {
            Vec3d a = vertex(i), b = vertex(i + 1) - a, c = vertex(i + 2) - a;
            Vec3d h = d.Cross(c);
            double det = b.Dot(h);
            if (abs(det) < 1e-13) continue;
            Vec3d t = o - a;
            double u = t.Dot(h) / det;
            if (u < 0 || u > 1) continue;
            Vec3d q = t.Cross(b);
            double v = d.Dot(q) / det;
            if (v < 0 || u + v > 1) continue;
            double distance = c.Dot(q) / det;
            if (distance >= 0 && distance < nearest) {
                nearest = distance;
                normal = b.Cross(c);
            }
        }
    }
    if (!std::isfinite(nearest)) return {};
    if (normal.Dot(d) > 0) normal = -normal;
    return Hit{o + d * nearest, normal.Unit()};
}

namespace {
struct Random {
    uint32_t seed = 35171059;
    double operator()(double a = 0, double b = 1) {
        seed = seed * 1664525u + 1013904223u;
        return a + seed / 4294967296. * (b - a);
    }
};

void AddQuad(Mesh& m, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    m.indices.insert(m.indices.end(), {a, b, c, a, c, d});
}
template <class F> void AddSurface(Mesh& m, int cols, int rows, F fn, bool flip = false, bool normals = true) {
    auto base = m.vertices.size();
    size_t start = m.indices.size();
    for (int j = 0; j <= rows; ++j)
        for (int i = 0; i <= cols; ++i) {
            auto id = uint32_t(m.vertices.size());
            m.vertices.push_back(fn(double(i) / cols, double(j) / rows, j));
            if (!i || !j) continue;
            auto b = id - cols - 1, c = id - 1, d = b - 1;
            if (flip)
                AddQuad(m, d, c, id, b);
            else
                AddQuad(m, d, b, id, c);
        }
    if (!normals) return;
    for (size_t i = start; i < m.indices.size(); i += 3) {
        auto& a = m.vertices[m.indices[i]];
        auto& b = m.vertices[m.indices[i + 1]];
        auto& c = m.vertices[m.indices[i + 2]];
        auto origin = ToVec3d(a.position);
        Vec3d n = (ToVec3d(b.position) - origin).Cross(ToVec3d(c.position) - origin);
        a.normal = ToFloat3(ToVec3d(a.normal) + n);
        b.normal = ToFloat3(ToVec3d(b.normal) + n);
        c.normal = ToFloat3(ToVec3d(c.normal) + n);
    }
    for (size_t i = base; i < m.vertices.size(); ++i)
        m.vertices[i].normal = ToFloat3(ToVec3d(m.vertices[i].normal).Unit());
}

void AddSphere(Mesh& m, Vec3d center, double radius, int cols, int rows, Vec3d color = {}, double sy = 1.) {
    for (int j = 0; j <= rows; ++j)
        for (int i = 0; i <= cols; ++i) {
            double s = double(i) / cols, t = double(j) / rows;
            Vec3d p{-cos(tau * s) * sin(pi * t), cos(pi * t) * sy, sin(tau * s) * sin(pi * t)};
            auto id = uint32_t(m.vertices.size());
            m.vertices.emplace_back(center + p * radius, p, s, 1 - t, color);
            if (!i || !j) continue;
            auto a = id - cols - 1, b = a - 1, c = id - 1;
            if (j > 1) m.indices.insert(m.indices.end(), {a, b, id});
            if (j < rows) m.indices.insert(m.indices.end(), {b, c, id});
        }
}

// Centripetal Catmull-Rom interpolation used for the spoon handle and copper wires.
Vec3d SampleCurve(std::span<Vec3d const> points, double t, bool closed = false) {
    int n = int(points.size());
    double q = t * (closed ? n : n - 1);
    int j = min(int(q), closed ? n - 1 : n - 2);
    auto get = [&](int i) {
        if (closed) return points[(i + n) % n];
        if (i < 0) return points[0] * 2 - points[1];
        if (i >= n) return points[n - 1] * 2 - points[n - 2];
        return points[i];
    };
    Vec3d a = get(j - 1), b = get(j), c = get(j + 1), d = get(j + 2);
    double x = sqrt((b - a).Length()), y = sqrt((c - b).Length()), z = sqrt((d - c).Length());
    Vec3d m = ((b - a) * (1 / x) - (c - a) * (1 / (x + y)) + (c - b) * (1 / y)) * y;
    Vec3d k = ((c - b) * (1 / y) - (d - b) * (1 / (y + z)) + (d - c) * (1 / z)) * y;
    double f = q - j;
    return b + m * f + ((c - b) * 3 - m * 2 - k) * sq(f) + ((b - c) * 2 + m + k) * (sq(f) * f);
}

void BuildPlateAndCaramel(SceneAssets& assets) {
    constexpr double profile[][2] = {
        {.0001, -.21},  {1.5, -.21},   {1.62, -.212}, {1.67, -.221}, {1.71, -.245}, {1.75, -.265}, {1.86, -.265},
        {1.896, -.255}, {1.91, -.215}, {1.94, -.18},  {2.05, -.158}, {2.37, -.137}, {2.53, -.114}, {2.7, -.067},
        {2.88, .012},   {3.09, .085},  {3.28, .139},  {3.44, .172},  {3.55, .19},   {3.586, .205}, {3.611, .22},
        {3.619, .241},  {3.616, .26},  {3.605, .273}, {3.58, .279},  {3.54, .28},   {3.49, .276},  {3.42, .27},
        {3.35, .262},   {3.25, .246},  {3.11, .217},  {2.99, .184},  {2.86, .145},  {2.76, .105},  {2.67, .073},
        {2.58, .043},   {2.49, .023},  {2.39, .012},  {2.25, .004},  {2.15, .002},  {1.89, .0001}, {1.65, 0},
        {.0001, 0}};
    constexpr int rows = int(std::size(profile));
    for (int i = 0; i <= 384; ++i) {
        double a = tau * i / 384;
        for (int j = 0; j < rows; ++j) {
            auto [r, y] = profile[j];
            auto& prev = profile[max(0, j - 1)];
            auto& next = profile[min(rows - 1, j + 1)];
            double dr = next[0] - prev[0], dy = next[1] - prev[1];
            Vec3d normal{dy * sin(a), -dr, dy * cos(a)};
            assets.plate.vertices.emplace_back(Vec3d{r * sin(a), y, r * cos(a)}, normal.Unit());
            uint32_t id = i * rows + j;
            if (i && j) AddQuad(assets.plate, id - 1, id, id - rows, id - rows - 1);
        }
    }
    static constexpr double grid[] = {.01,   1.28,  1.47,  1.55,  1.58,  1.61,  1.65,  1.7,   1.78,
                                      1.88,  1.96,  2.01,  2.046, 2.079, 2.105, 2.13,  2.149, 2.168,
                                      2.184, 2.196, 2.207, 2.217, 2.226, 2.233, 2.237, 2.240, 2.242};
    AddSurface(
        assets.caramel, 384, int(std::size(grid)) - 1,
        [&](double s, double t, int j) {
            double a = tau * s, edge = 2.242 + .029 * cos(3 * a - .45) + .017 * sin(a * 5 + 1) + .008 * sin(9 * a) +
                                       .008 * cos(13 * a) + .008 * sin(2 * a);
            double r = grid[j] * edge / 2.242, e = edge - r;
            double y = .038 + .0035 * sin(a * 6 + r * 5) - .0285 * exp(-max(0., e) * 70) + .004 * sin(3 * a + .4);
            if (t == 1) y = .004;
            return Vertex({sin(a) * r, y, cos(a) * r}, {}, e, t);
        },
        true);
}

void BuildSpoon(Mesh& m) {
    std::vector<std::array<double, 2>> path;
    for (int i = 0; i <= 40; ++i) {
        double t = max(.001, sin(pi * .491 * i / 40));
        path.push_back({t, .206 * (.81 * t * t + .19 * pow(t, 6))});
    }
    path.insert(path.end(), {{1.003, .208}, {1.012, .208}, {1.019, .204}, {1.021, .2}, {1.021, .193}});
    for (int i = 40; i >= 0; --i) {
        double t = max(.001, sin(pi * .49 * i / 40));
        path.push_back({t * 1.021, .211 * (.81 * t * t + .19 * pow(t, 6)) - .022});
    }
    AddSurface(m, 144, int(path.size()) - 1, [&](double s, double, int j) {
        auto [r, h] = path[j];
        double a = s * tau, x = r * cos(a);
        return Vertex(
            {.705 * x, h + .037 * x - .03 * (1 - x * x) * sq(sin(a)) * r * r, .461 * sin(a) * r * (1 - .145 * x)});
    });
    static constexpr Vec3d handle[] = {
        {.57, .184, .093},  {.705, .23, .081},  {.82, .256, .066}, {1.02, .288, .057}, {1.33, .312, .061},
        {1.85, .32, .072},  {2.39, .314, .095}, {2.87, .293, .13}, {3.26, .27, .173},  {3.51, .253, .19},
        {3.66, .246, .159}, {3.75, .244, .103}, {3.78, .243, .008}};
    AddSurface(m, 56, 128, [&](double s, double t, int) {
        Vec3d p = SampleCurve(handle, t);
        double sd = sin(tau * s), c = cos(tau * s);
        double z = p.z * std::copysign(pow(abs(sd), .83), sd);
        double ht = .025 * (.92 + .28 * exp(-sq((t - .857) / .16)));
        double y =
            p.y + ht * std::copysign(pow(abs(c), .74), c) - .008 * sd * sd + .003 * exp(-sq((abs(sd) - .84) * 19));
        return Vertex({p.x, y, z});
    });
}

void AddCylinder(Mesh& m, Vec3d a, Vec3d b, double radius, Vec3d color, double taper = .42) {
    Vec3d d = b - a;
    Rotation r = Rotation::FromUp(d.Unit());
    AddSurface(
        m, 6, 1,
        [&](double s, double t, int) {
            Vec3d radial = r.Apply({sin(tau * s), 0, cos(tau * s)});
            return Vertex(a + d * t + radial * (radius * mix(1., taper, t)),
                          radial + d.Unit() * (radius * (1 - taper) / d.Length()), s, t, color);
        },
        false, false);
    auto cap = [&](Vec3d center, double size, double sign) {
        uint32_t id = uint32_t(m.vertices.size());
        m.vertices.emplace_back(center, r.y * sign, 0, 0, color);
        for (int i = 0; i <= 6; ++i) {
            double angle = sign * tau * i / 6;
            Vec3d edge = center + r.Apply({sin(angle) * size, 0, cos(angle) * size});
            m.vertices.emplace_back(edge, r.y * sign, 0, 0, color);
            if (i) m.indices.insert(m.indices.end(), {id, id + i, id + i + 1});
        }
    };
    cap(a, radius, -1);
    if (taper > 0) cap(b, radius * taper, 1);
}

void AddCrystal(Mesh& m, std::span<Vec3d const> shape, std::span<int const> indices, Vec3d p, Rotation r,
                Vec3d scale) {
    auto transform = [&](Vec3d v) { return r.Apply({v.x * scale.x, v.y * scale.y, v.z * scale.z}); };
    for (size_t i = 0; i < indices.size(); i += 3) {
        Vec3d a = shape[indices[i]], b = shape[indices[i + 1]], c = shape[indices[i + 2]];
        Vec3d normal = transform((b - a).Cross(c - a).Unit()).Unit();
        for (Vec3d v : {a, b, c}) {
            m.indices.push_back(uint32_t(m.vertices.size()));
            m.vertices.emplace_back(p + transform(v), normal, 0, 0, v);
        }
    }
}

void BuildGarnish(SceneAssets& assets, Random& rng) {
    auto mint = [&](double x, double y, double z, double l, double width, double angle, double lift, double lean) {
        AddSurface(assets.leaves, 18, 72, [&](double s, double t, int) {
            double v = (s - .5) * 2, aw = pow(max(.0001, sin(t * pi)), .78) * width * (1 - .33 * t);
            double w = aw * v * (1 + .054 * (abs(fmod(t * 18, 1.) - .5) * 4 - 1));
            double bend = .18 * l * sin(t * pi) + t * lift + .025 * sin(t * 9) * v;
            double side = .097 * abs(v) * sin(t * pi) - .035 * v * v * sin(t * pi) + .018 * abs(v) * sin(15 * t);
            double xx = t * l, zz = w + .046 * sin(t * 4);
            return Vertex({cos(angle) * xx - sin(angle) * zz + x, bend + side + w * lean + y,
                           sin(angle) * xx + cos(angle) * zz + z},
                          {}, v, t);
        });
    };
    mint(-.063, .014, -.058, .83, .224, 3.40, .167, -.56);
    mint(-.075, .012, -.087, .69, .184, 4.33, .437, -.42);
    mint(.075, .018, -.090, .667, .22, 5.43, .313, -.42);
    mint(-.067, .01, -.073, .70, .19, 2.82, .082, .29);
    auto dust = [&](Vec3d p, double r) {
        Vec3d angles{rng(0, 6.3), rng(0, 6.3), rng(0, 6.3)};
        auto rot = Rotation::X(angles.x) * Rotation::Y(angles.y) * Rotation::Z(angles.z);
        AddCrystal(assets.sugar, tables::icosahedron, tables::icosahedronIndices, p, rot,
                   {r, rng(.48, 1.7) * r, r * .87});
    };
    constexpr double berries[][4] = {
        {-.203, .206, .037, .203}, {.19, .183, .048, .185}, {-.047, .302, -.183, .184}};
    for (int k = 0; k < 3; ++k) {
        auto [x, y, z, r] = berries[k];
        Vec3d c{x, y, z};
        AddSphere(assets.berries, c, r, 56, 44, {rng(.91, 1.14), .012, .019}, .963);
        Vec3d tip = Vec3d{k == 0 ? -.22 : k == 1 ? .56 : .12, k == 1 ? .51 : .88, k == 1 ? .63 : .44}.Unit();
        Transform calyx{c + tip * (r * .925), Rotation::FromUp(tip)};
        AddSphere(assets.calyx, calyx.Apply({0, .006, 0}), .026, 10, 7);
        for (int i = 0; i < 5; ++i) {
            double a = tau * i / 5;
            Vec3d p = calyx.Apply({.025 * cos(a), .012, .025 * sin(a)});
            Vec3d d = calyx.rotation.Apply(Vec3d{cos(a), .49, sin(a)}.Unit()) * .023;
            AddCylinder(assets.calyx, p - d, p + d, .013, {}, 0);
        }
        for (int j = 0; j < 450; ++j) {
            double yy = rng(-.87, 1.), a = rng(0, tau), s = sqrt(1 - yy * yy);
            if (rng() > (.44 + .48 * yy) * (.75 + .25 * sin(a * 5 + yy * 6))) continue;
            dust(c + Vec3d{s * cos(a), yy * .964, s * sin(a)} * (r * 1.003), rng(.0015, .010));
        }
    }
    for (int j = 0; j < 175; ++j) {
        double a = rng(0, tau), r = .19 + pow(rng(), 2.6) * .82, x = cos(a) * r, z = sin(a) * r;
        if (std::hypot(x - .17, z - .22) <= 1.24) dust({x, .006, z}, rng(.002, .009));
    }
    for (int i = 0; i < 26; ++i) {
        double a = rng(0, tau), r = rng(.29, .84), x = r * cos(a), z = r * sin(a);
        if (std::hypot(x - .17, z - .22) > 1.19) continue;
        AddCrystal(assets.gold, tables::dodecahedron, tables::dodecahedronIndices, {x, .007, z}, Rotation::Y(a * 4),
                   {rng(.008, .034), .0027, rng(.006, .02)});
    }
}

void BuildTable(SceneAssets& assets) {
    AddSurface(
        assets.desk, 1, 1, [](double s, double t, int) { return Vertex({(s - .5) * 95, -.28, (t - .5) * 95}); },
        true);
    for (int l = 0; l < 3; ++l) {
        Transform base{{-3.11, -.218, .68}, Rotation::Y(-.476)};
        auto layer = base * Transform{{(l - 1) * .065, l * .027, -l * .18}, Rotation::Y((l - 1) * .034)};
        AddSurface(
            assets.linen, 104, 60,
            [&](double s, double t, int) {
                double z = (t - .5) * 10.7, x = (s - .5) * 2.74, u = x + .12 * sin(z * .62);
                double y = .033 * sin(6 * u + z * .83) + .035 * sin(11 * u + z * .58) +
                           .016 * cos(18 * u - .6 * z) + .005 * cos(29 * u + .69 * z);
                y += .124 * exp(-sq(4 * (u + .43))) + .029 * exp(-sq(14 * (x - 1.23)));
                y += .009 * abs(x) + .015 * sin(2 * z + 3 * x);
                Vec3d p{x, y, z};
                return Vertex(layer.Apply(p), {}, s, t, p);
            },
            true);
    }
    AddSphere(assets.sky, {}, 49, 48, 32);
}

Vec3d LinearColor(unsigned rgb) {
    auto channel = [](unsigned v) {
        double c = (v & 255) / 255.;
        return c <= .04045 ? c / 12.92 : pow((c + .055) / 1.055, 2.4);
    };
    return {channel(rgb >> 16), channel(rgb >> 8), channel(rgb)};
}

void LimitRadius(Vec3d& p, double radius) {
    double r = std::hypot(p.x, p.z);
    if (r < radius) {
        p.x *= radius / r;
        p.z *= radius / r;
    }
}

// TubeGeometry samples a closed Catmull-Rom curve by distance, then distributes
// the residual rotation around the loop to join both ends of the cable.
void AddCable(Mesh& mesh, std::span<Vec3d const> points, Vec3d color) {
    constexpr int samples = 200, segments = 350, sides = 5;
    std::array<double, samples + 1> lengths{};
    auto at = [&](double t) { return SampleCurve(points, t, true); };
    Vec3d previous = at(0);
    for (int i = 1; i <= samples; ++i) {
        Vec3d p = at(double(i) / samples);
        lengths[i] = lengths[i - 1] + (p - previous).Length();
        previous = p;
    }

    auto rotate = [](Vec3d v, Vec3d axis, double angle) {
        double c = cos(angle);
        return v * c + axis.Cross(v) * sin(angle) + axis * (axis.Dot(v) * (1 - c));
    };
    std::array<Vec3d, segments + 1> center, tangent, normal;
    for (int i = 0; i <= segments; ++i) {
        double distance = (double(i) / segments) * lengths.back();
        auto j = std::lower_bound(lengths.begin() + 1, lengths.end(), distance) - lengths.begin();
        double f = (distance - lengths[j - 1]) / (lengths[j] - lengths[j - 1]);
        double t = (double(j - 1) + f) / samples;
        center[i] = at(t);
        Vec3d d = tangent[i] = (at(min(1., t + .0001)) - at(max(0., t - .0001))).Unit();
        if (i == 0) {
            Vec3d axis = abs(d.y) <= abs(d.x) ? up : Vec3d{1, 0, 0};
            if (abs(d.z) <= min(abs(d.x), abs(d.y))) axis = {0, 0, 1};
            normal[i] = d.Cross(d.Cross(axis).Unit());
        } else {
            Vec3d axis = tangent[i - 1].Cross(d);
            normal[i] = normal[i - 1];
            if (axis.Length() > std::numeric_limits<double>::epsilon())
                normal[i] = rotate(normal[i], axis.Unit(), acos(clamp(tangent[i - 1].Dot(d), -1, 1)));
        }
    }
    double twist = acos(clamp(normal.front().Dot(normal.back()), -1, 1)) / segments;
    if (tangent.front().Dot(normal.front().Cross(normal.back())) > 0) twist = -twist;
    for (int i = 0; i <= segments; ++i) {
        int k = i % segments;
        Vec3d n = rotate(normal[k], tangent[k], twist * k), b = tangent[k].Cross(n);
        for (int j = 0; j <= sides; ++j) {
            double angle = tau * j / sides;
            Vec3d radial = (b * sin(angle) - n * cos(angle)).Unit();
            auto id = uint32_t(mesh.vertices.size());
            mesh.vertices.emplace_back(center[k] + radial * .009, radial, double(i) / segments, double(j) / sides,
                                       color);
            if (i && j) {
                auto a = id - sides - 2;
                mesh.indices.insert(mesh.indices.end(), {a, id - 1, a + 1, id - 1, id, a + 1});
            }
        }
    }
}

void BuildGreeneryAndLights(SceneAssets& assets, Random& rng) {
    auto& needles = assets.needles;
    needles.vertices.reserve(660000);
    needles.indices.reserve(990000);
    Vec3d bark = LinearColor(0x412419), twigs = LinearColor(0x392513), spot = LinearColor(0x320f04),
          wire = LinearColor(0x50351c);
    auto shoot = [&](Vec3d a, Vec3d b, double r, int count) {
        AddCylinder(assets.branches, a, b, .023 * r, bark);
        Vec3d dir = (b - a).Unit(), axis = dir.Cross(up).Unit(), across = axis.Cross(dir).Unit();
        double turn = rng() * 6;
        for (int i = 0; i < count; ++i) {
            turn += 2.39996 + rng(-.23, .23);
            double t = double(i) / count;
            Vec3d p = mix(a, b, t);
            Vec3d away = axis * cos(turn) + across * sin(turn);
            Vec3d cross = dir.Cross(away);
            double u = rng(.7, 1.08), ln = r * rng(.265, .49) * (1 - t * .21);
            Vec3d tip = p + away * (ln * (u - .56 * t)) + dir * (ln * (.53 + .49 * t));
            tip.y += .055 * r;
            LimitRadius(tip, 3.733);
            Vec3d n = (away * .72 - dir * .61 + cross * rng(-.56, .56)).Unit();
            Vec3d side = cross * (rng(.006, .017) * r);
            Vec3d color{rng(.016, .065), rng(.067, .162), rng(.021, .061)};
            color = color * rng(.46, 1.06);
            if (rng() < .106) color = {.103, .166, .044};
            auto id = uint32_t(needles.vertices.size());
            needles.vertices.emplace_back(p - side, n, 0, 0, color * .51);
            needles.vertices.emplace_back(p + side, n, 0, 0, color * .51);
            needles.vertices.emplace_back(tip + side * .28, n, 0, 0, color * 1.12);
            needles.vertices.emplace_back(tip - side * .17, n, 0, 0, color * 1.12);
            AddQuad(needles, id, id + 1, id + 2, id + 3);
        }
    };
    auto sprig = [&](Vec3d a, Vec3d b, double size) {
        AddCylinder(assets.branches, a, b, .044 * size, bark);
        Vec3d dir = (b - a).Unit(), w = dir.Cross(up).Unit();
        int k = int(round((a - b).Length() * 2.54 / size)) + 2;
        for (int j = 0; j < k; ++j) {
            double t = double(j) / k, len = size * (1.33 - .62 * t);
            Vec3d origin = mix(a, b, t);
            for (int s : {-1, 1}) {
                // Keep JS random draw order explicit, even across function arguments.
                Vec3d p = origin + dir * (len * rng(.56, .9));
                p += w * (s * len * rng(.45, .92));
                p.y += rng(-.16, .38);
                LimitRadius(p, 3.827);
                shoot(origin, p, size * rng(.78, 1.14), int(round(147 * len)));
            }
            if (j % 2 == 0) shoot(origin, origin + dir * (len * .54) + up * (len * .52), size * .88, 115);
        }
        shoot(mix(a, b, .87), b + dir * (.64 * size), size, 130);
    };
    for (int i = 0; i < 12; ++i) {
        double a = i * tau / 12, t = a + .34;
        Vec3d to{sin(t) * 4.39, rng(-.06, .42), -cos(t) * 4.39};
        sprig({sin(a) * 7.8, .29, -cos(a) * 7.8}, to, rng(.98, 1.38));
    }
    sprig({-6.26, .13, -2.2}, {-3.79, .02, -1.8}, .87);
    sprig({-5.12, -.13, 3.8}, {-3.91, -.15, 2.04}, .90);
    sprig({5.1, -.08, -1.05}, {4.10, -.12, -.34}, .78);
    sprig({5.9, .34, -2.6}, {2.32, .1, -3.66}, .84);
    sprig({-3.4, .09, -4.7}, {-1.14, -.11, -4.28}, .75);
    for (int i = 0; i < 22; ++i) {
        double a = tau * i / 22, t = a + .35;
        Vec3d from{8.85 * sin(a), rng(1.41, 3.), 8.85 * cos(a)};
        Vec3d to{6.98 * sin(t), rng(.67, 2.63), 6.98 * cos(t)};
        sprig(from, to, rng(1.1, 1.65));
    }
    auto holly = [&](double x, double y, double z, int k, double r) {
        Vec3d base{x, y - .43, z - .26};
        for (int i = 0; i < k; ++i) {
            Vec3d c{x + rng(-.44, .44), y + rng(-.08, .22), z + rng(-.42, .42)};
            LimitRadius(c, 4.12);
            AddCylinder(assets.branches, base, c, .012, twigs);
            double radius = rng(r * .75, r * 1.31);
            AddSphere(assets.holly, c, radius, 18, 12);
            Vec3d q = c + Vec3d{rng(-.6, .6), rng(.2, .8), .6}.Unit() * radius;
            AddSphere(assets.branches, q, .021, 6, 5, spot);
        }
    };
    holly(-3.48, .23, -2.66, 8, .139);
    holly(-4.56, .16, -.86, 7, .13);
    holly(3.21, .16, -2.27, 7, .128);
    holly(4.15, .31, -1.16, 7, .131);
    holly(-3.98, .12, 1.73, 5, .16);
    holly(2.74, .23, -4.04, 9, .121);
    holly(-2.26, .19, -4.78, 8, .129);
    for (int i = 0; i < 18; ++i) {
        double a = tau * i / 18;
        holly(5.17 * sin(a), rng(.17, .58), 5.17 * cos(a), 9, .136);
    }

    auto bulb = [&](Vec3d p, double r) {
        AddSphere(assets.bulbs, p, .026 * r, 12, 8, {8.4, 3.9, .82});
        AddSurface(
            assets.glows, 1, 1, [&](double s, double t, int) { return Vertex(p, {r, 0, 0}, s, t); }, false, false);
    };
    constexpr int counts[] = {43, 59, 72};
    constexpr double radius[] = {4.69, 6.23, 8.91}, ybase[] = {.41, 1.08, 1.94};
    for (int k = 0; k < 3; ++k) {
        std::vector<Vec3d> pts;
        for (int i = 0; i < counts[k]; ++i) {
            double a = tau * (i + rng(-.33, .33)) / counts[k] + k * .73;
            double r = radius[k] + rng(-.5, .5);
            double y = ybase[k] + sin(a * 5 + k * 2) * .46 + rng(-.265, .55);
            Vec3d p{r * sin(a), max(.086, y), -r * cos(a)};
            pts.push_back(p);
            if (rng() < .62) bulb(p, rng(.61, 1.56));
        }
        AddCable(assets.branches, pts, wire);
    }
    for (int i = 0; i < 69; ++i) {
        double a = tau * rng(), r = rng(9, 13);
        Vec3d p{r * sin(a), rng(1.42, 6.48), r * cos(a)};
        bulb(p, rng(.66, 2.14));
    }
}
} // namespace

SceneAssets::SceneAssets() {
    Random rng;
    noise.resize(64 * 64 * 64 * 4);
    for (auto& b : noise)
        b = uint8_t(rng() * 256);
    BuildPlateAndCaramel(*this);
    BuildSpoon(spoon);
    spoon.BuildPickBounds();
    BuildGarnish(*this, rng);
    BuildTable(*this);
    BuildGreeneryAndLights(*this, rng);
}
} // namespace cake
