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

constexpr double pi = std::numbers::pi, tau = 2 * pi;
constexpr double puddingHeight = 1.6;

constexpr double Square(double t) {
    return t * t;
}

constexpr double Clamp(double t, double lo = 0, double hi = 1) {
    return std::clamp(t, lo, hi);
}

constexpr double SmoothStep(double t) {
    t = Clamp(t);
    return t * t * (3 - 2 * t);
}

constexpr double SmoothStep(double a, double b, double x) {
    return SmoothStep((x - a) / (b - a));
}

struct Vec3d {
    double x{}, y{}, z{};

    Vec3d operator+(Vec3d b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec3d operator-(Vec3d b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec3d operator-() const { return {-x, -y, -z}; }
    Vec3d operator*(double k) const { return {x * k, y * k, z * k}; }
    Vec3d& operator+=(Vec3d b) { return *this = *this + b; }

    double Dot(Vec3d b) const { return x * b.x + y * b.y + z * b.z; }
    Vec3d Cross(Vec3d b) const { return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x}; }
    double Length() const { return std::sqrt(Dot(*this)); }

    Vec3d Unit() const {
        double length = Length();
        return length > 0 ? *this * (1 / length) : Vec3d{};
    }

    Vec3d Limit(double k) const { return Dot(*this) > k * k ? Unit() * k : *this; }
};

constexpr Vec3d worldUp{0, 1, 0};
constexpr Vec3d garnishRestPosition{-0.174, puddingHeight + 0.003, -0.195};

template<class T>
T Lerp(T a, T b, double k) {
    return a + (b - a) * k;
}

// Local orthonormal basis. Compose rotations in XYZ order for fruit and YXZ for the spoon.
struct Rotation {
    Vec3d x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};

    Vec3d Apply(Vec3d p) const { return x * p.x + y * p.y + z * p.z; }
    Vec3d Inverse(Vec3d p) const { return {x.Dot(p), y.Dot(p), z.Dot(p)}; }
    Rotation operator*(Rotation b) const { return {Apply(b.x), Apply(b.y), Apply(b.z)}; }

    static Rotation X(double a) { return {{1, 0, 0}, {0, cos(a), sin(a)}, {0, -sin(a), cos(a)}}; }
    static Rotation Y(double a) { return {{cos(a), 0, -sin(a)}, worldUp, {sin(a), 0, cos(a)}}; }
    static Rotation Z(double a) { return {{cos(a), sin(a), 0}, {-sin(a), cos(a), 0}, {0, 0, 1}}; }

    static Rotation FromUp(Vec3d d) {
        if (d.y < -0.99999999) {
            return X(pi);
        }
        double k = 1 / (1 + d.y);
        return {{1 - d.x * d.x * k, -d.x, -d.x * d.z * k}, d, {-d.x * d.z * k, -d.z, 1 - d.z * d.z * k}};
    }
};

struct Transform {
    Vec3d position{};
    Rotation rotation{};

    Vec3d Apply(Vec3d v) const { return position + rotation.Apply(v); }
    Transform operator*(Transform b) const { return {Apply(b.position), rotation * b.rotation}; }
};

// Convert explicitly between double-precision calculations and float mesh storage.
inline xx::Float3 ToFloat3(Vec3d v) {
    return {float(v.x), float(v.y), float(v.z)};
}

inline Vec3d ToVec3d(xx::Float3 v) {
    return {v.x, v.y, v.z};
}

struct Vertex {
    xx::Float3 position, normal;
    float u{}, v{};
    xx::Float3 color;

    Vertex(Vec3d position = {}, Vec3d normal = {}, double u = 0, double v = 0, Vec3d color = {})
        : position(ToFloat3(position)), normal(ToFloat3(normal)), u(float(u)), v(float(v)), color(ToFloat3(color)) {
    }

    // These materials reuse the same input layout with different attribute meanings.
    static Vertex Pudding(Vec3d position, Vec3d normal, double caramelDistance, double cutDepth, Vec3d flux) {
        return {position, normal, caramelDistance, cutDepth, flux};
    }

    static Vertex Crystal(Vec3d position, Vec3d normal, Vec3d unscaledPosition) {
        return {position, normal, 0, 0, unscaledPosition};
    }

    static Vertex Linen(Vec3d position, double u, double v, Vec3d fabricPosition) {
        return {position, {}, u, v, fabricPosition};
    }

    static Vertex Glow(Vec3d center, double radius, double u, double v) { return {center, {radius, 0, 0}, u, v}; }
};

static_assert(sizeof(Vertex) == 44);
static_assert(offsetof(Vertex, position) == 0 && offsetof(Vertex, normal) == 12 && offsetof(Vertex, u) == 24
              && offsetof(Vertex, color) == 32);

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    Vec3d Pivot() const;

    // The boxes follow index order so the exact triangle traversal keeps its
    // original tie-breaking behavior after the broad phase is added.
    void BuildPickBounds();

private:
    friend struct Ray;
    static constexpr size_t pickBatchIndices = 256 * 3;
    std::vector<DirectX::BoundingBox> pickBounds;
};

struct Hit {
    Vec3d position, normal;
};

struct Ray {
    Vec3d origin, direction;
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
