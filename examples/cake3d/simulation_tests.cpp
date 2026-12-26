#include "tests.h"
#include "hud_model.h"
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

bool Equal(Float3 a, Float3 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

void CompareState(Simulation const& actual, Simulation const& expected) {
    Require(actual.ticks == expected.ticks, "logic update count depends on render rate");
    Require(Equal(actual.tray.position, expected.tray.position)
                && Equal(actual.tray.velocity, expected.tray.velocity),
            "tray physics depends on render rate");
    auto const& actualPudding = actual.pudding;
    auto const& expectedPudding = expected.pudding;
    Require(actualPudding.compression == expectedPudding.compression && actualPudding.shear == expectedPudding.shear
                && actualPudding.warp == expectedPudding.warp && actualPudding.ripple == expectedPudding.ripple
                && actualPudding.settle == expectedPudding.settle
                && actualPudding.pressure == expectedPudding.pressure,
            "pudding deformation depends on render rate");
    for (size_t i = 0; i < actualPudding.offsets.size(); ++i) {
        Require(Equal(actualPudding.offsets[i], expectedPudding.offsets[i])
                    && Equal(actualPudding.velocities[i], expectedPudding.velocities[i]),
                "pudding sway depends on render rate");
    }

    auto const& camera = actual.camera.current;
    auto const& target = expected.camera.current;
    Require(camera.azimuth == target.azimuth && camera.elevation == target.elevation && camera.zoom == target.zoom,
            "camera depends on render rate");
    auto const& pose = actual.spoon.pose;
    auto const& reference = expected.spoon.pose;
    Require(actual.spoon.phase == expected.spoon.phase && Equal(pose.position, reference.position)
                && pose.yaw == reference.yaw && pose.roll == reference.roll && pose.slant == reference.slant,
            "spoon animation depends on render rate");
}

void TestFixedUpdates(SceneAssets const& assets) {
    static_assert(Simulation::Clock::hz == 120);
    static_assert(Simulation::physicsSubsteps == 2 && Simulation::physicsStep == 1.0f / 240);
    Simulation expected(assets.spoon), actual(assets.spoon);
    Load(expected);
    Load(actual);
    auto advance = [&](int fps) {
        for (int i = 0; i < fps; ++i) {
            actual.Tick(1.0f / fps);
        }
        for (int i = 0; i < 120; ++i) {
            expected.Tick(1.0f / 120);
        }
        CompareState(actual, expected);
    };

    for (float dt : {0.0f, -1.0f, 1.0f / 240}) {
        auto partial = actual.Tick(dt);
        Require(!partial.redraw && !partial.refreshReflection && actual.ticks == 0, "partial frame advanced logic");
    }
    auto first = actual.Tick(1.0f / 240);
    Require(first.redraw && first.refreshReflection && actual.ticks == 1, "first frame lost time or reflection");
    expected.Tick(1.0f / 120);
    CompareState(actual, expected);
    Require(!actual.Tick(1.0f / 120).refreshReflection, "reflection requested twice");
    expected.Tick(1.0f / 120);

    for (int fps : {15, 30, 60, 120, 144, 240, 1000, 10000}) {
        for (auto sim : {&expected, &actual}) {
            sim->Reset();
            sim->PointerDown(420, 510);
            sim->PointerMove(640, 570);
        }
        advance(fps);
        for (auto sim : {&expected, &actual}) {
            sim->PointerUp(640, 570);
            sim->TriggerPrimaryAction();
            sim->RotateCamera(2, 1);
            sim->SetZoom(1.5f);
        }
        advance(fps);
        for (auto sim : {&expected, &actual}) {
            sim->SetMode(Mode::Scoop);
            sim->PointerMove(704, 344);
        }
        advance(fps);
    }

    // A long render frame must retain changes even when its last logic update is idle.
    expected.Reset();
    actual.Reset();
    auto catchUp = actual.Tick(5);
    Require(catchUp.redraw && catchUp.refreshReflection, "catch-up updates lost render invalidation");
    for (int i = 0; i < 600; ++i) {
        expected.Tick(1.0f / 120);
    }
    CompareState(actual, expected);
    auto idle = actual.Tick(1.0f / 120);
    Require(!idle.redraw && !idle.refreshReflection, "settled simulation did not become idle");
    std::puts("120 Hz logic checks passed (15-10000 render FPS and frame stalls)");
}

// Report timings for the same two rays; only correctness is a pass/fail criterion.
float MedianPickMs(Ray ray, Mesh const& mesh, bool expectHit) {
    std::array<float, 31> samples;
    for (auto& sample : samples) {
        auto start = std::chrono::steady_clock::now();
        auto hit = ray.Intersect(mesh);
        std::chrono::duration<float, std::milli> elapsed = std::chrono::steady_clock::now() - start;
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
    Require(hits > 0 && misses > 0, "picking grid did not exercise both hits and misses");
    if (&mesh == sim.pudding.mesh.get() && !sim.bite.mesh) {
        auto hit = sim.PickingRay(704, 344);
        auto miss = sim.PickingRay(0, 0);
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
            if (sim.spoon.phaseTime > 0.68f) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        } else if (phase == SpoonPhase::Lift) {
            // First steps past 0.57 s, 0.79 s and the 0.88 s transition to Hold.
            ++liftStep;
            bool refresh = liftStep == 69 || liftStep == 95 || liftStep == 106;
            Require(changes.redraw && changes.refreshReflection == refresh, "incorrect lift reflection timing");
        }
    }
    Require(liftStep == 106 && sim.spoon.phase == SpoonPhase::Hold && sim.bite.mesh, "spoon did not lift");
}

void AdvanceFrames(Simulation& sim, int frames) {
    while (frames-- > 0) {
        sim.Tick(1.0f / 60);
    }
}

void TestPicking(Simulation const& sim, SceneAssets const& assets) {
    CheckPicking(sim, *sim.pudding.mesh);
    CheckPicking(sim, assets.spoon, sim.spoon.pose.ToTransform());
}

void TestHudMetrics() {
    auto regular = MeasureHud(1280, 800);
    auto compact = MeasureHud(720, 800);
    auto low = MeasureHud(1280, 550);
    auto tiny = MeasureHud(350, 550);
    Require(regular.showHint && regular.buttonHeight == 46 && regular.labelSize == 15, "regular HUD");
    Require(compact.showHint && compact.buttonHeight == 42 && compact.labelSize == 14, "compact HUD");
    Require(!low.showHint && low.buttonHeight == 34 && low.dockBottom == 8, "short HUD");
    Require(!tiny.showHint && tiny.titleSize == 21 && tiny.labelGap == 4, "narrow and short HUD");
}

void TestSceneInvalidation(Simulation& sim) {
    constexpr float dt = Simulation::updateInterval;
    sim.Tick(5);
    Require(!sim.Tick(dt).redraw, "settled pudding still animating");
    sim.Resize(1280, 800);
    Require(!sim.Tick(dt / 2).redraw, "resize consumed before a full step");
    auto resized = sim.Tick(dt / 2);
    Require(resized.redraw && !resized.refreshReflection, "resize did not redraw exactly the scene");
    Require(!sim.Tick(dt).redraw, "resize kept the scene awake");

    sim.PointerMove(1020, 470);
    Require(!sim.Tick(dt).redraw && sim.hoverTarget == HoverTarget::Spoon, "hovering over the resting spoon");
    sim.PointerLeave();
    Require(sim.hoverTarget == HoverTarget::None, "hover persisted after pointer left");

    sim.PointerDown(420, 510);
    sim.CancelInput();
    Require(!sim.IsDragging() && !sim.pudding.IsShaking() && !sim.Tick(dt).redraw,
            "cancelling a stationary press woke the tray");

    sim.TriggerPrimaryAction();
    Require(sim.Tick(dt).redraw && sim.pudding.IsShaking(), "tray impulse did not wake the scene");
    Require(sim.Tick(3).refreshReflection && !sim.pudding.IsShaking(), "shake ended without reflection");
    Require(!sim.Tick(dt).redraw, "tray kept redrawing after shake ended");

    sim.SetMode(Mode::Orbit);
    Require(sim.Tick(dt).refreshReflection, "mode change lost its reflection request");
    Require(!sim.Tick(dt).redraw, "mode change kept the scene awake");
    sim.RotateCamera(1, 0);
    for (int i = 0; i < 120; ++i) {
        float previous = sim.camera.current.azimuth;
        auto changes = sim.Tick(dt);
        bool moved = previous != sim.camera.current.azimuth;
        Require(changes.redraw == moved && !changes.refreshReflection, "camera redraw out of sync with motion");
    }
    Require(std::abs(sim.camera.current.azimuth - sim.camera.target.azimuth) <= 1e-5f, "camera stopped early");
    Require(!sim.Tick(dt).redraw, "settled camera still drawing");
    sim.Reset();
}

void TestTrayDrag(Simulation& sim) {
    sim.PointerDown(420, 510);
    sim.PointerMove(640, 570);
    AdvanceFrames(sim, 10);
    Require(xx::Length3(sim.tray.position) > 0.1f && xx::Length3(sim.pudding.offsets.back()) > 0.01f, "tray drag");
    sim.PointerUp(640, 570);
}

void TestCancelSpoonDrag(Simulation& sim) {
    sim.Reset();
    sim.PointerDown(1020, 470);
    sim.PointerMove(704, 344);
    AdvanceFrames(sim, 12);
    Require(sim.IsDraggingSpoon() && sim.hoverTarget == HoverTarget::Pudding, "drag spoon onto pudding");
    sim.CancelInput();
    Require(!sim.IsDragging() && sim.hoverTarget == HoverTarget::None && !sim.spoon.aim
                && sim.spoon.phase == SpoonPhase::Aim,
            "cancelling a spoon drag started a cut or left an aim target");
}

void TestOrbitAndZoom(Simulation& sim) {
    sim.Reset();
    sim.PointerDown(600, 410, PointerAction::Orbit);
    sim.PointerMove(800, 550);
    sim.PointerUp(800, 550);
    sim.SetZoom(2);
    AdvanceFrames(sim, 40);
    Require(sim.camera.current.azimuth < -0.75f && sim.camera.current.elevation > 0.7f
                && sim.camera.current.zoom > 1.77f,
            "orbit and zoom");
}

void TestPressAndRelease(Simulation& sim) {
    sim.Reset();
    sim.SetMode(Mode::Scoop);
    sim.PointerMove(704, 344);
    AdvanceFrames(sim, 45);
    Require(sim.hoverTarget == HoverTarget::Pudding, "missing pudding hover while aiming");
    Require(sim.spoon.aim.has_value() && sim.HitsSpoon(704, 344), "aimed spoon should cover the scoop target");
    sim.PointerDown(704, 344);
    Require(HintText(sim) == L"松开银勺，挖起这一块", "held scoop hint");
    for (int i = 0; i < 70; ++i) {
        Require(!sim.Tick(1.0f / 60).refreshReflection, "reflection refreshed while pressing");
    }
    Require(sim.spoon.phase == SpoonPhase::Press && !sim.bite.mesh && sim.pudding.pressure > 0.20f,
            "release required");
    sim.PointerUp(704, 344);
    Require(HintText(sim) == L"银勺正在切入…", "release did not immediately change the hint");
    AdvanceUntilHeld(sim);
    Require(HintText(sim) == L"拖动银勺看切面，轻点布丁再挖一勺", "lifted bite hint");
    CheckPicking(sim, *sim.pudding.mesh);
    CheckPicking(sim, *sim.bite.mesh, sim.bite.transform);
    std::puts("Picking checks passed (initial pudding, spoon, cut pudding and lifted bite)");
}

void TestCarryAndRepeatScoop(Simulation& sim, Mesh const& firstCut) {
    sim.Tick(5);
    Require(!sim.Tick(Simulation::updateInterval).redraw, "lift never settled");
    Require(Equal(sim.bite.jiggle, {}) && sim.bite.stretch == 0, "lift left a residual deformation");
    auto initialPosition = sim.spoon.pose.position;
    Require(sim.HitsSpoon(1010, 280), "spoon picking");
    sim.PointerDown(1010, 280);
    sim.PointerMove(960, 190);
    AdvanceFrames(sim, 30);
    sim.PointerUp(960, 190);
    Require(xx::Length3(sim.spoon.pose.position - initialPosition) > 0.2f, "carry");
    Require(sim.Tick(Simulation::updateInterval).refreshReflection, "carry release lost reflection");
    sim.Tick(2);
    Require(!sim.Tick(Simulation::updateInterval).redraw, "carried bite never settled");
    Require(Equal(sim.bite.jiggle, {}) && sim.bite.stretch == 0, "carry left a residual deformation");
    sim.PointerDown(510, 395);
    sim.PointerUp(510, 395);
    Require(sim.spoon.phase == SpoonPhase::Return, "queued scoop");
    Require(sim.HasQueuedScoop() && HintText(sim) == L"正在送出这一勺…", "queued scoop hint");
    AdvanceUntilHeld(sim);
    Require(!sim.HasQueuedScoop(), "completed scoop remained queued");
    Require(sim.pudding.mesh.get() != &firstCut, "second scoop");
    sim.Tick(5);
    auto held = sim.Tick(Simulation::updateInterval);
    Require(!held.redraw && !held.refreshReflection, "settled spoon kept redrawing after a queued scoop");
    sim.DismissBite();
    AdvanceFrames(sim, 30);
    Require(sim.spoon.phase == SpoonPhase::Aim && !sim.bite.mesh, "dismiss");
}

void TestResetDuringCut(Simulation& sim, Mesh const& firstCut) {
    sim.Reset();
    sim.SetMode(Mode::Scoop);
    sim.TriggerPrimaryAction();
    sim.Reset();
    Require(sim.spoon.phase == SpoonPhase::Idle && !sim.bite.mesh && sim.pudding.mesh->vertices.size() == 97972,
            "reset during cut");
    sim.PointerDown(1020, 470);
    Require(sim.mode == Mode::Scoop && sim.IsDragging(), "pick up resting spoon");
    Require(HintText(sim) == L"把银勺拖到布丁上，松开挖取", "drag spoon hint");
    sim.PointerMove(704, 344);
    AdvanceFrames(sim, 12);
    sim.PointerUp(704, 344);
    AdvanceUntilHeld(sim);
    Require(sim.pudding.mesh->indices == firstCut.indices, "stale cut after reset");
}

void TestGarnishTransfer(Simulation& sim) {
    sim.Reset();
    sim.SetMode(Mode::Scoop);
    sim.PointerDown(600, 215);
    sim.PointerUp(600, 215);
    AdvanceUntilHeld(sim);
    Require(sim.garnish.onBite, "garnish follow");
    sim.DismissBite();
    AdvanceFrames(sim, 30);
    Require(!sim.garnish.visible, "garnish gone");
    sim.Reset();
    Require(sim.garnish.visible && !sim.garnish.onBite, "restore garnish");
}

void TestInteractions(SceneAssets const& assets) {
    Simulation sim(assets.spoon);
    Load(sim);
    TestPicking(sim, assets);
    TestSceneInvalidation(sim);
    TestTrayDrag(sim);
    TestCancelSpoonDrag(sim);
    TestOrbitAndZoom(sim);
    TestPressAndRelease(sim);

    // Retain the first cut to compare the second scoop and a repeat after reset.
    auto firstCut = sim.pudding.mesh;
    TestCarryAndRepeatScoop(sim, *firstCut);
    TestResetDuringCut(sim, *firstCut);
    TestGarnishTransfer(sim);
    std::puts("Interaction and reflection checks passed");
}

} // namespace

void TestSimulation(SceneAssets const& assets) {
    TestHudMetrics();
    TestFixedUpdates(assets);
    TestInteractions(assets);
}

} // namespace cake::tests
