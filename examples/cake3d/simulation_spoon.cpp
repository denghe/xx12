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
    static constexpr double approachDuration = .30;
    static constexpr double pressStart = .27, pressDuration = .44;
    static constexpr double holdAt = .53;
    static constexpr double waitForCutAt = .695;
    static constexpr double detachAt = .705;
    static constexpr double attachDuration = .20;
    static constexpr double digDuration = .17, arcDuration = .52, riseDuration = .87;
    static constexpr double firstReflection = .57, secondReflection = .79;
    static constexpr double liftDuration = .88;
    static constexpr double returnDuration = .38;
};

double BlendAngle(double x, double y, double t) {
    return x + t * atan2(sin(y - x), cos(y - x));
}
} // namespace

double Simulation::ScoopSide(Vec3d position) const {
    return position.Dot(camera.Right()) < -.56 ? -1 : 1;
}

Vec3d Simulation::ScoopDirection(double side) const {
    return (camera.Right() * (.829 * side) + camera.Front() * .56).Unit();
}

Vec3d Simulation::LiftTarget(double side) const {
    // On narrow views show the bite above the pudding instead of beside it.
    double width = max(Camera::defaultSpan * camera.aspect, Camera::minHorizontalSpan);
    double room = width * .433 / camera.current.zoom - .70;
    double reach = min({2.066, max(1.13, room), 1.311 + clamp(camera.aspect - .49) * .779});
    Vec3d target = camera.Right() * (side * reach) + camera.Front() * 1.14;
    target.y = 1.464 + (1 - clamp((camera.aspect - .6) * 1.2)) * .58;
    if (room < 1.85) target.y = max(target.y, 1.78);
    return target;
}

SpoonPose Simulation::AimAt(Hit hit) const {
    double side = ScoopSide(hit.position);
    auto along = ScoopDirection(side);
    auto p = hit.position + along * .558;
    p.y = max(.114, hit.position.y + .025 + .114 * hit.normal.y);
    return {p, -atan2(along.z, along.x), .105 * side, .247};
}

void Simulation::FreeAim(double x, double y) {
    Ray ray = PickingRay(x, y);
    Vec3d front = camera.Front(), along = ScoopDirection(1);
    double t = (1.8 - camera.eye.Dot(front)) / ray.direction.Dot(front);
    if (t < 0) return;
    Vec3d p = camera.eye + ray.direction * t + camera.Right() * .28;
    p.y = clamp(p.y, .20, 2.31);
    spoon.aim = SpoonPose{p, -atan2(along.z, along.x), .105, .16};
}

SpoonPose Simulation::GetReadyPose() const {
    Vec3d d = ScoopDirection(1);
    Vec3d p = camera.Right() * min(1.91, 1.73 * max(.82, camera.aspect) / .9) + camera.Front() * 1.11 + up * 1.43;
    return {p, -atan2(d.z, d.x), .143, .18};
}

void Simulation::BeginScoop(Hit hit, bool hold) {
    if (IsBusy()) return;
    if (spoon.phase == SpoonPhase::Hold) {
        BeginReturn(hit);
        return;
    }
    SetMode(Mode::Scoop);
    spoon.EnterPhase(SpoonPhase::Press);
    spoon.pressHeld = hold;

    auto [position, normal] = hit;
    action = {};
    action.origin = spoon.pose;
    action.side = ScoopSide(position);
    action.center = CutCenter(position);
    auto along = ScoopDirection(action.side);
    action.along = along;
    action.yaw = -atan2(along.z, along.x);
    action.approach = position + along * .546 + normal * .044;
    action.approach.y = max(.13, action.approach.y - .046);
    action.pressTarget = action.center + along * .064;
    action.pressTarget.y = max(.054, action.center.y - .486);
    action.liftTarget = LiftTarget(action.side);
    worker->BeginCut(position, along);

    pudding.pressPosition = position;
    pudding.pressure = 0;
    pudding.push = normal * (-.62) - along * .31 - up * .65;
    UpdateHint(hold ? L"松开银勺，挖起这一块" : L"银勺正在切入…");
    RequestRedraw(2.4);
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
        UpdateHint(L"请在还没挖过的地方再试一次");
        return;
    }
    pudding.mesh = std::make_shared<Mesh>(std::move(result->remaining));
    bite.mesh = std::make_shared<Mesh>(std::move(result->piece));
    bite.pivot = bite.mesh->Pivot();
    bite.transform = {};
    if (!garnish.onBite && garnish.visible && (action.center - garnishOrigin).Length() < .49 &&
        action.center.y > 1.11) {
        garnish.onBite = true;
        garnish.transform.position = mix(garnishOrigin, action.center, .28);
        garnish.transform.position.y = height + .003;
    }
    action.liftOrigin = spoon.pose.position;
    action.digTarget = {bite.pivot.x, max(.045, bite.pivot.y - .016), bite.pivot.z};
    action.startPressure = pudding.pressure;
    spoon.EnterPhase(SpoonPhase::Lift);
    // The spoon is still inside the pudding. Wait for the lift to refresh its reflection.
    reflectionDirty = false;
    UpdateHint(L"提起银勺…");
    pudding.ApplyImpulse(action.along, -1.16);
}

void Simulation::UpdateBiteTransform() {
    double u = spoon.phase == SpoonPhase::Lift ? smooth(spoon.phaseTime / ScoopTiming::attachDuration) : 1;
    bite.transform.rotation = Rotation::X(.036 * u) * Rotation::Z(action.side * -.061 * u);
    bite.transform.position =
        mix(bite.pivot, spoon.pose.position + up * .030, u) - bite.transform.rotation.Apply(bite.pivot);
}

void Simulation::DismissBite() {
    if (spoon.phase == SpoonPhase::Hold) BeginReturn(std::nullopt);
}

void Simulation::BeginReturn(std::optional<Hit> next) {
    spoon.EnterPhase(SpoonPhase::Return);
    action.pendingHit = next;
    action.returnOrigin = spoon.pose.position;
    if (next) {
        UpdateHint(L"正在送出这一勺…");
        RequestRedraw(1);
    } else {
        UpdateHint();
        RequestRedraw(1.45);
    }
}

void Simulation::UpdateSpoon(double dt) {
    spoon.phaseTime += dt;
    switch (spoon.phase) {
    case SpoonPhase::Idle:
    case SpoonPhase::Aim:
        UpdateAim(dt);
        break;
    case SpoonPhase::Press:
        UpdatePress();
        break;
    case SpoonPhase::Lift:
        UpdateLift(dt);
        break;
    case SpoonPhase::Hold:
        UpdateHold(dt);
        break;
    case SpoonPhase::Return:
        UpdateReturn();
        break;
    }
}

void Simulation::UpdateAim(double dt) {
    if (spoon.followTimeLeft <= 0) return;
    SpoonPose target;
    if (spoon.phase == SpoonPhase::Aim) target = spoon.aim ? *spoon.aim : GetReadyPose();
    double k = 1 - exp(-dt * (pointer.kind == Drag::DragSpoon ? 31 : 18));
    auto& pose = spoon.pose;
    pose = {mix(pose.position, target.position, k), BlendAngle(pose.yaw, target.yaw, k),
            mix(pose.roll, target.roll, k), mix(pose.slant, target.slant, k)};
    spoon.followTimeLeft -= dt;
    if (spoon.followTimeLeft <= 0) reflectionDirty = true;
}

void Simulation::UpdatePress() {
    if (spoon.pressHeld) spoon.phaseTime = min(spoon.phaseTime, ScoopTiming::holdAt);
    double t = spoon.phaseTime;
    double approach = smooth(t / ScoopTiming::approachDuration);
    double press = smooth((t - ScoopTiming::pressStart) / ScoopTiming::pressDuration);
    auto const& origin = action.origin;
    Vec3d p = mix(origin.position, action.approach, approach);
    p.y += min(1.65, (origin.position - action.approach).Length() * .27) * sin(pi * approach);
    p = mix(p, action.pressTarget, press) + action.along * (.056 * sin(pi * press));
    spoon.pose = {p, BlendAngle(origin.yaw, action.yaw, approach),
                  mix(origin.roll, action.side * (.23 - .15 * press), approach),
                  mix(origin.slant, .257 - .213 * press, approach)};
    pudding.pressure = .271 * smooth((t - .24) / .335) * (1 - .34 * smooth((t - .58) / .15));
    if (t >= ScoopTiming::detachAt) TryDetachBite();
}

void Simulation::UpdateLift(double dt) {
    double t = spoon.phaseTime;
    double rise = smooth(t / ScoopTiming::riseDuration);
    double dig = smooth(t / ScoopTiming::digDuration);
    double arc = smooth(t / ScoopTiming::arcDuration);
    Vec3d p = mix(mix(action.liftOrigin, action.digTarget, dig), action.liftTarget, rise);
    p.y += sin(pi * arc) * (.284 + .06 * (1 - action.center.y)) + .068 * sin(tau * rise);
    p += action.along * (sin(pi * rise) * .10);
    spoon.pose = {p, action.yaw, action.side * (.055 + .025 * sin(pi * rise)), .038 + .046 * rise};
    pudding.pressure = action.startPressure * exp(-t * 8.1) * cos(19 * t);

    double wobble = .138 * sin(19 * t) * exp(-2.95 * t);
    bite.jiggle = {wobble * action.side, wobble * .63, wobble * .34};
    bite.stretch = wobble * .29;
    UpdateBiteTransform();

    auto crossed = [t, dt](double mark) { return t > mark && t - dt <= mark; };
    if (crossed(ScoopTiming::firstReflection) || crossed(ScoopTiming::secondReflection)) reflectionDirty = true;
    if (t > ScoopTiming::liftDuration) {
        spoon.EnterPhase(SpoonPhase::Hold);
        pudding.pressure = 0;
        reflectionDirty = true;
        UpdateHint();
    }
}

void Simulation::UpdateHold(double dt) {
    Vec3d delta = action.handOffset - action.followOffset;
    if (delta.Dot(delta) <= 1e-6) {
        double decay = exp(-dt * 12);
        bite.jiggle = bite.jiggle * decay;
        bite.stretch *= decay;
        return;
    }
    action.followOffset = mix(action.followOffset, action.handOffset, 1 - exp(-dt * 20));
    spoon.pose.position = action.liftTarget + action.followOffset;
    Vec3d lag = action.handOffset - action.followOffset;
    bite.jiggle = {clamp(-lag.x * .39, -.17, .17), clamp(-lag.y * .25, -.15, .15), clamp(-lag.z * .25, -.15, .15)};
    bite.stretch = 0;
    UpdateBiteTransform();
}

void Simulation::UpdateReturn() {
    auto travel = camera.Right() * (action.side * 5.4) + up * 1.38;
    spoon.pose.position = action.returnOrigin + travel * smooth(spoon.phaseTime / ScoopTiming::returnDuration);
    UpdateBiteTransform();
    if (spoon.phaseTime < ScoopTiming::returnDuration) return;

    bite = {};
    if (garnish.onBite) {
        garnish.visible = false;
        garnish.onBite = false;
    }
    spoon.EnterPhase(mode == Mode::Scoop ? SpoonPhase::Aim : SpoonPhase::Idle, 1.2);
    spoon.pose.position = GetReadyPose().position + camera.Right() * 3.2;
    reflectionDirty = true;
    UpdateHint();
    if (action.pendingHit) BeginScoop(*action.pendingHit);
}

} // namespace cake
