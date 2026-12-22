#include "simulation.h"
#include <thread>
#include <cstdio>
#include <stdexcept>

namespace {
void require(bool ok, char const* what) {
    if (!ok) throw std::runtime_error(what);
}

void interactions(cake::Set const& set) {
    using namespace cake;
    Simulation s(set.spoon);
    s.resize(1280, 800);
    while (!s.load())
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto tick = [&](int frames) {
        while (frames-- > 0)
            s.tick(1. / 60);
    };
    auto untilHeld = [&] {
        for (int i = 0; i < 1500 && s.phase != Phase::Hold; ++i) {
            tick(1);
            if (s.phase == Phase::Press) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        require(s.phase == Phase::Hold && s.bite, "spoon did not lift");
    };
    s.down(420, 510, false);
    s.move(640, 570);
    tick(10);
    require(s.tray.length() > .1 && s.pos[8].length() > .01, "tray drag");
    s.release(640, 570);
    s.reset();
    s.down(600, 410, true);
    s.move(800, 550);
    s.release(800, 550);
    s.magnify(2);
    tick(40);
    require(s.camera.az < -.75 && s.camera.el > .7 && s.camera.zoom > 1.77, "orbit and zoom");
    s.reset();
    s.setMode(Mode::Scoop);
    s.down(704, 344, false);
    tick(70);
    require(s.phase == Phase::Press && !s.bite && s.pressure > .20, "release required");
    s.release(704, 344);
    untilHeld();
    auto first = s.gel;
    auto before = s.spoon.p;
    require(s.onSpoon(1010, 280), "spoon picking");
    s.down(1010, 280, false);
    s.move(960, 190);
    tick(30);
    s.release(960, 190);
    require((s.spoon.p - before).length() > .2, "carry");
    s.down(510, 395, false);
    s.release(510, 395);
    require(s.phase == Phase::Return, "queued scoop");
    untilHeld();
    require(s.gel != first, "second scoop");
    s.dismiss();
    tick(30);
    require(s.phase == Phase::Aim && !s.bite, "dismiss");
    s.reset();
    s.setMode(Mode::Scoop);
    s.space();
    s.reset();
    require(s.phase == Phase::Idle && !s.bite && s.gel->vertices.size() == 97972, "reset during cut");
    s.down(1020, 470, false);
    require(s.mode == Mode::Scoop && s.dragging(), "pick up resting spoon");
    s.move(704, 344);
    tick(12);
    s.release(704, 344);
    untilHeld();
    require(s.gel->indices == first->indices, "stale cut after reset");
    s.reset();
    s.setMode(Mode::Scoop);
    s.down(600, 215, false);
    s.release(600, 215);
    untilHeld();
    require(s.fruitOnBite, "garnish follow");
    s.dismiss();
    tick(30);
    require(!s.fruitVisible, "garnish gone");
    s.reset();
    require(s.fruitVisible && !s.fruitOnBite, "restore garnish");
    std::puts("Interaction checks passed");
}

void check(cake::Mesh const& mesh, size_t vertices, size_t faces, double light) {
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
} // namespace

// Reference values from initKernel() in the supplied cake3d.html.
int main() try {
    cake::Set set;
    if (set.sugar.vertices.size() != 646 * 60 || set.needles.vertices.size() != 651604 ||
        set.glows.vertices.size() != 172 * 4)
        throw std::runtime_error("procedural set differs from cake3d.html");
    // Compare one vertex on each TubeGeometry ring with the page and check the seam.
    constexpr cake::Vec wirePoints[] = {{4.16509533, .53418154, -2.59258437},
                                        {5.92686129, .80155116, 2.53070378},
                                        {3.51456022, 1.89017260, 7.82999039}};
    constexpr size_t rows = 351, stride = 6;
    auto const& branches = set.branches.vertices;
    require(branches.size() >= 3 * rows * stride, "missing light cables");
    for (size_t i = 0; i < 3; ++i) {
        auto ring = branches.data() + branches.size() - (3 - i) * rows * stride;
        require((cake::Vec(ring[67 * stride + 3].p) - wirePoints[i]).length() < 1e-6, "light cable position");
        for (size_t j = 0; j < stride; ++j)
            require((cake::Vec(ring[j].p) - ring[(rows - 1) * stride + j].p).length() < 1e-8, "light cable seam");
    }
    cake::Volume model;
    check(model.initial(), 97972, 195940, .32768869369);
    auto cut = model.carve({.83, 1.55, .5}, {.8, 0, .6}).value();
    check(cut.remaining, 101352, 202700, .33949142021);
    check(cut.piece, 8148, 16292, .31040455255);
    cut = model.carve({-.95, .45, 1.18}, {-.8, 0, .6}).value();
    check(cut.remaining, 105282, 210560, .34165985653);
    check(cut.piece, 9784, 19564, .45239187342);
    model.reset();
    cut = model.carve({-.174, 1.6, -.195}, {.8, 0, .6}).value();
    check(cut.remaining, 102298, 204592, .33631790041);
    check(cut.piece, 8462, 16920, .31532255597);
    interactions(set);
    return 0;
} catch (std::exception const& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
