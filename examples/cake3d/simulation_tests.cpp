#include "tests.h"
#include "simulation.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ratio>
#include <thread>

namespace cake::tests {
namespace {

void Load(Simulation& sim) {
    sim.Resize(1280, 800);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!sim.TryFinishLoading()) {
        Require(std::chrono::steady_clock::now() < deadline, "timed out waiting for the initial mesh");
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

bool Equal(Vec3d a, Vec3d b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

void CompareState(Simulation const& actual, Simulation const& expected) {
    Require(actual.time == expected.time, "logic update count depends on render rate");
    Require(Equal(actual.tray.position, expected.tray.position) &&
                Equal(actual.tray.velocity, expected.tray.velocity),
            "tray physics depends on render rate");
    auto const& a = actual.pudding;
    auto const& b = expected.pudding;
    Require(a.compression == b.compression && a.shear == b.shear && a.warp == b.warp && a.ripple == b.ripple &&
                a.settle == b.settle && a.pressure == b.pressure,
            "pudding deformation depends on render rate");
    for (size_t i = 0; i < a.offsets.size(); ++i)
        Require(Equal(a.offsets[i], b.offsets[i]) && Equal(a.velocities[i], b.velocities[i]),
                "pudding sway depends on render rate");

    auto const& camera = actual.camera.current;
    auto const& target = expected.camera.current;
    Require(camera.azimuth == target.azimuth && camera.elevation == target.elevation && camera.zoom == target.zoom,
            "camera depends on render rate");
    auto const& pose = actual.spoon.pose;
    auto const& reference = expected.spoon.pose;
    Require(actual.spoon.phase == expected.spoon.phase && Equal(pose.position, reference.position) &&
                pose.yaw == reference.yaw && pose.roll == reference.roll && pose.slant == reference.slant,
            "spoon animation depends on render rate");
}

void TestFixedUpdates(SceneAssets const& assets) {
    static_assert(Simulation::Clock::hz == 120);
    static_assert(Simulation::physicsSubsteps == 2 && Simulation::physicsStep == 1. / 240);
    Simulation expected(assets.spoon), actual(assets.spoon);
    Load(expected);
    Load(actual);
    auto advance = [&](int fps) {
        for (int i = 0; i < fps; ++i)
            actual.Tick(1. / fps);
        for (int i = 0; i < 120; ++i)
            expected.Tick(1. / 120);
        CompareState(actual, expected);
    };

    for (double dt : {0., -1., 1. / 240}) {
        auto partial = actual.Tick(dt);
        Require(!partial.redraw && !partial.refreshReflection && actual.time == 0, "partial frame advanced logic");
    }
    auto first = actual.Tick(1. / 240);
    Require(first.redraw && first.refreshReflection && actual.time == 1. / 120,
            "first frame lost time or reflection");
    expected.Tick(1. / 120);
    CompareState(actual, expected);
    Require(!actual.Tick(1. / 120).refreshReflection, "reflection requested twice");
    expected.Tick(1. / 120);

    for (int fps : {15, 30, 60, 120, 144, 240, 1000, 10000}) {
        for (auto s : {&expected, &actual}) {
            s->Reset();
            s->PointerDown(420, 510, false);
            s->PointerMove(640, 570);
        }
        advance(fps);
        for (auto s : {&expected, &actual}) {
            s->PointerUp(640, 570);
            s->TriggerPrimaryAction();
            s->RotateCamera(2, 1);
            s->SetZoom(1.5);
        }
        advance(fps);
        for (auto s : {&expected, &actual}) {
            s->SetMode(Mode::Scoop);
            s->PointerMove(704, 344);
        }
        advance(fps);
    }

    // A long render frame must retain changes even when its last logic update is idle.
    expected.Reset();
    actual.Reset();
    auto catchUp = actual.Tick(5);
    Require(catchUp.redraw && catchUp.refreshReflection, "catch-up updates lost render invalidation");
    for (int i = 0; i < 600; ++i)
        expected.Tick(1. / 120);
    CompareState(actual, expected);
    auto idle = actual.Tick(1. / 120);
    Require(!idle.redraw && !idle.refreshReflection, "settled simulation did not become idle");
    std::puts("120 Hz logic checks passed (15-10000 render FPS and frame stalls)");
}

// Report timings for the same two rays; only correctness is a pass/fail criterion.
double MedianPickMs(Ray ray, Mesh const& mesh, bool expectHit) {
    std::array<double, 31> samples;
    for (auto& sample : samples) {
        auto start = std::chrono::steady_clock::now();
        auto hit = ray.Intersect(mesh);
        std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
        Require(hit.has_value() == expectHit, "unexpected picking benchmark result");
        sample = elapsed.count();
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

void CheckPicking(Simulation const& sim, Mesh const& mesh, Transform transform = {}) {
    // Copy only triangle data. Without bounds, Intersect visits every triangle in order.
    Mesh reference;
    reference.vertices = mesh.vertices;
    reference.indices = mesh.indices;
    int hits = 0, misses = 0;
    for (int y = 40; y < 800; y += 80) {
        for (int x = 40; x < 1280; x += 80) {
            auto ray = sim.PickingRay(x, y);
            auto expected = ray.Intersect(reference, transform);
            auto actual = ray.Intersect(mesh, transform);
            Require(actual.has_value() == expected.has_value(), "pick bounds changed hit detection");
            if (!actual) {
                ++misses;
                continue;
            }
            ++hits;
            Require(Equal(actual->position, expected->position) && Equal(actual->normal, expected->normal),
                    "pick bounds changed the nearest hit or normal");
        }
    }
    Require(hits && misses, "picking grid did not exercise both hits and misses");
    if (&mesh == sim.pudding.mesh.get() && !sim.bite.mesh) {
        auto hit = sim.PickingRay(704, 344), miss = sim.PickingRay(0, 0);
        std::printf("Picking median ms (all triangles / bounded): hit %.4f / %.4f, miss %.4f / %.4f\n",
                    MedianPickMs(hit, reference, true), MedianPickMs(hit, mesh, true),
                    MedianPickMs(miss, reference, false), MedianPickMs(miss, mesh, false));
    }
}

void AdvanceUntilHeld(Simulation& sim) {
    int liftStep = 0;
    for (int i = 0; i < 3000 && sim.spoon.phase != SpoonPhase::Hold; ++i) {
        auto phase = sim.spoon.phase;
        auto changes = sim.Tick(Simulation::updateInterval);
        if (phase == SpoonPhase::Press) {
            Require(!changes.refreshReflection, "reflection refreshed inside the pudding");
            if (sim.spoon.phaseTime > .68) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } else if (phase == SpoonPhase::Lift) {
            // First steps past 0.57 s, 0.79 s and the 0.88 s transition to Hold.
            ++liftStep;
            bool refresh = liftStep == 69 || liftStep == 95 || liftStep == 106;
            Require(changes.redraw && changes.refreshReflection == refresh, "incorrect lift reflection timing");
        }
    }
    Require(liftStep == 106 && sim.spoon.phase == SpoonPhase::Hold && sim.bite.mesh, "spoon did not lift");
}

void TestInteractions(SceneAssets const& assets) {
    Simulation s(assets.spoon);
    Load(s);
    CheckPicking(s, *s.pudding.mesh);
    CheckPicking(s, assets.spoon, s.spoon.pose.ToTransform());
    auto advanceFrames = [&](int frames) {
        while (frames-- > 0)
            s.Tick(1. / 60);
    };

    s.PointerDown(420, 510, false);
    s.PointerMove(640, 570);
    advanceFrames(10);
    Require(s.tray.position.Length() > .1 && s.pudding.offsets.back().Length() > .01, "tray drag");
    s.PointerUp(640, 570);
    s.Reset();
    s.PointerDown(600, 410, true);
    s.PointerMove(800, 550);
    s.PointerUp(800, 550);
    s.SetZoom(2);
    advanceFrames(40);
    Require(s.camera.current.azimuth < -.75 && s.camera.current.elevation > .7 && s.camera.current.zoom > 1.77,
            "orbit and zoom");
    s.Reset();
    s.SetMode(Mode::Scoop);
    s.PointerMove(704, 344);
    advanceFrames(45);
    Require(s.spoon.aim.has_value() && s.HitsSpoon(704, 344), "aimed spoon should cover the scoop target");
    s.PointerDown(704, 344, false);
    for (int i = 0; i < 70; ++i)
        Require(!s.Tick(1. / 60).refreshReflection, "reflection refreshed while pressing");
    Require(s.spoon.phase == SpoonPhase::Press && !s.bite.mesh && s.pudding.pressure > .20, "release required");
    s.PointerUp(704, 344);
    AdvanceUntilHeld(s);
    CheckPicking(s, *s.pudding.mesh);
    CheckPicking(s, *s.bite.mesh, s.bite.transform);
    std::puts("Picking checks passed (initial pudding, spoon, cut pudding and lifted bite)");
    auto first = s.pudding.mesh;
    auto before = s.spoon.pose.position;
    Require(s.HitsSpoon(1010, 280), "spoon picking");
    s.PointerDown(1010, 280, false);
    s.PointerMove(960, 190);
    advanceFrames(30);
    s.PointerUp(960, 190);
    Require((s.spoon.pose.position - before).Length() > .2, "carry");
    Require(s.Tick(Simulation::updateInterval).refreshReflection, "carry release lost reflection");
    s.PointerDown(510, 395, false);
    s.PointerUp(510, 395);
    Require(s.spoon.phase == SpoonPhase::Return, "queued scoop");
    AdvanceUntilHeld(s);
    Require(s.pudding.mesh != first, "second scoop");
    s.Tick(5);
    auto held = s.Tick(Simulation::updateInterval);
    Require(!held.redraw && !held.refreshReflection, "settled spoon kept redrawing after a queued scoop");
    s.DismissBite();
    advanceFrames(30);
    Require(s.spoon.phase == SpoonPhase::Aim && !s.bite.mesh, "dismiss");
    s.Reset();
    s.SetMode(Mode::Scoop);
    s.TriggerPrimaryAction();
    s.Reset();
    Require(s.spoon.phase == SpoonPhase::Idle && !s.bite.mesh && s.pudding.mesh->vertices.size() == 97972,
            "reset during cut");
    s.PointerDown(1020, 470, false);
    Require(s.mode == Mode::Scoop && s.IsDragging(), "pick up resting spoon");
    s.PointerMove(704, 344);
    advanceFrames(12);
    s.PointerUp(704, 344);
    AdvanceUntilHeld(s);
    Require(s.pudding.mesh->indices == first->indices, "stale cut after reset");
    s.Reset();
    s.SetMode(Mode::Scoop);
    s.PointerDown(600, 215, false);
    s.PointerUp(600, 215);
    AdvanceUntilHeld(s);
    Require(s.garnish.onBite, "garnish follow");
    s.DismissBite();
    advanceFrames(30);
    Require(!s.garnish.visible, "garnish gone");
    s.Reset();
    Require(s.garnish.visible && !s.garnish.onBite, "restore garnish");
    std::puts("Interaction and reflection checks passed");
}

} // namespace

void TestSimulation(SceneAssets const& assets) {
    TestFixedUpdates(assets);
    TestInteractions(assets);
}

} // namespace cake::tests
