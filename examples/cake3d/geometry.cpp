#include "geometry.h"
#include "tables.h"
#ifdef CAKE_GPU_RECIPE
#include "gpu_scene_recipe.h"
#endif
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

Float3 Mesh::Pivot() const {
    Float3 lower{10, 10, 10}, upper{-10, -10, -10};
    for (auto const& vertex : vertices) {
        Float3 point = vertex.position;
        lower = {min(lower.x, point.x), min(lower.y, point.y), min(lower.z, point.z)};
        upper = {max(upper.x, point.x), max(upper.y, point.y), max(upper.z, point.z)};
    }
    return {(lower.x + upper.x) * 0.5f, lower.y, (lower.z + upper.z) * 0.5f};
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
        // Allow for rounding at box faces before the triangle test.
        auto pad = XMVectorReplicate(0.00002f);
        BoundingBox::CreateFromPoints(pickBounds[start / pickBatchIndices], XMVectorSubtract(lower, pad),
                                      XMVectorAdd(upper, pad));
    }
}

// Pick undeformed triangles on both sides. The ray starts in tray space;
// the exact intersection and result stay in mesh space.
std::optional<Hit> Ray::Intersect(Mesh const& mesh, Transform meshToTray) const {
    Float3 localOrigin = meshToTray.rotation.Inverse(origin - meshToTray.position);
    Float3 localDirection = meshToTray.rotation.Inverse(direction);
    auto originFloat = xx::LoadFloat3(localOrigin);
    auto directionFloat = DirectX::XMVector3Normalize(xx::LoadFloat3(localDirection));
    float nearest = std::numeric_limits<float>::infinity();
    Float3 normal{};
    auto vertex = [&](size_t i) { return mesh.vertices[mesh.indices[i]].position; };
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
            Float3 vertexA = vertex(i);
            Float3 edgeAB = vertex(i + 1) - vertexA;
            Float3 edgeAC = vertex(i + 2) - vertexA;
            Float3 directionCrossAC = xx::Cross3(localDirection, edgeAC);
            float determinant = xx::Dot3(edgeAB, directionCrossAC);
            if (abs(determinant) < 1e-13f) {
                continue;
            }
            Float3 fromA = localOrigin - vertexA;
            float u = xx::Dot3(fromA, directionCrossAC) / determinant;
            if (u < 0 || u > 1) {
                continue;
            }
            Float3 originCrossAB = xx::Cross3(fromA, edgeAB);
            float v = xx::Dot3(localDirection, originCrossAB) / determinant;
            if (v < 0 || u + v > 1) {
                continue;
            }
            float distance = xx::Dot3(edgeAC, originCrossAB) / determinant;
            if (distance >= 0 && distance < nearest) {
                nearest = distance;
                normal = xx::Cross3(edgeAB, edgeAC);
            }
        }
    }
    if (!std::isfinite(nearest)) {
        return {};
    }
    if (xx::Dot3(normal, localDirection) > 0) {
        normal = -normal;
    }
    return Hit{localOrigin + localDirection * nearest, xx::Normalize3(normal)};
}

namespace {
struct Random {
    uint32_t seed = 35171059;

    float operator()(float a = 0, float b = 1) {
        seed = seed * 1664525u + 1013904223u;
        return a + seed / 4294967296.0f * (b - a);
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
            mesh.vertices.push_back(makeVertex(float(i) / columns, float(j) / rows, j));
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
        auto origin = a.position;
        Float3 faceNormal = xx::Cross3(b.position - origin, c.position - origin);
        a.normal += faceNormal;
        b.normal += faceNormal;
        c.normal += faceNormal;
    }
    for (size_t i = firstVertex; i < mesh.vertices.size(); ++i) {
        mesh.vertices[i].normal = xx::Normalize3(mesh.vertices[i].normal);
    }
}

void AddSphere(Mesh& mesh, Float3 center, float radius, int columns, int rows, Float3 color = {},
               float verticalScale = 1.0f) {
    for (int j = 0; j <= rows; ++j) {
        for (int i = 0; i <= columns; ++i) {
            float s = float(i) / columns, t = float(j) / rows;
            Float3 radial{-std::cos(tau * s) * std::sin(pi * t), std::cos(pi * t) * verticalScale,
                          std::sin(tau * s) * std::sin(pi * t)};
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
Float3 SampleCurve(std::span<Float3 const> points, float t, CurveTopology topology) {
    bool closed = topology == CurveTopology::Closed;
    int count = int(points.size());
    float segment = t * (closed ? count : count - 1);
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
    Float3 previous = get(index - 1);
    Float3 start = get(index);
    Float3 end = get(index + 1);
    Float3 next = get(index + 2);

    // Knot intervals are the square roots of the chord lengths.
    float before = std::sqrt(xx::Length3(start - previous));
    float span = std::sqrt(xx::Length3(end - start));
    float after = std::sqrt(xx::Length3(next - end));
    Float3 startTangent =
        ((start - previous) * (1 / before) - (end - previous) * (1 / (before + span)) + (end - start) * (1 / span))
        * span;
    Float3 endTangent =
        ((end - start) * (1 / span) - (next - start) * (1 / (span + after)) + (next - end) * (1 / after)) * span;
    float fraction = segment - index;
    return start + startTangent * fraction + ((end - start) * 3 - startTangent * 2 - endTangent) * Square(fraction)
           + ((start - end) * 2 + startTangent + endTangent) * (Square(fraction) * fraction);
}

struct ProfilePoint {
    float radius;
    float y;
};

void BuildPlate(Mesh& plate) {
    constexpr ProfilePoint profile[] = {
        {0.0001f, -0.21f}, {1.5f, -0.21f},   {1.62f, -0.212f},  {1.67f, -0.221f}, {1.71f, -0.245f},
        {1.75f, -0.265f},  {1.86f, -0.265f}, {1.896f, -0.255f}, {1.91f, -0.215f}, {1.94f, -0.18f},
        {2.05f, -0.158f},  {2.37f, -0.137f}, {2.53f, -0.114f},  {2.7f, -0.067f},  {2.88f, 0.012f},
        {3.09f, 0.085f},   {3.28f, 0.139f},  {3.44f, 0.172f},   {3.55f, 0.19f},   {3.586f, 0.205f},
        {3.611f, 0.22f},   {3.619f, 0.241f}, {3.616f, 0.26f},   {3.605f, 0.273f}, {3.58f, 0.279f},
        {3.54f, 0.28f},    {3.49f, 0.276f},  {3.42f, 0.27f},    {3.35f, 0.262f},  {3.25f, 0.246f},
        {3.11f, 0.217f},   {2.99f, 0.184f},  {2.86f, 0.145f},   {2.76f, 0.105f},  {2.67f, 0.073f},
        {2.58f, 0.043f},   {2.49f, 0.023f},  {2.39f, 0.012f},   {2.25f, 0.004f},  {2.15f, 0.002f},
        {1.89f, 0.0001f},  {1.65f, 0},       {0.0001f, 0}};
    constexpr int rows = int(std::size(profile));
    for (int i = 0; i <= 384; ++i) {
        float angle = tau * i / 384;
        for (int j = 0; j < rows; ++j) {
            auto [radius, y] = profile[j];
            auto& prev = profile[max(0, j - 1)];
            auto& next = profile[min(rows - 1, j + 1)];
            float dr = next.radius - prev.radius;
            float dy = next.y - prev.y;
            Float3 normal{dy * std::sin(angle), -dr, dy * std::cos(angle)};
            plate.vertices.emplace_back(Float3{radius * std::sin(angle), y, radius * std::cos(angle)},
                                        xx::Normalize3(normal));
            uint32_t id = i * rows + j;
            if (i > 0 && j > 0) {
                AddQuad(plate, id - 1, id, id - rows, id - rows - 1);
            }
        }
    }
}

void BuildCaramel(Mesh& caramel) {
    constexpr float poolRadius = 2.242f;
    static constexpr float radii[] = {0.01f,  1.28f,  1.47f,  1.55f,  1.58f,  1.61f,  1.65f,  1.7f,   1.78f,
                                      1.88f,  1.96f,  2.01f,  2.046f, 2.079f, 2.105f, 2.13f,  2.149f, 2.168f,
                                      2.184f, 2.196f, 2.207f, 2.217f, 2.226f, 2.233f, 2.237f, 2.240f, 2.242f};
    AddSurface(caramel, 384, int(std::size(radii)) - 1,
               [&](float s, float t, int j) {
                   float angle = tau * s;
                   float edgeRadius = poolRadius + 0.029f * std::cos(3 * angle - 0.45f)
                                      + 0.017f * std::sin(angle * 5 + 1) + 0.008f * std::sin(9 * angle)
                                      + 0.008f * std::cos(13 * angle) + 0.008f * std::sin(2 * angle);
                   float radius = radii[j] * edgeRadius / poolRadius;
                   float edgeDistance = edgeRadius - radius;
                   float y = 0.038f + 0.0035f * std::sin(angle * 6 + radius * 5)
                             - 0.0285f * std::exp(-max(0.0f, edgeDistance) * 70)
                             + 0.004f * std::sin(3 * angle + 0.4f);
                   if (t == 1) {
                       y = 0.004f;
                   }
                   return Vertex({std::sin(angle) * radius, y, std::cos(angle) * radius}, {}, edgeDistance, t);
               },
               {.flipWinding = true});
}

void BuildSpoonBowl(Mesh& mesh) {
    std::vector<ProfilePoint> path;
    for (int i = 0; i <= 40; ++i) {
        float t = max(0.001f, std::sin(pi * 0.491f * i / 40));
        path.push_back({t, 0.206f * (0.81f * t * t + 0.19f * std::pow(t, 6.0f))});
    }
    path.insert(path.end(),
                {{1.003f, 0.208f}, {1.012f, 0.208f}, {1.019f, 0.204f}, {1.021f, 0.2f}, {1.021f, 0.193f}});
    for (int i = 40; i >= 0; --i) {
        float t = max(0.001f, std::sin(pi * 0.49f * i / 40));
        path.push_back({t * 1.021f, 0.211f * (0.81f * t * t + 0.19f * std::pow(t, 6.0f)) - 0.022f});
    }
    AddSurface(mesh, 144, int(path.size()) - 1, [&](float s, float, int j) {
        auto [radius, height] = path[j];
        float angle = s * tau;
        float x = radius * std::cos(angle);
        return Vertex({0.705f * x,
                       height + 0.037f * x - 0.03f * (1 - x * x) * Square(std::sin(angle)) * radius * radius,
                       0.461f * std::sin(angle) * radius * (1 - 0.145f * x)});
    });
}

void BuildSpoonHandle(Mesh& mesh) {
    // Sample the center line and half-width together to preserve the curve's knot spacing.
    struct HandlePoint {
        float x, y, halfWidth;
    };

    constexpr HandlePoint profile[] = {{0.57f, 0.184f, 0.093f}, {0.705f, 0.23f, 0.081f}, {0.82f, 0.256f, 0.066f},
                                       {1.02f, 0.288f, 0.057f}, {1.33f, 0.312f, 0.061f}, {1.85f, 0.32f, 0.072f},
                                       {2.39f, 0.314f, 0.095f}, {2.87f, 0.293f, 0.13f},  {3.26f, 0.27f, 0.173f},
                                       {3.51f, 0.253f, 0.19f},  {3.66f, 0.246f, 0.159f}, {3.75f, 0.244f, 0.103f},
                                       {3.78f, 0.243f, 0.008f}};

    std::array<Float3, std::size(profile)> controlPoints;
    for (size_t i = 0; i < controlPoints.size(); ++i) {
        auto [x, y, halfWidth] = profile[i];
        controlPoints[i] = {x, y, halfWidth};
    }
    AddSurface(mesh, 56, 128, [&](float s, float t, int) {
        Float3 sample = SampleCurve(controlPoints, t, CurveTopology::Open);
        float sine = std::sin(tau * s);
        float cosine = std::cos(tau * s);
        float z = sample.z * std::copysign(std::pow(abs(sine), 0.83f), sine);
        float thickness = 0.025f * (0.92f + 0.28f * std::exp(-Square((t - 0.857f) / 0.16f)));
        float y = sample.y + thickness * std::copysign(std::pow(abs(cosine), 0.74f), cosine) - 0.008f * sine * sine
                  + 0.003f * std::exp(-Square((abs(sine) - 0.84f) * 19));
        return Vertex({sample.x, y, z});
    });
}

void BuildSpoon(Mesh& mesh) {
    BuildSpoonBowl(mesh);
    BuildSpoonHandle(mesh);
}

void AddCylinder(Mesh& mesh, Float3 start, Float3 end, float radius, Float3 color, float taper = 0.42f) {
    Float3 axis = end - start;
    Rotation rotation = Rotation::FromUp(xx::Normalize3(axis));
    AddSurface(mesh, 6, 1,
               [&](float s, float t, int) {
                   Float3 radial = rotation.Apply({std::sin(tau * s), 0, std::cos(tau * s)});
                   return Vertex(start + axis * t + radial * (radius * Lerp(1.0f, taper, t)),
                                 radial + xx::Normalize3(axis) * (radius * (1 - taper) / xx::Length3(axis)), s, t,
                                 color);
               },
               {.generateNormals = false});
    auto addCap = [&](Float3 center, float size, float sign) {
        uint32_t id = uint32_t(mesh.vertices.size());
        mesh.vertices.emplace_back(center, rotation.y * sign, 0.0f, 0.0f, color);
        for (int i = 0; i <= 6; ++i) {
            float angle = sign * tau * i / 6;
            Float3 edge = center + rotation.Apply({std::sin(angle) * size, 0, std::cos(angle) * size});
            mesh.vertices.emplace_back(edge, rotation.y * sign, 0.0f, 0.0f, color);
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

void AddCrystal(Mesh& mesh, std::span<Float3 const> shape, std::span<int const> indices, Float3 position,
                Rotation rotation, Float3 scale) {
    auto transform = [&](Float3 v) { return rotation.Apply({v.x * scale.x, v.y * scale.y, v.z * scale.z}); };
    for (size_t i = 0; i < indices.size(); i += 3) {
        Float3 a = shape[indices[i]];
        Float3 b = shape[indices[i + 1]];
        Float3 c = shape[indices[i + 2]];
        Float3 normal = xx::Normalize3(transform(xx::Normalize3(xx::Cross3(b - a, c - a))));
        for (Float3 v : {a, b, c}) {
            mesh.indices.push_back(uint32_t(mesh.vertices.size()));
            mesh.vertices.push_back(Vertex::Crystal(position + transform(v), normal, v));
        }
    }
}

struct MintLeaf {
    Float3 origin;
    float length, width, angle, lift, lean;
};

void BuildMintLeaves(Mesh& leaves) {
    constexpr MintLeaf mint[] = {
        {{-0.063f, 0.014f, -0.058f}, 0.83f, 0.224f, 3.40f, 0.167f, -0.56f},
        {{-0.075f, 0.012f, -0.087f}, 0.69f, 0.184f, 4.33f, 0.437f, -0.42f},
        {{0.075f, 0.018f, -0.090f}, 0.667f, 0.22f, 5.43f, 0.313f, -0.42f},
        {{-0.067f, 0.01f, -0.073f}, 0.70f, 0.19f, 2.82f, 0.082f, 0.29f},
    };
    for (auto const& [origin, length, width, angle, lift, lean] : mint) {
        AddSurface(leaves, 18, 72, [&](float s, float t, int) {
            float v = (s - 0.5f) * 2;
            float leafWidth = std::pow(max(0.0001f, std::sin(t * pi)), 0.78f) * width * (1 - 0.33f * t);
            float offset = leafWidth * v * (1 + 0.054f * (abs(std::fmod(t * 18, 1.0f) - 0.5f) * 4 - 1));
            float bend = 0.18f * length * std::sin(t * pi) + t * lift + 0.025f * std::sin(t * 9) * v;
            float side = 0.097f * abs(v) * std::sin(t * pi) - 0.035f * v * v * std::sin(t * pi)
                         + 0.018f * abs(v) * std::sin(15 * t);
            float along = t * length;
            float across = offset + 0.046f * std::sin(t * 4);
            return Vertex({std::cos(angle) * along - std::sin(angle) * across + origin.x,
                           bend + side + offset * lean + origin.y,
                           std::sin(angle) * along + std::cos(angle) * across + origin.z},
                          {}, v, t);
        });
    }
}

void AddSugarCrystal(Mesh& sugar, Random& rng, Float3 position, float radius) {
    Float3 angles{rng(0, 6.3f), rng(0, 6.3f), rng(0, 6.3f)};
    float yScale = rng(0.48f, 1.7f) * radius;
#ifdef CAKE_GPU_RECIPE
    recipe::recordSugar(position.x, position.y, position.z, radius, angles.x, angles.y, angles.z, yScale);
#endif
    auto rotation = Rotation::X(angles.x) * Rotation::Y(angles.y) * Rotation::Z(angles.z);
    AddCrystal(sugar, tables::icosahedron, tables::icosahedronIndices, position, rotation,
               {radius, yScale, radius * 0.87f});
}

void BuildBerries(SceneAssets& assets, Random& rng) {
    struct Berry {
        Float3 center;
        float radius;
        Float3 tipDirection;
    };

    constexpr Berry berries[] = {
        {{-0.203f, 0.206f, 0.037f}, 0.203f, {-0.22f, 0.88f, 0.44f}},
        {{0.19f, 0.183f, 0.048f}, 0.185f, {0.56f, 0.51f, 0.63f}},
        {{-0.047f, 0.302f, -0.183f}, 0.184f, {0.12f, 0.88f, 0.44f}},
    };
    for (auto const& [center, radius, tipDirection] : berries) {
        Float3 berryColor{rng(0.91f, 1.14f), 0.012f, 0.019f};
#ifdef CAKE_GPU_RECIPE
        recipe::recordBerry(berryColor.x, berryColor.y, berryColor.z);
#endif
        AddSphere(assets.berries, center, radius, 56, 44, berryColor, 0.963f);
        Float3 tip = xx::Normalize3(tipDirection);
        Transform calyx{center + tip * (radius * 0.925f), Rotation::FromUp(tip)};
        AddSphere(assets.calyx, calyx.Apply({0, 0.006f, 0}), 0.026f, 10, 7);
        for (int i = 0; i < 5; ++i) {
            float angle = tau * i / 5;
            Float3 base = calyx.Apply({0.025f * std::cos(angle), 0.012f, 0.025f * std::sin(angle)});
            Float3 offset =
                calyx.rotation.Apply(xx::Normalize3(Float3{std::cos(angle), 0.49f, std::sin(angle)})) * 0.023f;
            AddCylinder(assets.calyx, base - offset, base + offset, 0.013f, {}, 0);
        }

        // Sample the sugar before moving to the next berry: all builders share one seed.
        for (int j = 0; j < 450; ++j) {
            float y = rng(-0.87f, 1.0f);
            float angle = rng(0, tau);
            float ringRadius = std::sqrt(1 - y * y);
            if (rng() > (0.44f + 0.48f * y) * (0.75f + 0.25f * std::sin(angle * 5 + y * 6))) {
                continue;
            }
            AddSugarCrystal(assets.sugar, rng,
                            center
                                + Float3{ringRadius * std::cos(angle), y * 0.964f, ringRadius * std::sin(angle)}
                                      * (radius * 1.003f),
                            rng(0.0015f, 0.010f));
        }
    }
}

void BuildSugarDust(Mesh& sugar, Random& rng) {
    for (int j = 0; j < 175; ++j) {
        float angle = rng(0, tau);
        float radius = 0.19f + std::pow(rng(), 2.6f) * 0.82f;
        float x = std::cos(angle) * radius, z = std::sin(angle) * radius;
        if (std::hypot(x - 0.17f, z - 0.22f) <= 1.24f) {
            AddSugarCrystal(sugar, rng, {x, 0.006f, z}, rng(0.002f, 0.009f));
        }
    }
}

void BuildGoldFlakes(Mesh& gold, Random& rng) {
    for (int i = 0; i < 26; ++i) {
        float angle = rng(0, tau);
        float radius = rng(0.29f, 0.84f);
        float x = radius * std::cos(angle), z = radius * std::sin(angle);
        if (std::hypot(x - 0.17f, z - 0.22f) > 1.19f) {
            continue;
        }
        float scaleX = rng(0.008f, 0.034f);
        float scaleZ = rng(0.006f, 0.02f);
#ifdef CAKE_GPU_RECIPE
        recipe::recordGold(x, 0.007f, z, angle * 4, scaleX, 0.0027f, scaleZ);
#endif
        AddCrystal(gold, tables::dodecahedron, tables::dodecahedronIndices, {x, 0.007f, z}, Rotation::Y(angle * 4),
                   {scaleX, 0.0027f, scaleZ});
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
               [](float s, float t, int) { return Vertex({(s - 0.5f) * 95, -0.28f, (t - 0.5f) * 95}); },
               {.flipWinding = true});
    for (int layerIndex = 0; layerIndex < 3; ++layerIndex) {
        Transform base{{-3.11f, -0.218f, 0.68f}, Rotation::Y(-0.476f)};
        auto layer = base
                     * Transform{{(layerIndex - 1) * 0.065f, layerIndex * 0.027f, -layerIndex * 0.18f},
                                 Rotation::Y((layerIndex - 1) * 0.034f)};
        AddSurface(assets.linen, 104, 60,
                   [&](float s, float t, int) {
                       float z = (t - 0.5f) * 10.7f, x = (s - 0.5f) * 2.74f;
                       float u = x + 0.12f * std::sin(z * 0.62f);
                       float y = 0.033f * std::sin(6 * u + z * 0.83f) + 0.035f * std::sin(11 * u + z * 0.58f)
                                 + 0.016f * std::cos(18 * u - 0.6f * z) + 0.005f * std::cos(29 * u + 0.69f * z);
                       y += 0.124f * std::exp(-Square(4 * (u + 0.43f)))
                            + 0.029f * std::exp(-Square(14 * (x - 1.23f)));
                       y += 0.009f * abs(x) + 0.015f * std::sin(2 * z + 3 * x);
                       Float3 localPosition{x, y, z};
                       return Vertex::Linen(layer.Apply(localPosition), s, t, localPosition);
                   },
                   {.flipWinding = true});
    }
    AddSphere(assets.sky, {}, 49, 48, 32);
}

Float3 LinearColor(unsigned rgb) {
    auto channel = [](unsigned v) {
        float c = (v & 255) / 255.0f;
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    };
    return {channel(rgb >> 16), channel(rgb >> 8), channel(rgb)};
}

void EnforceMinRadius(Float3& point, float radius) {
    float distance = std::hypot(point.x, point.z);
    if (distance < radius) {
        point.x *= radius / distance;
        point.z *= radius / distance;
    }
}

// Sample the closed Catmull-Rom curve by distance and spread the residual
// rotation around the loop so the cable joins smoothly at the seam.
void AddCable(Mesh& mesh, std::span<Float3 const> points, Float3 color) {
#ifdef CAKE_GPU_RECIPE
    recipe::recordCable(points.data(), points.size(), color.x, color.y, color.z);
#endif
    constexpr int samples = 200, segments = 350, sides = 5;
    std::array<float, samples + 1> lengths{};
    auto at = [&](float t) { return SampleCurve(points, t, CurveTopology::Closed); };
    Float3 previous = at(0);
    for (int i = 1; i <= samples; ++i) {
        Float3 point = at(float(i) / samples);
        lengths[i] = lengths[i - 1] + xx::Length3(point - previous);
        previous = point;
    }

    auto rotate = [](Float3 v, Float3 axis, float angle) {
        float c = std::cos(angle);
        return v * c + xx::Cross3(axis, v) * std::sin(angle) + axis * (xx::Dot3(axis, v) * (1 - c));
    };
    std::array<Float3, segments + 1> center, tangent, normal;
    for (int i = 0; i <= segments; ++i) {
        float distance = (float(i) / segments) * lengths.back();
        auto upper = std::lower_bound(lengths.begin() + 1, lengths.end(), distance) - lengths.begin();
        float fraction = (distance - lengths[upper - 1]) / (lengths[upper] - lengths[upper - 1]);
        float t = (float(upper - 1) + fraction) / samples;
        center[i] = at(t);
        Float3 direction = xx::Normalize3(at(min(1.0f, t + 0.0001f)) - at(max(0.0f, t - 0.0001f)));
        tangent[i] = direction;
        if (i == 0) {
            Float3 axis = abs(direction.y) <= abs(direction.x) ? worldUp : Float3{1, 0, 0};
            if (abs(direction.z) <= min(abs(direction.x), abs(direction.y))) {
                axis = {0, 0, 1};
            }
            normal[i] = xx::Cross3(direction, xx::Normalize3(xx::Cross3(direction, axis)));
        } else {
            Float3 axis = xx::Cross3(tangent[i - 1], direction);
            normal[i] = normal[i - 1];
            if (xx::Length3(axis) > std::numeric_limits<float>::epsilon()) {
                normal[i] = rotate(normal[i], xx::Normalize3(axis),
                                   std::acos(Clamp(xx::Dot3(tangent[i - 1], direction), -1, 1)));
            }
        }
    }
    float twist = std::acos(Clamp(xx::Dot3(normal.front(), normal.back()), -1, 1)) / segments;
    if (xx::Dot3(tangent.front(), xx::Cross3(normal.front(), normal.back())) > 0) {
        twist = -twist;
    }
    for (int i = 0; i <= segments; ++i) {
        int k = i % segments;
        Float3 twistedNormal = rotate(normal[k], tangent[k], twist * k);
        Float3 binormal = xx::Cross3(tangent[k], twistedNormal);
        for (int j = 0; j <= sides; ++j) {
            float angle = tau * j / sides;
            Float3 radial = xx::Normalize3(binormal * std::sin(angle) - twistedNormal * std::cos(angle));
            auto id = uint32_t(mesh.vertices.size());
            mesh.vertices.emplace_back(center[k] + radial * 0.009f, radial, float(i) / segments, float(j) / sides,
                                       color);
            if (i > 0 && j > 0) {
                auto diagonal = id - sides - 2;
                mesh.indices.insert(mesh.indices.end(), {diagonal, id - 1, diagonal + 1, id - 1, id, diagonal + 1});
            }
        }
    }
}

void AddPineShoot(SceneAssets& assets, Random& rng, Float3 start, Float3 end, float scale, int count, Float3 bark) {
    auto& needles = assets.needles;
#ifdef CAKE_GPU_RECIPE
    recipe::recordShoot(start.x, start.y, start.z, end.x, end.y, end.z, scale, uint32_t(count), rng.seed);
    recipe::recordBranchCylinder(start.x, start.y, start.z, end.x, end.y, end.z, 0.023f * scale, 0.42f,
                                 bark.x, bark.y, bark.z);
#endif
    AddCylinder(assets.branches, start, end, 0.023f * scale, bark);
    Float3 direction = xx::Normalize3(end - start);
    Float3 axis = xx::Normalize3(xx::Cross3(direction, worldUp));
    Float3 across = xx::Normalize3(xx::Cross3(axis, direction));
    float turn = rng() * 6;
    for (int i = 0; i < count; ++i) {
        turn += 2.39996f + rng(-0.23f, 0.23f);
        float t = float(i) / count;
        Float3 base = Lerp(start, end, t);
        Float3 away = axis * std::cos(turn) + across * std::sin(turn);
        Float3 cross = xx::Cross3(direction, away);
        float spread = rng(0.7f, 1.08f);
        float length = scale * rng(0.265f, 0.49f) * (1 - t * 0.21f);
        Float3 tip = base + away * (length * (spread - 0.56f * t)) + direction * (length * (0.53f + 0.49f * t));
        tip.y += 0.055f * scale;
        EnforceMinRadius(tip, 3.733f);
        Float3 normal = xx::Normalize3(away * 0.72f - direction * 0.61f + cross * rng(-0.56f, 0.56f));
        Float3 side = cross * (rng(0.006f, 0.017f) * scale);
        Float3 color{rng(0.016f, 0.065f), rng(0.067f, 0.162f), rng(0.021f, 0.061f)};
        color = color * rng(0.46f, 1.06f);
        if (rng() < 0.106f) {
            color = {0.103f, 0.166f, 0.044f};
        }
        auto id = uint32_t(needles.vertices.size());
        needles.vertices.emplace_back(base - side, normal, 0.0f, 0.0f, color * 0.51f);
        needles.vertices.emplace_back(base + side, normal, 0.0f, 0.0f, color * 0.51f);
        needles.vertices.emplace_back(tip + side * 0.28f, normal, 0.0f, 0.0f, color * 1.12f);
        needles.vertices.emplace_back(tip - side * 0.17f, normal, 0.0f, 0.0f, color * 1.12f);
        AddQuad(needles, id, id + 1, id + 2, id + 3);
    }
}

void AddPineSprig(SceneAssets& assets, Random& rng, Float3 start, Float3 end, float size, Float3 bark) {
#ifdef CAKE_GPU_RECIPE
    recipe::recordBranchCylinder(start.x, start.y, start.z, end.x, end.y, end.z, 0.044f * size, 0.42f,
                                 bark.x, bark.y, bark.z);
#endif
    AddCylinder(assets.branches, start, end, 0.044f * size, bark);
    Float3 direction = xx::Normalize3(end - start);
    Float3 sideways = xx::Normalize3(xx::Cross3(direction, worldUp));
    int shootPairs = int(std::round(xx::Length3(start - end) * 2.54f / size)) + 2;
    for (int j = 0; j < shootPairs; ++j) {
        float t = float(j) / shootPairs;
        float length = size * (1.33f - 0.62f * t);
        Float3 origin = Lerp(start, end, t);
        for (int side : {-1, 1}) {
            // Sample in a fixed order independent of function argument evaluation order.
            Float3 tip = origin + direction * (length * rng(0.56f, 0.9f));
            tip += sideways * (side * length * rng(0.45f, 0.92f));
            tip.y += rng(-0.16f, 0.38f);
            EnforceMinRadius(tip, 3.827f);
            AddPineShoot(assets, rng, origin, tip, size * rng(0.78f, 1.14f), int(std::round(147 * length)), bark);
        }
        if (j % 2 == 0) {
            AddPineShoot(assets, rng, origin, origin + direction * (length * 0.54f) + worldUp * (length * 0.52f),
                         size * 0.88f, 115, bark);
        }
    }
    AddPineShoot(assets, rng, Lerp(start, end, 0.87f), end + direction * (0.64f * size), size, 130, bark);
}

void BuildPineBranches(SceneAssets& assets, Random& rng) {
    Float3 bark = LinearColor(0x412419);
    assets.needles.vertices.reserve(660000);
    assets.needles.indices.reserve(990000);
    auto sprig = [&](Float3 start, Float3 end, float scale) { AddPineSprig(assets, rng, start, end, scale, bark); };
    for (int i = 0; i < 12; ++i) {
        float angle = i * tau / 12;
        float tipAngle = angle + 0.34f;
        Float3 to{std::sin(tipAngle) * 4.39f, rng(-0.06f, 0.42f), -std::cos(tipAngle) * 4.39f};
        sprig({std::sin(angle) * 7.8f, 0.29f, -std::cos(angle) * 7.8f}, to, rng(0.98f, 1.38f));
    }
    sprig({-6.26f, 0.13f, -2.2f}, {-3.79f, 0.02f, -1.8f}, 0.87f);
    sprig({-5.12f, -0.13f, 3.8f}, {-3.91f, -0.15f, 2.04f}, 0.90f);
    sprig({5.1f, -0.08f, -1.05f}, {4.10f, -0.12f, -0.34f}, 0.78f);
    sprig({5.9f, 0.34f, -2.6f}, {2.32f, 0.1f, -3.66f}, 0.84f);
    sprig({-3.4f, 0.09f, -4.7f}, {-1.14f, -0.11f, -4.28f}, 0.75f);
    for (int i = 0; i < 22; ++i) {
        float angle = tau * i / 22;
        float tipAngle = angle + 0.35f;
        Float3 from{8.85f * std::sin(angle), rng(1.41f, 3.0f), 8.85f * std::cos(angle)};
        Float3 to{6.98f * std::sin(tipAngle), rng(0.67f, 2.63f), 6.98f * std::cos(tipAngle)};
        sprig(from, to, rng(1.1f, 1.65f));
    }
}

struct HollyCluster {
    Float3 origin;
    int berryCount;
    float berryRadius;
};

void BuildHollyClusters(SceneAssets& assets, Random& rng) {
    constexpr HollyCluster clusters[] = {
        {{-3.48f, 0.23f, -2.66f}, 8, 0.139f}, {{-4.56f, 0.16f, -0.86f}, 7, 0.13f},
        {{3.21f, 0.16f, -2.27f}, 7, 0.128f},  {{4.15f, 0.31f, -1.16f}, 7, 0.131f},
        {{-3.98f, 0.12f, 1.73f}, 5, 0.16f},   {{2.74f, 0.23f, -4.04f}, 9, 0.121f},
        {{-2.26f, 0.19f, -4.78f}, 8, 0.129f},
    };
    Float3 twigs = LinearColor(0x392513);
    Float3 spot = LinearColor(0x320f04);
    auto addCluster = [&](HollyCluster cluster) {
        auto [x, y, z] = cluster.origin;
        Float3 base{x, y - 0.43f, z - 0.26f};
        for (int i = 0; i < cluster.berryCount; ++i) {
            Float3 center{x + rng(-0.44f, 0.44f), y + rng(-0.08f, 0.22f), z + rng(-0.42f, 0.42f)};
            EnforceMinRadius(center, 4.12f);
            AddCylinder(assets.branches, base, center, 0.012f, twigs);
            float radius = rng(cluster.berryRadius * 0.75f, cluster.berryRadius * 1.31f);
#ifdef CAKE_GPU_RECIPE
            recipe::recordBranchCylinder(base.x, base.y, base.z, center.x, center.y, center.z, 0.012f, 0.42f,
                                         twigs.x, twigs.y, twigs.z);
            recipe::recordHolly(center.x, center.y, center.z, radius);
#endif
            AddSphere(assets.holly, center, radius, 18, 12);
            Float3 tip = center + xx::Normalize3(Float3{rng(-0.6f, 0.6f), rng(0.2f, 0.8f), 0.6f}) * radius;
#ifdef CAKE_GPU_RECIPE
            recipe::recordBranchSphere(tip.x, tip.y, tip.z, 0.021f, spot.x, spot.y, spot.z);
#endif
            AddSphere(assets.branches, tip, 0.021f, 6, 5, spot);
        }
    };

    for (auto cluster : clusters) {
        addCluster(cluster);
    }
    for (int i = 0; i < 18; ++i) {
        float angle = tau * i / 18;
        addCluster({{5.17f * std::sin(angle), rng(0.17f, 0.58f), 5.17f * std::cos(angle)}, 9, 0.136f});
    }
}

void AddBulb(SceneAssets& assets, Float3 position, float scale) {
#ifdef CAKE_GPU_RECIPE
    recipe::recordBulb(position.x, position.y, position.z, scale);
#endif
    AddSphere(assets.bulbs, position, 0.026f * scale, 12, 8, {8.4f, 3.9f, 0.82f});
    AddSurface(assets.glows, 1, 1, [&](float s, float t, int) { return Vertex::Glow(position, scale, s, t); },
               {.generateNormals = false});
}

void BuildLightStrings(SceneAssets& assets, Random& rng) {
    // Some cable points have no bulb; the count controls the shape of each wire.
    struct LightRing {
        int pointCount;
        float radius, baseHeight;
    };

    constexpr LightRing rings[] = {
        {43, 4.69f, 0.41f},
        {59, 6.23f, 1.08f},
        {72, 8.91f, 1.94f},
    };
    Float3 wire = LinearColor(0x50351c);
    for (int k = 0; k < std::ssize(rings); ++k) {
        auto const& ring = rings[k];
        std::vector<Float3> points;
        for (int i = 0; i < ring.pointCount; ++i) {
            float angle = tau * (i + rng(-0.33f, 0.33f)) / ring.pointCount + k * 0.73f;
            float radius = ring.radius + rng(-0.5f, 0.5f);
            float y = ring.baseHeight + std::sin(angle * 5 + k * 2) * 0.46f + rng(-0.265f, 0.55f);
            Float3 position{radius * std::sin(angle), max(0.086f, y), -radius * std::cos(angle)};
            points.push_back(position);
            if (rng() < 0.62f) {
                AddBulb(assets, position, rng(0.61f, 1.56f));
            }
        }
        AddCable(assets.branches, points, wire);
    }
}

void BuildBackgroundLights(SceneAssets& assets, Random& rng) {
    for (int i = 0; i < 69; ++i) {
        float angle = tau * rng();
        float radius = rng(9, 13);
        Float3 position{radius * std::sin(angle), rng(1.42f, 6.48f), radius * std::cos(angle)};
        AddBulb(assets, position, rng(0.66f, 2.14f));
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
