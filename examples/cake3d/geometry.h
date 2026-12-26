#pragma once
#include <DirectXCollision.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

namespace cake {
constexpr double pi = std::numbers::pi, tau = 2 * pi, height = 1.6;
constexpr double sq(double t) {
    return t * t;
}
constexpr double clamp(double t, double lo = 0, double hi = 1) {
    return std::clamp(t, lo, hi);
}
constexpr double smooth(double t) {
    t = clamp(t);
    return t * t * (3 - 2 * t);
}
constexpr double smooth(double a, double b, double x) {
    return smooth((x - a) / (b - a));
}

struct Vec {
    double x{}, y{}, z{};
    Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec operator-() const { return {-x, -y, -z}; }
    Vec operator*(double k) const { return {x * k, y * k, z * k}; }
    Vec& operator+=(Vec b) { return *this = *this + b; }
    double dot(Vec b) const { return x * b.x + y * b.y + z * b.z; }
    Vec cross(Vec b) const { return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x}; }
    double length() const { return std::sqrt(dot(*this)); }
    Vec unit() const {
        double l = length();
        return l > 0 ? *this * (1 / l) : Vec{};
    }
    Vec limit(double k) const { return dot(*this) > k * k ? unit() * k : *this; }
};
constexpr Vec up{0, 1, 0}, garnishOrigin{-.174, height + .003, -.195};
template <class T> T mix(T a, T b, double k) {
    return a + (b - a) * k;
}

// A local orthonormal basis. Three.js uses XYZ for the fruit and YXZ for the spoon.
struct Rotation {
    Vec x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    Vec apply(Vec p) const { return x * p.x + y * p.y + z * p.z; }
    Vec inverse(Vec p) const { return {x.dot(p), y.dot(p), z.dot(p)}; }
    Rotation operator*(Rotation b) const { return {apply(b.x), apply(b.y), apply(b.z)}; }
    static Rotation X(double a) { return {{1, 0, 0}, {0, cos(a), sin(a)}, {0, -sin(a), cos(a)}}; }
    static Rotation Y(double a) { return {{cos(a), 0, -sin(a)}, up, {sin(a), 0, cos(a)}}; }
    static Rotation Z(double a) { return {{cos(a), sin(a), 0}, {-sin(a), cos(a), 0}, {0, 0, 1}}; }
    static Rotation fromUp(Vec d) {
        if (d.y < -.99999999) return X(pi);
        double k = 1 / (1 + d.y);
        return {{1 - d.x * d.x * k, -d.x, -d.x * d.z * k}, d, {-d.x * d.z * k, -d.z, 1 - d.z * d.z * k}};
    }
};
struct Transform {
    Vec p{};
    Rotation r{};
    Vec apply(Vec v) const { return p + r.apply(v); }
    Transform operator*(Transform b) const { return {apply(b.p), r * b.r}; }
};

struct Float3 {
    float x{}, y{}, z{};
    Float3() = default;
    Float3(Vec v) : x(float(v.x)), y(float(v.y)), z(float(v.z)) {}
    operator Vec() const { return {x, y, z}; }
};
struct Vertex {
    Float3 p, n;
    float u{}, v{}; // UV, or caramel distance and cut depth
    Float3 color;   // vertex color or three diffusion bands
    Vertex(Vec p = {}, Vec n = {}, double u = 0, double v = 0, Vec c = {})
        : p(p), n(n), u(float(u)), v(float(v)), color(c) {}
};
static_assert(sizeof(Vertex) == 44);
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Vec pivot() const;

    // The boxes follow index order so the exact triangle traversal keeps its
    // original tie-breaking behavior after the broad phase is added.
    void buildPickBounds();

  private:
    friend struct Ray;
    static constexpr size_t pickBatchIndices = 256 * 3;
    std::vector<DirectX::BoundingBox> pickBounds;
};
struct Hit {
    Vec p, n;
};
struct Ray {
    Vec origin, dir;
    std::optional<Hit> intersect(Mesh const& mesh, Transform local = {}) const;
};
struct Set {
    Mesh plate, pool, spoon, leaves, berries, calyx, sugar, gold, desk, linen, sky, needles, branches, holly, bulbs,
        glows;
    std::vector<uint8_t> noise;
    Set();
};
} // namespace cake
