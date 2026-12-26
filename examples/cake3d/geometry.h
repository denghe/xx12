#pragma once

#include "xx_math3d.h"
#include <DirectXCollision.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

namespace cake {

constexpr float pi = std::numbers::pi_v<float>, tau = 2 * pi;
constexpr float puddingHeight = 1.6f;

constexpr float Square(float t) {
    return t * t;
}

constexpr float Clamp(float t, float lo = 0, float hi = 1) {
    return std::clamp(t, lo, hi);
}

constexpr float SmoothStep(float t) {
    t = Clamp(t);
    return t * t * (3 - 2 * t);
}

constexpr float SmoothStep(float a, float b, float x) {
    return SmoothStep((x - a) / (b - a));
}

using xx::Float3;

inline Float3 operator+(Float3 a, Float3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Float3 operator-(Float3 a, Float3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Float3 operator-(Float3 v) {
    return {-v.x, -v.y, -v.z};
}
inline Float3 operator*(Float3 v, float k) {
    return {v.x * k, v.y * k, v.z * k};
}
inline Float3& operator+=(Float3& a, Float3 b) {
    return a = a + b;
}

inline Float3 LimitLength(Float3 v, float limit) {
    return xx::LengthSquared3(v) > limit * limit ? xx::Normalize3(v) * limit : v;
}

constexpr Float3 worldUp{0, 1, 0};
constexpr Float3 garnishRestPosition{-0.174f, puddingHeight + 0.003f, -0.195f};

template<class T>
T Lerp(T a, T b, float k) {
    return a + (b - a) * k;
}

// Local orthonormal basis. Compose rotations in XYZ order for fruit and YXZ for the spoon.
struct Rotation {
    Float3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};

    Float3 Apply(Float3 p) const { return x * p.x + y * p.y + z * p.z; }
    Float3 Inverse(Float3 p) const { return {xx::Dot3(x, p), xx::Dot3(y, p), xx::Dot3(z, p)}; }
    Rotation operator*(Rotation b) const { return {Apply(b.x), Apply(b.y), Apply(b.z)}; }

    static Rotation X(float a) {
        return {{1, 0, 0}, {0, std::cos(a), std::sin(a)}, {0, -std::sin(a), std::cos(a)}};
    }
    static Rotation Y(float a) { return {{std::cos(a), 0, -std::sin(a)}, worldUp, {std::sin(a), 0, std::cos(a)}}; }
    static Rotation Z(float a) {
        return {{std::cos(a), std::sin(a), 0}, {-std::sin(a), std::cos(a), 0}, {0, 0, 1}};
    }

    static Rotation FromUp(Float3 d) {
        if (d.y <= -1) {
            return X(pi);
        }
        float k = 1 / (1 + d.y);
        return {{1 - d.x * d.x * k, -d.x, -d.x * d.z * k}, d, {-d.x * d.z * k, -d.z, 1 - d.z * d.z * k}};
    }
};

struct Transform {
    Float3 position{};
    Rotation rotation{};

    Float3 Apply(Float3 v) const { return position + rotation.Apply(v); }
    Transform operator*(Transform b) const { return {Apply(b.position), rotation * b.rotation}; }
};

struct Vertex {
    Float3 position, normal;
    float u{}, v{};
    Float3 color;

    Vertex(Float3 position = {}, Float3 normal = {}, float u = 0, float v = 0, Float3 color = {})
        : position(position), normal(normal), u(u), v(v), color(color) {}

    // These materials reuse the same input layout with different attribute meanings.
    static Vertex Pudding(Float3 position, Float3 normal, float caramelDistance, float cutDepth, Float3 flux) {
        return {position, normal, caramelDistance, cutDepth, flux};
    }

    static Vertex Crystal(Float3 position, Float3 normal, Float3 unscaledPosition) {
        return {position, normal, 0, 0, unscaledPosition};
    }

    static Vertex Linen(Float3 position, float u, float v, Float3 fabricPosition) {
        return {position, {}, u, v, fabricPosition};
    }

    static Vertex Glow(Float3 center, float radius, float u, float v) { return {center, {radius, 0, 0}, u, v}; }
};

static_assert(sizeof(Vertex) == 44);
static_assert(offsetof(Vertex, position) == 0 && offsetof(Vertex, normal) == 12 && offsetof(Vertex, u) == 24
              && offsetof(Vertex, color) == 32);

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    Float3 Pivot() const;

    // The boxes follow index order so the exact triangle traversal keeps its
    // original tie-breaking behavior after the broad phase is added.
    void BuildPickBounds();

private:
    friend struct Ray;
    static constexpr size_t pickBatchIndices = 256 * 3;
    std::vector<DirectX::BoundingBox> pickBounds;
};

struct Hit {
    Float3 position{}, normal{};
};

struct Ray {
    Float3 origin{}, direction{};
    // The returned hit is expressed in mesh-local coordinates.
    std::optional<Hit> Intersect(Mesh const& mesh, Transform meshToTray = {}) const;
};

struct SceneAssets {
    Mesh plate, caramel, spoon;
    Mesh leaves, berries, calyx, sugar, gold;
    Mesh desk, linen, sky, needles, branches, holly, bulbs, glows;
    std::vector<uint8_t> noise;

    SceneAssets();
};

} // namespace cake
