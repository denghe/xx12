#include "game.h"
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace cake {
namespace {
void Require(bool condition, char const* message) {
    if (!condition) throw std::runtime_error(message);
}

// The CPU references in cake3d/tests.cpp use libm. Shader transcendentals can
// change the sign at a few near-zero samples, especially along the top surface.
void CheckCounts(VolumeStatus const& s, int body, int bite) {
    Require(s.bodyVertices % 3 == 0 && s.biteVertices % 3 == 0, "Incomplete GPU triangle");
    Require(!s.overflow && std::abs(int(s.bodyVertices / 3) - body) <= 32 &&
            std::abs(int(s.biteVertices / 3) - bite) <= 16, "GPU triangle count mismatch");
    if (bite) {
        Require(s.Accepted() && std::isfinite(xx::LengthSquared3(s.pivot)) && s.pivot.y >= 0 &&
                s.pivot.y < puddingHeight, "Invalid bite pivot");
    } else {
        Require(!s.samples && !s.biteVertices, "Stale cut status on reset");
    }
}
} // namespace

struct GpuTests {
    // Each case issues work or consumes a previous frame's result. No fence waits
    // or full mesh reads, including when forcing the capacity check to fail.
    static bool Step(GpuVolume& gpu, Simulation& sim, unsigned stage, float width, float height) {
        constexpr Float3 top{.83f, 1.55f, .5f}, side{-.95f, .45f, 1.18f};
        constexpr Float3 right{.8f, 0, .6f}, left{-.8f, 0, .6f};
        VolumeStatus s{};
        PickResult p{};
        switch (stage) {
        case 0:
            CheckCounts(gpu.initial, 195940, 0);
            gpu.BeginCut(top, right);
            Require(!gpu.TryTakeCut(s), "Unsubmitted cut was ready");
            break;
        case 1:
            if (!gpu.TryTakeCut(s)) return false;
            CheckCounts(s, 202700, 16292);
            gpu.BeginCut(top, right);
            break;
        case 2:
            if (!gpu.TryTakeCut(s)) return false;
            Require(s.samples < 15 && !s.Accepted() && gpu.current == 1, "Repeat cut changed the active mesh");
            gpu.SubmitCut(side, left, 3, 3);
            break;
        case 3:
            if (!gpu.TryTakeCut(s)) return false;
            Require(s.overflow == 3 && !s.Accepted() && gpu.current == 1, "Overflow replaced active meshes");
            gpu.Pick({{top.x, 3, top.z}, -worldUp}, sim.spoon.pose.ToTransform(), {});
            break;
        case 4:
            if (!gpu.TryPick(p)) return false;
            Require(p.hit && !p.spoon && std::abs(p.position.y - 1.035f) < .025f && p.normal.y > .85f,
                    "Pick did not reach the first cut after rejecting the next two candidates");
            gpu.BeginCut(side, left);
            break;
        case 5:
            if (!gpu.TryTakeCut(s)) return false;
            CheckCounts(s, 210560, 19564);
            gpu.Pick({{0, 3, 0}, -worldUp}, sim.spoon.pose.ToTransform(), {});
            gpu.BeginCut(garnishRestPosition, right);
            gpu.Reset();
            break;
        case 6:
            CheckCounts(gpu.initial, 195940, 0);
            Require(!gpu.TryTakeCut(s) && !gpu.TryPick(p) && gpu.current == 0, "Stale result after reset");
            gpu.BeginCut(garnishRestPosition, right);
            break;
        case 7:
            if (!gpu.TryTakeCut(s)) return false;
            CheckCounts(s, 204592, 16920);
            gpu.Reset();
            break;
        case 8:
            gpu.Pick({{0, 3, 0}, -worldUp}, sim.spoon.pose.ToTransform(), {});
            break;
        case 9:
            if (!gpu.TryPick(p)) return false;
            Require(p.hit && !p.spoon && std::abs(p.position.y - 1.6f) < .01f && p.normal.y > .9f,
                    "GPU top pick missed");
            gpu.Pick({{2.535f, 3, .535f}, -worldUp}, sim.spoon.pose.ToTransform(), {});
            break;
        case 10:
            if (!gpu.TryPick(p)) return false;
            Require(!p.hit && p.spoon, "GPU spoon pick missed");
            gpu.Pick({{4, 3, -4}, -worldUp}, sim.spoon.pose.ToTransform(), {});
            break;
        case 11:
            if (!gpu.TryPick(p)) return false;
            Require(!p.hit && !p.spoon, "GPU background pick unexpectedly hit");
            sim.PointerDown(width * .797f, height * .5875f);
            sim.PointerMove(width * .55f, height * .43f);
            break;
        case 12:
            if (sim.hoverTarget != HoverTarget::Pudding) return false;
            Require(sim.IsDraggingSpoon(), "Lost the drag while waiting for a hit");
            sim.CancelInput();
            Require(!sim.IsDragging() && !sim.spoon.aim && !gpu.pending, "Cancelled drag started a cut");
            sim.PointerDown(width * .55f, height * .43f);
            break;
        case 13:
            if (sim.spoon.phase != SpoonPhase::Press || sim.spoon.phaseTime < .52f) return false;
            Require(gpu.pending && sim.spoon.pressHeld && !sim.bite.visible && !gpu.current,
                    "Cut published before release");
            sim.Reset(); // discard a submitted cut while the button is still down
            break;
        case 14:
            CheckCounts(gpu.initial, 195940, 0);
            Require(!gpu.pending && !sim.IsDragging() && sim.spoon.phase == SpoonPhase::Idle,
                    "Reset kept a pending press");
            sim.SetMode(Mode::Scoop);
            sim.PointerDown(width * .61f, height * .355f);
            sim.PointerUp(width * .61f, height * .355f);
            break;
        case 15: {
            if (sim.spoon.phase != SpoonPhase::Hold) return false;
            Require(sim.bite.visible && sim.bite.pivot.x > .2f && sim.bite.transform.position.y > .1f,
                    "GPU pick did not lift the expected bite");
            // Pass just above the spoon bowl. Verify the ray misses without the bite.
            gpu.Pick(BiteRay(sim), sim.spoon.pose.ToTransform(), {});
            break;
        }
        case 16:
            if (!gpu.TryPick(p)) return false;
            Require(!p.hit && !p.spoon, "Lifted bite test ray hit another object");
            gpu.Pick(BiteRay(sim), sim.spoon.pose.ToTransform(), sim.bite.transform);
            break;
        case 17:
            if (!gpu.TryPick(p)) return false;
            Require(!p.hit && p.spoon, "GPU missed the lifted bite");
            break;
        }
        return true;
    }

    static Ray BiteRay(Simulation const& sim) {
        Float3 center = sim.bite.transform.Apply(sim.bite.pivot + worldUp * .20f);
        return {center + Float3{0, 0, 3}, {0, 0, -1}};
    }
};

void Game::RunGpuTests() {
    if (!GpuTests::Step(volume, *simulation, testStage, windowSize.x, windowSize.y)) return;
    if (++testStage != 18) return;
    std::fprintf(stderr, "PASS: GPU volume, cuts, rejection, overflow, reset, picking, drag, press and lift\n");
    testPassed = true;
    seconds = elapsed;
}
} // namespace cake
