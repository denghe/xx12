#include "tests.h"
#include "geometry.h"
#include "volume.h"
#include "xx_fixed_clock.h"
#include "xx_math3d.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>

namespace cake::tests {
void CheckMesh(Mesh const& mesh, size_t vertices, size_t faces, double light) {
    double sum = 0;
    for (auto const& v : mesh.vertices)
        sum += double(v.color.x) + v.color.y + v.color.z;
    double mean = sum / (3 * mesh.vertices.size());
    std::printf("%zu vertices, %zu triangles, mean flux %.10f\n", mesh.vertices.size(), mesh.indices.size() / 3,
                mean);
    if (mesh.vertices.size() != vertices || mesh.indices.size() != 3 * faces || !(std::abs(mean - light) < 1e-6))
        throw std::runtime_error("mesh differs from cake3d.html");
    for (auto id : mesh.indices)
        if (id >= vertices) throw std::runtime_error("invalid triangle");
}

void TestMath() {
    using namespace DirectX;
    using namespace xx;

    FixedClock<120> clock;
    Require(clock.Advance(1. / 240) == 0 && clock.Advance(1. / 240) == 1, "fixed clock remainder");
    clock.Reset();
    Require(clock.Advance(5., .25) == 30 && clock.fraction == 0, "fixed clock catch-up limit");

    auto rotation = StoreFloat4(XMQuaternionRotationAxis(XMVectorSet(0, 1, 0, 0), XM_PIDIV2));
    Transform3f transform{{10, 2, -4}, rotation, {1, 1, 1}};
    auto point = transform.ApplyPoint({0, 0, 1});
    Require(std::abs(point.x - 11) < 1e-5f && std::abs(point.y - 2) < 1e-5f && std::abs(point.z + 4) < 1e-5f,
            "DirectXMath transform convention");

    std::array<Float3, 2> points{{{-2, 1, 3}, {4, -5, 6}}};
    auto box = Aabb3f::FromPoints(points);
    float distance{};
    Require(box.Intersects({{0, 0, -10}, {0, 0, 1}}, &distance) && std::abs(distance - 13) < 1e-5f,
            "DirectXMath bounding box ray");
}

void TestSceneAssets(SceneAssets const& assets) {
    if (assets.sugar.vertices.size() != 646 * 60 || assets.needles.vertices.size() != 651604 ||
        assets.glows.vertices.size() != 172 * 4)
        throw std::runtime_error("procedural assets differ from cake3d.html");
    // Compare one vertex on each TubeGeometry ring with the page and check the seam.
    constexpr Vec3d wirePoints[] = {{4.16509533, .53418154, -2.59258437},
                                    {5.92686129, .80155116, 2.53070378},
                                    {3.51456022, 1.89017260, 7.82999039}};
    constexpr size_t rows = 351, stride = 6;
    auto const& branches = assets.branches.vertices;
    Require(branches.size() >= 3 * rows * stride, "missing light cables");
    for (size_t i = 0; i < 3; ++i) {
        auto ring = branches.data() + branches.size() - (3 - i) * rows * stride;
        Require((ToVec3d(ring[67 * stride + 3].position) - wirePoints[i]).Length() < 1e-6, "light cable position");
        for (size_t j = 0; j < stride; ++j)
            Require((ToVec3d(ring[j].position) - ToVec3d(ring[(rows - 1) * stride + j].position)).Length() < 1e-8,
                    "light cable seam");
    }
}

// Reference values from initKernel() in the supplied cake3d.html.
void TestVolume() {
    Volume volume;
    CheckMesh(volume.Initial(), 97972, 195940, .32768869369);
    auto cut = volume.Carve({.83, 1.55, .5}, {.8, 0, .6}).value();
    CheckMesh(cut.remaining, 101352, 202700, .33949142021);
    CheckMesh(cut.piece, 8148, 16292, .31040455255);
    cut = volume.Carve({-.95, .45, 1.18}, {-.8, 0, .6}).value();
    CheckMesh(cut.remaining, 105282, 210560, .34165985653);
    CheckMesh(cut.piece, 9784, 19564, .45239187342);
    // A rejected scoop must not alter the volume used by a later scoop.
    volume.Reset();
    Require(volume.Carve({.83, 1.55, .5}, {.8, 0, .6}).has_value(), "first scoop after reset");
    Require(!volume.Carve({.83, 1.55, .5}, {.8, 0, .6}), "repeat scoop should fail");
    auto retry = volume.Carve({-.95, .45, 1.18}, {-.8, 0, .6}).value();
    Require(retry.remaining.indices == cut.remaining.indices && retry.piece.indices == cut.piece.indices,
            "rejected scoop changed subsequent geometry");
    CheckMesh(retry.remaining, 105282, 210560, .34165985653);
    volume.Reset();
    cut = volume.Carve({-.174, 1.6, -.195}, {.8, 0, .6}).value();
    CheckMesh(cut.remaining, 102298, 204592, .33631790041);
    CheckMesh(cut.piece, 8462, 16920, .31532255597);
}
} // namespace cake::tests

int main() try {
    using namespace cake::tests;
    TestMath();
    cake::SceneAssets assets;
    TestSceneAssets(assets);
    TestVolume();
    TestSimulation(assets);
    return 0;
} catch (std::exception const& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
