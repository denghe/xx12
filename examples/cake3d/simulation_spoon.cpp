#include "simulation.h"
#include "volume_worker.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace cake {
using std::max;
using std::min;

namespace {
struct ScoopTiming {
    // Seconds since entry into Press.
    static constexpr double approachDuration = 0.30;
    static constexpr double pressStart = 0.27;
    static constexpr double pressDuration = 0.44;
    static constexpr double holdAt = 0.53;
    static constexpr double waitForCutAt = 0.695;
    static constexpr double detachAt = 0.705;

    // Lift: attach the bite, dig underneath it and rise in an arc.
    static constexpr double attachDuration = 0.20;
    static constexpr double digDuration = 0.17;
    static constexpr double arcDuration = 0.52;
    static constexpr double riseDuration = 0.87;
    static constexpr double liftDuration = 0.88;
    static constexpr double firstReflection = 0.57;
    static constexpr double secondReflection = 0.79;

    static constexpr double returnDuration = 0.38;
};

double LerpAngle(double x, double y, double t) {
    return x + t * atan2(sin(y - x), cos(y - x));
}
} // namespace

double Simulation::ScoopSide(Vec3d position) const {
    return position.Dot(camera.Right()) < -0.56 ? -1 : 1;
}

Vec3d Simulation::ScoopDirection(double side) const {
    return (camera.Right() * (0.829 * side) + camera.Front() * 0.56).Unit();
}

Vec3d Simulation::LiftTarget(double side) const {
    // On narrow views show the bite above the pudding instead of beside it.
    double width = max(Camera::defaultSpan * camera.aspect, Camera::minHorizontalSpan);
    double room = width * 0.433 / camera.current.zoom - 0.70;
    double reach = min({2.066, max(1.13, room), 1.311 + Clamp(camera.aspect - 0.49) * 0.779});
    Vec3d target = camera.Right() * (side * reach) + camera.Front() * 1.14;
    target.y = 1.464 + (1 - Clamp((camera.aspect - 0.6) * 1.2)) * 0.58;
    if (room < 1.85) {
        target.y = max(target.y, 1.78);
    }
    return target;
}

SpoonPose Simulation::AimAt(Hit hit) const {
    double side = ScoopSide(hit.position);
    auto along = ScoopDirection(side);
    auto position = hit.position + along * 0.558;
    position.y = max(0.114, hit.position.y + 0.025 + 0.114 * hit.normal.y);
    return {position, -atan2(along.z, along.x), 0.105 * side, 0.247};
}

void Simulation::FreeAim(double x, double y) {
    Ray ray = PickingRay(x, y);
    Vec3d front = camera.Front();
    Vec3d along = ScoopDirection(1);
    double distance = (1.8 - camera.eye.Dot(front)) / ray.direction.Dot(front);
    if (distance < 0) {
        return;
    }
    Vec3d position = camera.eye + ray.direction * distance + camera.Right() * 0.28;
    position.y = Clamp(position.y, 0.20, 2.31);
    spoon.aim = SpoonPose{position, -atan2(along.z, along.x), 0.105, 0.16};
}

SpoonPose Simulation::GetReadyPose() const {
    Vec3d along = ScoopDirection(1);
    Vec3d position =
        camera.Right() * min(1.91, 1.73 * max(0.82, camera.aspect) / 0.9) + camera.Front() * 1.11 + worldUp * 1.43;
    return {position, -atan2(along.z, along.x), 0.143, 0.18};
}

void Simulation::BeginScoop(Hit hit, bool hold) {
    if (IsBusy()) {
        return;
    }
    if (spoon.phase == SpoonPhase::Hold) {
        BeginReturn(hit);
        return;
    }
    SetMode(Mode::Scoop);
    spoon.EnterPhase(SpoonPhase::Press);
    spoon.pressHeld = hold;

    auto [position, normal] = hit;
    plan.origin = spoon.pose;
    plan.side = ScoopSide(position);
    plan.center = CutCenter(position);
    auto along = ScoopDirection(plan.side);
    plan.along = along;
    plan.yaw = -atan2(along.z, along.x);
    plan.approach = position + along * 0.546 + normal * 0.044;
    plan.approach.y = max(0.13, plan.approach.y - 0.046);
    plan.pressTarget = plan.center + along * 0.064;
    plan.pressTarget.y = max(0.054, plan.center.y - 0.486);
    plan.liftTarget = LiftTarget(plan.side);
    worker->BeginCut(position, along);

    pudding.pressPosition = position;
    pudding.pressure = 0;
    pudding.push = normal * (-0.62) - along * 0.31 - worldUp * 0.65;
}

void Simulation::TryDetachBite() {
    std::optional<Cut> result;
    if (!worker->TryTakeCut(result)) {
        // Hold the pose just before separation until both meshes are available.
        spoon.phaseTime = ScoopTiming::waitForCutAt;
        return;
    }
    if (!result) {
        spoon.EnterPhase(SpoonPhase::Aim, 1);
        pudding.pressure = 0;
        spoon.cutRejected = true;
        return;
    }
    pudding.mesh = std::make_shared<Mesh>(std::move(result->remaining));
    bite.mesh = std::make_shared<Mesh>(std::move(result->bite));
    bite.pivot = bite.mesh->Pivot();
    bite.transform = {};
    if (!garnish.onBite && garnish.visible && (plan.center - garnishRestPosition).Length() < 0.49
        && plan.center.y > 1.11) {
        garnish.onBite = true;
        garnish.transform.position = Lerp(garnishRestPosition, plan.center, 0.28);
        garnish.transform.position.y = garnishRestPosition.y;
    }
    lift = {
        .origin = spoon.pose.position,
        .digTarget = {bite.pivot.x, max(0.045, bite.pivot.y - 0.016), bite.pivot.z},
        .startPressure = pudding.pressure,
    };
    spoon.EnterPhase(SpoonPhase::Lift);
    // The spoon is still inside the pudding. Wait for the lift to refresh its reflection.
    reflectionDirty = false;
    pudding.ApplyImpulse(plan.along, -1.16);
}

void Simulation::UpdateBiteTransform() {
    double attachment =
        spoon.phase == SpoonPhase::Lift ? SmoothStep(spoon.phaseTime / ScoopTiming::attachDuration) : 1;
    bite.transform.rotation = Rotation::X(0.036 * attachment) * Rotation::Z(plan.side * -0.061 * attachment);
    bite.transform.position = Lerp(bite.pivot, spoon.pose.position + worldUp * 0.030, attachment)
                              - bite.transform.rotation.Apply(bite.pivot);
}

void Simulation::DismissBite() {
    if (spoon.phase == SpoonPhase::Hold) {
        BeginReturn(std::nullopt);
    }
}

void Simulation::BeginReturn(std::optional<Hit> next) {
    spoon.EnterPhase(SpoonPhase::Return);
    returning = {.origin = spoon.pose.position, .nextScoop = next};
}

bool Simulation::UpdateSpoon(double dt) {
    switch (spoon.phase) {
    case SpoonPhase::Idle:
    case SpoonPhase::Aim:
        if (spoon.followTimeLeft <= 0) {
            return false;
        }
        UpdateAim(dt);
        break;
    case SpoonPhase::Press:
        spoon.phaseTime += dt;
        UpdatePress();
        break;
    case SpoonPhase::Lift:
        spoon.phaseTime += dt;
        UpdateLift(dt);
        break;
    case SpoonPhase::Hold:
        return UpdateHold(dt);
    case SpoonPhase::Return:
        spoon.phaseTime += dt;
        UpdateReturn();
        break;
    }
    return true;
}

void Simulation::UpdateAim(double dt) {
    SpoonPose target;
    if (spoon.phase == SpoonPhase::Aim) {
        target = spoon.aim ? *spoon.aim : GetReadyPose();
    }
    double blend = 1 - exp(-dt * (pointer.kind == Drag::DragSpoon ? 31 : 18));
    auto& pose = spoon.pose;
    pose = {Lerp(pose.position, target.position, blend), LerpAngle(pose.yaw, target.yaw, blend),
            Lerp(pose.roll, target.roll, blend), Lerp(pose.slant, target.slant, blend)};
    spoon.followTimeLeft -= dt;
    if (spoon.followTimeLeft <= 0) {
        reflectionDirty = true;
    }
}

void Simulation::UpdatePress() {
    if (spoon.pressHeld) {
        spoon.phaseTime = min(spoon.phaseTime, ScoopTiming::holdAt);
    }
    double elapsed = spoon.phaseTime;
    double approach = SmoothStep(elapsed / ScoopTiming::approachDuration);
    double press = SmoothStep((elapsed - ScoopTiming::pressStart) / ScoopTiming::pressDuration);
    auto const& origin = plan.origin;
    Vec3d position = Lerp(origin.position, plan.approach, approach);
    position.y += min(1.65, (origin.position - plan.approach).Length() * 0.27) * sin(pi * approach);
    position = Lerp(position, plan.pressTarget, press) + plan.along * (0.056 * sin(pi * press));
    spoon.pose = {position, LerpAngle(origin.yaw, plan.yaw, approach),
                  Lerp(origin.roll, plan.side * (0.23 - 0.15 * press), approach),
                  Lerp(origin.slant, 0.257 - 0.213 * press, approach)};
    pudding.pressure =
        0.271 * SmoothStep((elapsed - 0.24) / 0.335) * (1 - 0.34 * SmoothStep((elapsed - 0.58) / 0.15));
    if (elapsed >= ScoopTiming::detachAt) {
        TryDetachBite();
    }
}

void Simulation::UpdateLift(double dt) {
    double elapsed = spoon.phaseTime;
    double rise = SmoothStep(elapsed / ScoopTiming::riseDuration);
    double dig = SmoothStep(elapsed / ScoopTiming::digDuration);
    double arc = SmoothStep(elapsed / ScoopTiming::arcDuration);
    Vec3d position = Lerp(Lerp(lift.origin, lift.digTarget, dig), plan.liftTarget, rise);
    position.y += sin(pi * arc) * (0.284 + 0.06 * (1 - plan.center.y)) + 0.068 * sin(tau * rise);
    position += plan.along * (sin(pi * rise) * 0.10);
    spoon.pose = {position, plan.yaw, plan.side * (0.055 + 0.025 * sin(pi * rise)), 0.038 + 0.046 * rise};
    pudding.pressure = lift.startPressure * exp(-elapsed * 8.1) * cos(19 * elapsed);

    double wobble = 0.138 * sin(19 * elapsed) * exp(-2.95 * elapsed);
    bite.jiggle = {wobble * plan.side, wobble * 0.63, wobble * 0.34};
    bite.stretch = wobble * 0.29;
    UpdateBiteTransform();

    auto crossed = [elapsed, dt](double mark) { return elapsed > mark && elapsed - dt <= mark; };
    if (crossed(ScoopTiming::firstReflection) || crossed(ScoopTiming::secondReflection)) {
        reflectionDirty = true;
    }
    if (elapsed > ScoopTiming::liftDuration) {
        carry = {};
        spoon.EnterPhase(SpoonPhase::Hold);
        pudding.pressure = 0;
        reflectionDirty = true;
    }
}

bool Simulation::UpdateHold(double dt) {
    if (!carry.IsFollowing()) {
        double amplitudeSquared = bite.jiggle.Dot(bite.jiggle) + Square(bite.stretch);
        if (amplitudeSquared == 0) {
            return false;
        }
        // Finish at the rest pose. Even a subpixel offset can perturb the finite-difference normals.
        if (amplitudeSquared < Square(1e-7)) {
            bite.jiggle = {};
            bite.stretch = 0;
            return true;
        }
        double decay = exp(-dt * 12);
        bite.jiggle = bite.jiggle * decay;
        bite.stretch *= decay;
        return true;
    }
    carry.followOffset = Lerp(carry.followOffset, carry.handOffset, 1 - exp(-dt * 20));
    spoon.pose.position = plan.liftTarget + carry.followOffset;
    Vec3d lag = carry.handOffset - carry.followOffset;
    bite.jiggle = {Clamp(-lag.x * 0.39, -0.17, 0.17), Clamp(-lag.y * 0.25, -0.15, 0.15),
                   Clamp(-lag.z * 0.25, -0.15, 0.15)};
    bite.stretch = 0;
    UpdateBiteTransform();
    return true;
}

void Simulation::UpdateReturn() {
    auto travel = camera.Right() * (plan.side * 5.4) + worldUp * 1.38;
    spoon.pose.position = returning.origin + travel * SmoothStep(spoon.phaseTime / ScoopTiming::returnDuration);
    UpdateBiteTransform();
    if (spoon.phaseTime < ScoopTiming::returnDuration) {
        return;
    }

    bite = {};
    if (garnish.onBite) {
        garnish.visible = false;
        garnish.onBite = false;
    }
    spoon.EnterPhase(mode == Mode::Scoop ? SpoonPhase::Aim : SpoonPhase::Idle, 1.2);
    spoon.pose.position = GetReadyPose().position + camera.Right() * 3.2;
    reflectionDirty = true;
    if (auto next = std::exchange(returning.nextScoop, std::nullopt)) {
        BeginScoop(*next);
    }
}

} // namespace cake
