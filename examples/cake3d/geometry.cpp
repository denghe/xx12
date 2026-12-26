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
    Vec3d lower{10, 10, 10}, upper{-10, -10, -10};
    for (auto const& vertex : vertices) {
        Vec3d point = ToVec3d(vertex.position);
        lower = {min(lower.x, point.x), min(lower.y, point.y), min(lower.z, point.z)};
        upper = {max(upper.x, point.x), max(upper.y, point.y), max(upper.z, point.z)};
    }
    return {(lower.x + upper.x) * 0.5, lower.y, (lower.z + upper.z) * 0.5};
}

void Mesh::BuildPickBounds() {
    using namespace DirectX;
    pickBounds.resize((indices.size() + pickBatchIndices - 1) / pickBatchIndices);
    for (size_t start = 0; start < indices.size(); start += pickBatchIndices) {
        auto load = [&](size_t index) { return xx::LoadFloat3(vertices[indices[index]].position); };
        auto lower = load(start);
        auto upper = lower;
        auto end = min(start + pickBatchIndices, indices.size());
        for (size_t i = start + 1; i < end; ++i) {
            auto point = load(i);
            lower = XMVectorMin(lower, point);
            upper = XMVectorMax(upper, point);
        }
        // The exact picker keeps double precision. A small float-space margin
        // prevents a boundary triangle from being rejected by the broad phase.
        auto pad = XMVectorReplicate(0.00002f);
        BoundingBox::CreateFromPoints(pickBounds[start / pickBatchIndices], XMVectorSubtract(lower, pad),
                                      XMVectorAdd(upper, pad));
    }
}

// Pick undeformed triangles on both sides. The ray starts in tray space;
// the exact intersection and result stay in mesh space.
std::optional<Hit> Ray::Intersect(Mesh const& mesh, Transform meshToTray) const {
    Vec3d localOrigin = meshToTray.rotation.Inverse(origin - meshToTray.position);
    Vec3d localDirection = meshToTray.rotation.Inverse(direction);
    auto originFloat = xx::LoadFloat3(ToFloat3(localOrigin));
    auto directionFloat = DirectX::XMVector3Normalize(xx::LoadFloat3(ToFloat3(localDirection)));
    double nearest = std::numeric_limits<double>::infinity();
    Vec3d normal{};
    auto vertex = [&](size_t i) { return ToVec3d(mesh.vertices[mesh.indices[i]].position); };
    for (size_t start = 0; start < mesh.indices.size(); start += Mesh::pickBatchIndices) {
        float distanceToBox{};
        if (!mesh.pickBounds.empty()
            && !mesh.pickBounds[start / Mesh::pickBatchIndices].Intersects(originFloat, directionFloat,
                                                                           distanceToBox)) {
            continue;
        }
        // Two-sided Möller–Trumbore test. Keep the original order for equal-distance hits.
        auto end = min(start + Mesh::pickBatchIndices, mesh.indices.size());
        for (size_t i = start; i < end; i += 3) {
            Vec3d vertexA = vertex(i);
            Vec3d edgeAB = vertex(i + 1) - vertexA;
            Vec3d edgeAC = vertex(i + 2) - vertexA;
            Vec3d directionCrossAC = localDirection.Cross(edgeAC);
            double determinant = edgeAB.Dot(directionCrossAC);
            if (abs(determinant) < 1e-13) {
                continue;
            }
            Vec3d fromA = localOrigin - vertexA;
            double u = fromA.Dot(directionCrossAC) / determinant;
            if (u < 0 || u > 1) {
                continue;
            }
            Vec3d originCrossAB = fromA.Cross(edgeAB);
            double v = localDirection.Dot(originCrossAB) / determinant;
            if (v < 0 || u + v > 1) {
                continue;
            }
            double distance = edgeAC.Dot(originCrossAB) / determinant;
            if (distance >= 0 && distance < nearest) {
                nearest = distance;
                normal = edgeAB.Cross(edgeAC);
            }
        }
    }
    if (!std::isfinite(nearest)) {
        return {};
    }
    if (normal.Dot(localDirection) > 0) {
        normal = -normal;
    }
    return Hit{localOrigin + localDirection * nearest, normal.Unit()};
}

namespace {
struct Random {
    uint32_t seed = 35171059;

    double operator()(double a = 0, double b = 1) {
        seed = seed * 1664525u + 1013904223u;
        return a + seed / 4294967296.0 * (b - a);
    }
};

void AddQuad(Mesh& mesh, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    mesh.indices.insert(mesh.indices.end(), {a, b, c, a, c, d});
}

struct SurfaceOptions {
    bool flipWinding{};
    bool generateNormals = true;
};

template<class F>
void AddSurface(Mesh& mesh, int columns, int rows, F makeVertex, SurfaceOptions options = {}) {
    auto firstVertex = mesh.vertices.size();
    size_t firstIndex = mesh.indices.size();
    for (int j = 0; j <= rows; ++j) {
        for (int i = 0; i <= columns; ++i) {
            auto id = uint32_t(mesh.vertices.size());
            mesh.vertices.push_back(makeVertex(double(i) / columns, double(j) / rows, j));
            if (i == 0 || j == 0) {
                continue;
            }

            auto above = id - columns - 1;
            auto left = id - 1;
            auto diagonal = above - 1;
            if (options.flipWinding) {
                AddQuad(mesh, diagonal, left, id, above);
            } else {
                AddQuad(mesh, diagonal, above, id, left);
            }
        }
    }
    if (!options.generateNormals) {
        return;
    }
    for (size_t i = firstIndex; i < mesh.indices.size(); i += 3) {
        auto& a = mesh.vertices[mesh.indices[i]];
        auto& b = mesh.vertices[mesh.indices[i + 1]];
        auto& c = mesh.vertices[mesh.indices[i + 2]];
        auto origin = ToVec3d(a.position);
        Vec3d faceNormal = (ToVec3d(b.position) - origin).Cross(ToVec3d(c.position) - origin);
        a.normal = ToFloat3(ToVec3d(a.normal) + faceNormal);
        b.normal = ToFloat3(ToVec3d(b.normal) + faceNormal);
        c.normal = ToFloat3(ToVec3d(c.normal) + faceNormal);
    }
    for (size_t i = firstVertex; i < mesh.vertices.size(); ++i) {
        mesh.vertices[i].normal = ToFloat3(ToVec3d(mesh.vertices[i].normal).Unit());
    }
}

void AddSphere(Mesh& mesh, Vec3d center, double radius, int columns, int rows, Vec3d color = {},
               double verticalScale = 1.0) {
    for (int j = 0; j <= rows; ++j) {
        for (int i = 0; i <= columns; ++i) {
            double s = double(i) / columns, t = double(j) / rows;
            Vec3d radial{-cos(tau * s) * sin(pi * t), cos(pi * t) * verticalScale, sin(tau * s) * sin(pi * t)};
            auto id = uint32_t(mesh.vertices.size());
            mesh.vertices.emplace_back(center + radial * radius, radial, s, 1 - t, color);
            if (i == 0 || j == 0) {
                continue;
            }
            auto above = id - columns - 1;
            auto diagonal = above - 1;
            auto left = id - 1;
            if (j > 1) {
                mesh.indices.insert(mesh.indices.end(), {above, diagonal, id});
            }
            if (j < rows) {
                mesh.indices.insert(mesh.indices.end(), {diagonal, left, id});
            }
        }
    }
}

enum class CurveTopology { Open, Closed };

// Centripetal Catmull-Rom interpolation used for the spoon handle and copper wires.
Vec3d SampleCurve(std::span<Vec3d const> points, double t, CurveTopology topology) {
    bool closed = topology == CurveTopology::Closed;
    int count = int(points.size());
    double segment = t * (closed ? count : count - 1);
    int index = min(int(segment), closed ? count - 1 : count - 2);
    auto get = [&](int i) {
        if (closed) {
            return points[(i + count) % count];
        }
        if (i < 0) {
            return points[0] * 2 - points[1];
        }
        if (i >= count) {
            return points[count - 1] * 2 - points[count - 2];
        }
        return points[i];
    };
    Vec3d previous = get(index - 1);
    Vec3d start = get(index);
    Vec3d end = get(index + 1);
    Vec3d next = get(index + 2);

    // Knot intervals are the square roots of the chord lengths.
    double before = sqrt((start - previous).Length());
    double span = sqrt((end - start).Length());
    double after = sqrt((next - end).Length());
    Vec3d startTangent =
        ((start - previous) * (1 / before) - (end - previous) * (1 / (before + span)) + (end - start) * (1 / span))
        * span;
    Vec3d endTangent =
        ((end - start) * (1 / span) - (next - start) * (1 / (span + after)) + (next - end) * (1 / after)) * span;
    double fraction = segment - index;
    return start + startTangent * fraction + ((end - start) * 3 - startTangent * 2 - endTangent) * Square(fraction)
           + ((start - end) * 2 + startTangent + endTangent) * (Square(fraction) * fraction);
}

struct ProfilePoint {
    double radius;
    double y;
};

void BuildPlate(Mesh& plate) {
    constexpr ProfilePoint profile[] = {
        {0.0001, -0.21}, {1.5, -0.21},    {1.62, -0.212}, {1.67, -0.221}, {1.71, -0.245}, {1.75, -0.265},
        {1.86, -0.265},  {1.896, -0.255}, {1.91, -0.215}, {1.94, -0.18},  {2.05, -0.158}, {2.37, -0.137},
        {2.53, -0.114},  {2.7, -0.067},   {2.88, 0.012},  {3.09, 0.085},  {3.28, 0.139},  {3.44, 0.172},
        {3.55, 0.19},    {3.586, 0.205},  {3.611, 0.22},  {3.619, 0.241}, {3.616, 0.26},  {3.605, 0.273},
        {3.58, 0.279},   {3.54, 0.28},    {3.49, 0.276},  {3.42, 0.27},   {3.35, 0.262},  {3.25, 0.246},
        {3.11, 0.217},   {2.99, 0.184},   {2.86, 0.145},  {2.76, 0.105},  {2.67, 0.073},  {2.58, 0.043},
        {2.49, 0.023},   {2.39, 0.012},   {2.25, 0.004},  {2.15, 0.002},  {1.89, 0.0001}, {1.65, 0},
        {0.0001, 0}};
    constexpr int rows = int(std::size(profile));
    for (int i = 0; i <= 384; ++i) {
        double angle = tau * i / 384;
        for (int j = 0; j < rows; ++j) {
            auto [radius, y] = profile[j];
            auto& prev = profile[max(0, j - 1)];
            auto& next = profile[min(rows - 1, j + 1)];
            double dr = next.radius - prev.radius;
            double dy = next.y - prev.y;
            Vec3d normal{dy * sin(angle), -dr, dy * cos(angle)};
            plate.vertices.emplace_back(Vec3d{radius * sin(angle), y, radius * cos(angle)}, normal.Unit());
            uint32_t id = i * rows + j;
            if (i > 0 && j > 0) {
                AddQuad(plate, id - 1, id, id - rows, id - rows - 1);
            }
        }
    }
}

void BuildCaramel(Mesh& caramel) {
    constexpr double poolRadius = 2.242;
    static constexpr double radii[] = {0.01,  1.28,  1.47,  1.55,  1.58,  1.61,  1.65,  1.7,   1.78,
                                       1.88,  1.96,  2.01,  2.046, 2.079, 2.105, 2.13,  2.149, 2.168,
                                       2.184, 2.196, 2.207, 2.217, 2.226, 2.233, 2.237, 2.240, 2.242};
    AddSurface(caramel, 384, int(std::size(radii)) - 1,
               [&](double s, double t, int j) {
                   double angle = tau * s;
                   double edgeRadius = poolRadius + 0.029 * cos(3 * angle - 0.45) + 0.017 * sin(angle * 5 + 1)
                                       + 0.008 * sin(9 * angle) + 0.008 * cos(13 * angle) + 0.008 * sin(2 * angle);
                   double radius = radii[j] * edgeRadius / poolRadius;
                   double edgeDistance = edgeRadius - radius;
                   double y = 0.038 + 0.0035 * sin(angle * 6 + radius * 5)
                              - 0.0285 * exp(-max(0.0, edgeDistance) * 70) + 0.004 * sin(3 * angle + 0.4);
                   if (t == 1) {
                       y = 0.004;
                   }
                   return Vertex({sin(angle) * radius, y, cos(angle) * radius}, {}, edgeDistance, t);
               },
               {.flipWinding = true});
}

void BuildSpoonBowl(Mesh& mesh) {
    std::vector<ProfilePoint> path;
    for (int i = 0; i <= 40; ++i) {
        double t = max(0.001, sin(pi * 0.491 * i / 40));
        path.push_back({t, 0.206 * (0.81 * t * t + 0.19 * pow(t, 6))});
    }
    path.insert(path.end(), {{1.003, 0.208}, {1.012, 0.208}, {1.019, 0.204}, {1.021, 0.2}, {1.021, 0.193}});
    for (int i = 40; i >= 0; --i) {
        double t = max(0.001, sin(pi * 0.49 * i / 40));
        path.push_back({t * 1.021, 0.211 * (0.81 * t * t + 0.19 * pow(t, 6)) - 0.022});
    }
    AddSurface(mesh, 144, int(path.size()) - 1, [&](double s, double, int j) {
        auto [radius, height] = path[j];
        double angle = s * tau;
        double x = radius * cos(angle);
        return Vertex({0.705 * x, height + 0.037 * x - 0.03 * (1 - x * x) * Square(sin(angle)) * radius * radius,
                       0.461 * sin(angle) * radius * (1 - 0.145 * x)});
    });
}

void BuildSpoonHandle(Mesh& mesh) {
    // Sample the center line and half-width together to preserve the curve's knot spacing.
    struct HandlePoint {
        double x, y, halfWidth;
    };

    constexpr HandlePoint profile[] = {{0.57, 0.184, 0.093}, {0.705, 0.23, 0.081}, {0.82, 0.256, 0.066},
                                       {1.02, 0.288, 0.057}, {1.33, 0.312, 0.061}, {1.85, 0.32, 0.072},
                                       {2.39, 0.314, 0.095}, {2.87, 0.293, 0.13},  {3.26, 0.27, 0.173},
                                       {3.51, 0.253, 0.19},  {3.66, 0.246, 0.159}, {3.75, 0.244, 0.103},
                                       {3.78, 0.243, 0.008}};

    std::array<Vec3d, std::size(profile)> controlPoints;
    for (size_t i = 0; i < controlPoints.size(); ++i) {
        auto [x, y, halfWidth] = profile[i];
        controlPoints[i] = {x, y, halfWidth};
    }
    AddSurface(mesh, 56, 128, [&](double s, double t, int) {
        Vec3d sample = SampleCurve(controlPoints, t, CurveTopology::Open);
        double sine = sin(tau * s);
        double cosine = cos(tau * s);
        double z = sample.z * std::copysign(pow(abs(sine), 0.83), sine);
        double thickness = 0.025 * (0.92 + 0.28 * exp(-Square((t - 0.857) / 0.16)));
        double y = sample.y + thickness * std::copysign(pow(abs(cosine), 0.74), cosine) - 0.008 * sine * sine
                   + 0.003 * exp(-Square((abs(sine) - 0.84) * 19));
        return Vertex({sample.x, y, z});
    });
}

void BuildSpoon(Mesh& mesh) {
    BuildSpoonBowl(mesh);
    BuildSpoonHandle(mesh);
}

void AddCylinder(Mesh& mesh, Vec3d start, Vec3d end, double radius, Vec3d color, double taper = 0.42) {
    Vec3d axis = end - start;
    Rotation rotation = Rotation::FromUp(axis.Unit());
    AddSurface(mesh, 6, 1,
               [&](double s, double t, int) {
                   Vec3d radial = rotation.Apply({sin(tau * s), 0, cos(tau * s)});
                   return Vertex(start + axis * t + radial * (radius * Lerp(1.0, taper, t)),
                                 radial + axis.Unit() * (radius * (1 - taper) / axis.Length()), s, t, color);
               },
               {.generateNormals = false});
    auto addCap = [&](Vec3d center, double size, double sign) {
        uint32_t id = uint32_t(mesh.vertices.size());
        mesh.vertices.emplace_back(center, rotation.y * sign, 0, 0, color);
        for (int i = 0; i <= 6; ++i) {
            double angle = sign * tau * i / 6;
            Vec3d edge = center + rotation.Apply({sin(angle) * size, 0, cos(angle) * size});
            mesh.vertices.emplace_back(edge, rotation.y * sign, 0, 0, color);
            if (i > 0) {
                mesh.indices.insert(mesh.indices.end(), {id, id + i, id + i + 1});
            }
        }
    };
    addCap(start, radius, -1);
    if (taper > 0) {
        addCap(end, radius * taper, 1);
    }
}

void AddCrystal(Mesh& mesh, std::span<Vec3d const> shape, std::span<int const> indices, Vec3d position,
                Rotation rotation, Vec3d scale) {
    auto transform = [&](Vec3d v) { return rotation.Apply({v.x * scale.x, v.y * scale.y, v.z * scale.z}); };
    for (size_t i = 0; i < indices.size(); i += 3) {
        Vec3d a = shape[indices[i]];
        Vec3d b = shape[indices[i + 1]];
        Vec3d c = shape[indices[i + 2]];
        Vec3d normal = transform((b - a).Cross(c - a).Unit()).Unit();
        for (Vec3d v : {a, b, c}) {
            mesh.indices.push_back(uint32_t(mesh.vertices.size()));
            mesh.vertices.push_back(Vertex::Crystal(position + transform(v), normal, v));
        }
    }
}

struct MintLeaf {
    Vec3d origin;
    double length, width, angle, lift, lean;
};

void BuildMintLeaves(Mesh& leaves) {
    constexpr MintLeaf mint[] = {
        {{-0.063, 0.014, -0.058}, 0.83, 0.224, 3.40, 0.167, -0.56},
        {{-0.075, 0.012, -0.087}, 0.69, 0.184, 4.33, 0.437, -0.42},
        {{0.075, 0.018, -0.090}, 0.667, 0.22, 5.43, 0.313, -0.42},
        {{-0.067, 0.01, -0.073}, 0.70, 0.19, 2.82, 0.082, 0.29},
    };
    for (auto const& [origin, length, width, angle, lift, lean] : mint) {
        AddSurface(leaves, 18, 72, [&](double s, double t, int) {
            double v = (s - 0.5) * 2;
            double leafWidth = pow(max(0.0001, sin(t * pi)), 0.78) * width * (1 - 0.33 * t);
            double offset = leafWidth * v * (1 + 0.054 * (abs(fmod(t * 18, 1.0) - 0.5) * 4 - 1));
            double bend = 0.18 * length * sin(t * pi) + t * lift + 0.025 * sin(t * 9) * v;
            double side = 0.097 * abs(v) * sin(t * pi) - 0.035 * v * v * sin(t * pi) + 0.018 * abs(v) * sin(15 * t);
            double along = t * length;
            double across = offset + 0.046 * sin(t * 4);
            return Vertex({cos(angle) * along - sin(angle) * across + origin.x,
                           bend + side + offset * lean + origin.y,
                           sin(angle) * along + cos(angle) * across + origin.z},
                          {}, v, t);
        });
    }
}

void AddSugarCrystal(Mesh& sugar, Random& rng, Vec3d position, double radius) {
    Vec3d angles{rng(0, 6.3), rng(0, 6.3), rng(0, 6.3)};
    auto rotation = Rotation::X(angles.x) * Rotation::Y(angles.y) * Rotation::Z(angles.z);
    AddCrystal(sugar, tables::icosahedron, tables::icosahedronIndices, position, rotation,
               {radius, rng(0.48, 1.7) * radius, radius * 0.87});
}

void BuildBerries(SceneAssets& assets, Random& rng) {
    struct Berry {
        Vec3d center;
        double radius;
        Vec3d tipDirection;
    };

    constexpr Berry berries[] = {
        {{-0.203, 0.206, 0.037}, 0.203, {-0.22, 0.88, 0.44}},
        {{0.19, 0.183, 0.048}, 0.185, {0.56, 0.51, 0.63}},
        {{-0.047, 0.302, -0.183}, 0.184, {0.12, 0.88, 0.44}},
    };
    for (auto const& [center, radius, tipDirection] : berries) {
        AddSphere(assets.berries, center, radius, 56, 44, {rng(0.91, 1.14), 0.012, 0.019}, 0.963);
        Vec3d tip = tipDirection.Unit();
        Transform calyx{center + tip * (radius * 0.925), Rotation::FromUp(tip)};
        AddSphere(assets.calyx, calyx.Apply({0, 0.006, 0}), 0.026, 10, 7);
        for (int i = 0; i < 5; ++i) {
            double angle = tau * i / 5;
            Vec3d base = calyx.Apply({0.025 * cos(angle), 0.012, 0.025 * sin(angle)});
            Vec3d offset = calyx.rotation.Apply(Vec3d{cos(angle), 0.49, sin(angle)}.Unit()) * 0.023;
            AddCylinder(assets.calyx, base - offset, base + offset, 0.013, {}, 0);
        }

        // Sample the sugar before moving to the next berry: all builders share one seed.
        for (int j = 0; j < 450; ++j) {
            double y = rng(-0.87, 1.0);
            double angle = rng(0, tau);
            double ringRadius = sqrt(1 - y * y);
            if (rng() > (0.44 + 0.48 * y) * (0.75 + 0.25 * sin(angle * 5 + y * 6))) {
                continue;
            }
            AddSugarCrystal(
                assets.sugar, rng,
                center + Vec3d{ringRadius * cos(angle), y * 0.964, ringRadius * sin(angle)} * (radius * 1.003),
                rng(0.0015, 0.010));
        }
    }
}

void BuildSugarDust(Mesh& sugar, Random& rng) {
    for (int j = 0; j < 175; ++j) {
        double angle = rng(0, tau);
        double radius = 0.19 + pow(rng(), 2.6) * 0.82;
        double x = cos(angle) * radius, z = sin(angle) * radius;
        if (std::hypot(x - 0.17, z - 0.22) <= 1.24) {
            AddSugarCrystal(sugar, rng, {x, 0.006, z}, rng(0.002, 0.009));
        }
    }
}

void BuildGoldFlakes(Mesh& gold, Random& rng) {
    for (int i = 0; i < 26; ++i) {
        double angle = rng(0, tau);
        double radius = rng(0.29, 0.84);
        double x = radius * cos(angle), z = radius * sin(angle);
        if (std::hypot(x - 0.17, z - 0.22) > 1.19) {
            continue;
        }
        AddCrystal(gold, tables::dodecahedron, tables::dodecahedronIndices, {x, 0.007, z}, Rotation::Y(angle * 4),
                   {rng(0.008, 0.034), 0.0027, rng(0.006, 0.02)});
    }
}

void BuildGarnish(SceneAssets& assets, Random& rng) {
    BuildMintLeaves(assets.leaves);
    BuildBerries(assets, rng);
    BuildSugarDust(assets.sugar, rng);
    BuildGoldFlakes(assets.gold, rng);
}

void BuildTable(SceneAssets& assets) {
    AddSurface(assets.desk, 1, 1,
               [](double s, double t, int) { return Vertex({(s - 0.5) * 95, -0.28, (t - 0.5) * 95}); },
               {.flipWinding = true});
    for (int layerIndex = 0; layerIndex < 3; ++layerIndex) {
        Transform base{{-3.11, -0.218, 0.68}, Rotation::Y(-0.476)};
        auto layer = base
                     * Transform{{(layerIndex - 1) * 0.065, layerIndex * 0.027, -layerIndex * 0.18},
                                 Rotation::Y((layerIndex - 1) * 0.034)};
        AddSurface(assets.linen, 104, 60,
                   [&](double s, double t, int) {
                       double z = (t - 0.5) * 10.7, x = (s - 0.5) * 2.74;
                       double u = x + 0.12 * sin(z * 0.62);
                       double y = 0.033 * sin(6 * u + z * 0.83) + 0.035 * sin(11 * u + z * 0.58)
                                  + 0.016 * cos(18 * u - 0.6 * z) + 0.005 * cos(29 * u + 0.69 * z);
                       y += 0.124 * exp(-Square(4 * (u + 0.43))) + 0.029 * exp(-Square(14 * (x - 1.23)));
                       y += 0.009 * abs(x) + 0.015 * sin(2 * z + 3 * x);
                       Vec3d localPosition{x, y, z};
                       return Vertex::Linen(layer.Apply(localPosition), s, t, localPosition);
                   },
                   {.flipWinding = true});
    }
    AddSphere(assets.sky, {}, 49, 48, 32);
}

Vec3d LinearColor(unsigned rgb) {
    auto channel = [](unsigned v) {
        double c = (v & 255) / 255.0;
        return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
    };
    return {channel(rgb >> 16), channel(rgb >> 8), channel(rgb)};
}

void EnforceMinRadius(Vec3d& point, double radius) {
    double distance = std::hypot(point.x, point.z);
    if (distance < radius) {
        point.x *= radius / distance;
        point.z *= radius / distance;
    }
}

// Sample the closed Catmull-Rom curve by distance and spread the residual
// rotation around the loop so the cable joins smoothly at the seam.
void AddCable(Mesh& mesh, std::span<Vec3d const> points, Vec3d color) {
    constexpr int samples = 200, segments = 350, sides = 5;
    std::array<double, samples + 1> lengths{};
    auto at = [&](double t) { return SampleCurve(points, t, CurveTopology::Closed); };
    Vec3d previous = at(0);
    for (int i = 1; i <= samples; ++i) {
        Vec3d point = at(double(i) / samples);
        lengths[i] = lengths[i - 1] + (point - previous).Length();
        previous = point;
    }

    auto rotate = [](Vec3d v, Vec3d axis, double angle) {
        double c = cos(angle);
        return v * c + axis.Cross(v) * sin(angle) + axis * (axis.Dot(v) * (1 - c));
    };
    std::array<Vec3d, segments + 1> center, tangent, normal;
    for (int i = 0; i <= segments; ++i) {
        double distance = (double(i) / segments) * lengths.back();
        auto upper = std::lower_bound(lengths.begin() + 1, lengths.end(), distance) - lengths.begin();
        double fraction = (distance - lengths[upper - 1]) / (lengths[upper] - lengths[upper - 1]);
        double t = (double(upper - 1) + fraction) / samples;
        center[i] = at(t);
        Vec3d direction = (at(min(1.0, t + 0.0001)) - at(max(0.0, t - 0.0001))).Unit();
        tangent[i] = direction;
        if (i == 0) {
            Vec3d axis = abs(direction.y) <= abs(direction.x) ? worldUp : Vec3d{1, 0, 0};
            if (abs(direction.z) <= min(abs(direction.x), abs(direction.y))) {
                axis = {0, 0, 1};
            }
            normal[i] = direction.Cross(direction.Cross(axis).Unit());
        } else {
            Vec3d axis = tangent[i - 1].Cross(direction);
            normal[i] = normal[i - 1];
            if (axis.Length() > std::numeric_limits<double>::epsilon()) {
                normal[i] = rotate(normal[i], axis.Unit(), acos(Clamp(tangent[i - 1].Dot(direction), -1, 1)));
            }
        }
    }
    double twist = acos(Clamp(normal.front().Dot(normal.back()), -1, 1)) / segments;
    if (tangent.front().Dot(normal.front().Cross(normal.back())) > 0) {
        twist = -twist;
    }
    for (int i = 0; i <= segments; ++i) {
        int k = i % segments;
        Vec3d twistedNormal = rotate(normal[k], tangent[k], twist * k);
        Vec3d binormal = tangent[k].Cross(twistedNormal);
        for (int j = 0; j <= sides; ++j) {
            double angle = tau * j / sides;
            Vec3d radial = (binormal * sin(angle) - twistedNormal * cos(angle)).Unit();
            auto id = uint32_t(mesh.vertices.size());
            mesh.vertices.emplace_back(center[k] + radial * 0.009, radial, double(i) / segments, double(j) / sides,
                                       color);
            if (i > 0 && j > 0) {
                auto diagonal = id - sides - 2;
                mesh.indices.insert(mesh.indices.end(), {diagonal, id - 1, diagonal + 1, id - 1, id, diagonal + 1});
            }
        }
    }
}

void AddPineShoot(SceneAssets& assets, Random& rng, Vec3d start, Vec3d end, double scale, int count, Vec3d bark) {
    auto& needles = assets.needles;
    AddCylinder(assets.branches, start, end, 0.023 * scale, bark);
    Vec3d direction = (end - start).Unit();
    Vec3d axis = direction.Cross(worldUp).Unit();
    Vec3d across = axis.Cross(direction).Unit();
    double turn = rng() * 6;
    for (int i = 0; i < count; ++i) {
        turn += 2.39996 + rng(-0.23, 0.23);
        double t = double(i) / count;
        Vec3d base = Lerp(start, end, t);
        Vec3d away = axis * cos(turn) + across * sin(turn);
        Vec3d cross = direction.Cross(away);
        double spread = rng(0.7, 1.08);
        double length = scale * rng(0.265, 0.49) * (1 - t * 0.21);
        Vec3d tip = base + away * (length * (spread - 0.56 * t)) + direction * (length * (0.53 + 0.49 * t));
        tip.y += 0.055 * scale;
        EnforceMinRadius(tip, 3.733);
        Vec3d normal = (away * 0.72 - direction * 0.61 + cross * rng(-0.56, 0.56)).Unit();
        Vec3d side = cross * (rng(0.006, 0.017) * scale);
        Vec3d color{rng(0.016, 0.065), rng(0.067, 0.162), rng(0.021, 0.061)};
        color = color * rng(0.46, 1.06);
        if (rng() < 0.106) {
            color = {0.103, 0.166, 0.044};
        }
        auto id = uint32_t(needles.vertices.size());
        needles.vertices.emplace_back(base - side, normal, 0, 0, color * 0.51);
        needles.vertices.emplace_back(base + side, normal, 0, 0, color * 0.51);
        needles.vertices.emplace_back(tip + side * 0.28, normal, 0, 0, color * 1.12);
        needles.vertices.emplace_back(tip - side * 0.17, normal, 0, 0, color * 1.12);
        AddQuad(needles, id, id + 1, id + 2, id + 3);
    }
}

void AddPineSprig(SceneAssets& assets, Random& rng, Vec3d start, Vec3d end, double size, Vec3d bark) {
    AddCylinder(assets.branches, start, end, 0.044 * size, bark);
    Vec3d direction = (end - start).Unit();
    Vec3d sideways = direction.Cross(worldUp).Unit();
    int shootPairs = int(round((start - end).Length() * 2.54 / size)) + 2;
    for (int j = 0; j < shootPairs; ++j) {
        double t = double(j) / shootPairs;
        double length = size * (1.33 - 0.62 * t);
        Vec3d origin = Lerp(start, end, t);
        for (int side : {-1, 1}) {
            // Sample in a fixed order independent of function argument evaluation order.
            Vec3d tip = origin + direction * (length * rng(0.56, 0.9));
            tip += sideways * (side * length * rng(0.45, 0.92));
            tip.y += rng(-0.16, 0.38);
            EnforceMinRadius(tip, 3.827);
            AddPineShoot(assets, rng, origin, tip, size * rng(0.78, 1.14), int(round(147 * length)), bark);
        }
        if (j % 2 == 0) {
            AddPineShoot(assets, rng, origin, origin + direction * (length * 0.54) + worldUp * (length * 0.52),
                         size * 0.88, 115, bark);
        }
    }
    AddPineShoot(assets, rng, Lerp(start, end, 0.87), end + direction * (0.64 * size), size, 130, bark);
}

void BuildPineBranches(SceneAssets& assets, Random& rng) {
    Vec3d bark = LinearColor(0x412419);
    assets.needles.vertices.reserve(660000);
    assets.needles.indices.reserve(990000);
    auto sprig = [&](Vec3d start, Vec3d end, double scale) { AddPineSprig(assets, rng, start, end, scale, bark); };
    for (int i = 0; i < 12; ++i) {
        double angle = i * tau / 12;
        double tipAngle = angle + 0.34;
        Vec3d to{sin(tipAngle) * 4.39, rng(-0.06, 0.42), -cos(tipAngle) * 4.39};
        sprig({sin(angle) * 7.8, 0.29, -cos(angle) * 7.8}, to, rng(0.98, 1.38));
    }
    sprig({-6.26, 0.13, -2.2}, {-3.79, 0.02, -1.8}, 0.87);
    sprig({-5.12, -0.13, 3.8}, {-3.91, -0.15, 2.04}, 0.90);
    sprig({5.1, -0.08, -1.05}, {4.10, -0.12, -0.34}, 0.78);
    sprig({5.9, 0.34, -2.6}, {2.32, 0.1, -3.66}, 0.84);
    sprig({-3.4, 0.09, -4.7}, {-1.14, -0.11, -4.28}, 0.75);
    for (int i = 0; i < 22; ++i) {
        double angle = tau * i / 22;
        double tipAngle = angle + 0.35;
        Vec3d from{8.85 * sin(angle), rng(1.41, 3.0), 8.85 * cos(angle)};
        Vec3d to{6.98 * sin(tipAngle), rng(0.67, 2.63), 6.98 * cos(tipAngle)};
        sprig(from, to, rng(1.1, 1.65));
    }
}

struct HollyCluster {
    Vec3d origin;
    int berryCount;
    double berryRadius;
};

void BuildHollyClusters(SceneAssets& assets, Random& rng) {
    constexpr HollyCluster clusters[] = {
        {{-3.48, 0.23, -2.66}, 8, 0.139}, {{-4.56, 0.16, -0.86}, 7, 0.13}, {{3.21, 0.16, -2.27}, 7, 0.128},
        {{4.15, 0.31, -1.16}, 7, 0.131},  {{-3.98, 0.12, 1.73}, 5, 0.16},  {{2.74, 0.23, -4.04}, 9, 0.121},
        {{-2.26, 0.19, -4.78}, 8, 0.129},
    };
    Vec3d twigs = LinearColor(0x392513);
    Vec3d spot = LinearColor(0x320f04);
    auto addCluster = [&](HollyCluster cluster) {
        auto [x, y, z] = cluster.origin;
        Vec3d base{x, y - 0.43, z - 0.26};
        for (int i = 0; i < cluster.berryCount; ++i) {
            Vec3d center{x + rng(-0.44, 0.44), y + rng(-0.08, 0.22), z + rng(-0.42, 0.42)};
            EnforceMinRadius(center, 4.12);
            AddCylinder(assets.branches, base, center, 0.012, twigs);
            double radius = rng(cluster.berryRadius * 0.75, cluster.berryRadius * 1.31);
            AddSphere(assets.holly, center, radius, 18, 12);
            Vec3d tip = center + Vec3d{rng(-0.6, 0.6), rng(0.2, 0.8), 0.6}.Unit() * radius;
            AddSphere(assets.branches, tip, 0.021, 6, 5, spot);
        }
    };

    for (auto cluster : clusters) {
        addCluster(cluster);
    }
    for (int i = 0; i < 18; ++i) {
        double angle = tau * i / 18;
        addCluster({{5.17 * sin(angle), rng(0.17, 0.58), 5.17 * cos(angle)}, 9, 0.136});
    }
}

void AddBulb(SceneAssets& assets, Vec3d position, double scale) {
    AddSphere(assets.bulbs, position, 0.026 * scale, 12, 8, {8.4, 3.9, 0.82});
    AddSurface(assets.glows, 1, 1, [&](double s, double t, int) { return Vertex::Glow(position, scale, s, t); },
               {.generateNormals = false});
}

void BuildLightStrings(SceneAssets& assets, Random& rng) {
    // Some cable points have no bulb; the count controls the shape of each wire.
    struct LightRing {
        int pointCount;
        double radius, baseHeight;
    };

    constexpr LightRing rings[] = {
        {43, 4.69, 0.41},
        {59, 6.23, 1.08},
        {72, 8.91, 1.94},
    };
    Vec3d wire = LinearColor(0x50351c);
    for (int k = 0; k < std::ssize(rings); ++k) {
        auto const& ring = rings[k];
        std::vector<Vec3d> points;
        for (int i = 0; i < ring.pointCount; ++i) {
            double angle = tau * (i + rng(-0.33, 0.33)) / ring.pointCount + k * 0.73;
            double radius = ring.radius + rng(-0.5, 0.5);
            double y = ring.baseHeight + sin(angle * 5 + k * 2) * 0.46 + rng(-0.265, 0.55);
            Vec3d position{radius * sin(angle), max(0.086, y), -radius * cos(angle)};
            points.push_back(position);
            if (rng() < 0.62) {
                AddBulb(assets, position, rng(0.61, 1.56));
            }
        }
        AddCable(assets.branches, points, wire);
    }
}

void BuildBackgroundLights(SceneAssets& assets, Random& rng) {
    for (int i = 0; i < 69; ++i) {
        double angle = tau * rng();
        double radius = rng(9, 13);
        Vec3d position{radius * sin(angle), rng(1.42, 6.48), radius * cos(angle)};
        AddBulb(assets, position, rng(0.66, 2.14));
    }
}

void BuildGreeneryAndLights(SceneAssets& assets, Random& rng) {
    BuildPineBranches(assets, rng);
    BuildHollyClusters(assets, rng);
    BuildLightStrings(assets, rng);
    BuildBackgroundLights(assets, rng);
}
} // namespace

SceneAssets::SceneAssets() {
    Random rng;
    noise.resize(64 * 64 * 64 * 4);
    for (auto& b : noise) {
        b = uint8_t(rng() * 256);
    }
    BuildPlate(plate);
    BuildCaramel(caramel);
    BuildSpoon(spoon);
    spoon.BuildPickBounds();
    BuildGarnish(*this, rng);
    BuildTable(*this);
    BuildGreeneryAndLights(*this, rng);
}
} // namespace cake
