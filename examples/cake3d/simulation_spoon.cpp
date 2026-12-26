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
    static constexpr float approachDuration = 0.30f;
    static constexpr float pressStart = 0.27f;
    static constexpr float pressDuration = 0.44f;
    static constexpr float holdAt = 0.53f;
    static constexpr float waitForCutAt = 0.695f;
    static constexpr float detachAt = 0.705f;

    // Lift: attach the bite, dig underneath it and rise in an arc.
    static constexpr float attachDuration = 0.20f;
    static constexpr float digDuration = 0.17f;
    static constexpr float arcDuration = 0.52f;
    static constexpr float riseDuration = 0.87f;
    static constexpr float liftDuration = 0.88f;
    static constexpr float firstReflection = 0.57f;
    static constexpr float secondReflection = 0.79f;

    static constexpr float returnDuration = 0.38f;
};

float LerpAngle(float x, float y, float t) {
    return x + t * std::atan2(std::sin(y - x), std::cos(y - x));
}
} // namespace

float Simulation::ScoopSide(Float3 position) const {
    return xx::Dot3(position, camera.Right()) < -0.56f ? -1 : 1;
}

Float3 Simulation::ScoopDirection(float side) const {
    return xx::Normalize3(camera.Right() * (0.829f * side) + camera.Front() * 0.56f);
}

Float3 Simulation::LiftTarget(float side) const {
    // On narrow views show the bite above the pudding instead of beside it.
    float width = max(Camera::defaultSpan * camera.aspect, Camera::minHorizontalSpan);
    float room = width * 0.433f / camera.current.zoom - 0.70f;
    float reach = min({2.066f, max(1.13f, room), 1.311f + Clamp(camera.aspect - 0.49f) * 0.779f});
    Float3 target = camera.Right() * (side * reach) + camera.Front() * 1.14f;
    target.y = 1.464f + (1 - Clamp((camera.aspect - 0.6f) * 1.2f)) * 0.58f;
    if (room < 1.85f) {
        target.y = max(target.y, 1.78f);
    }
    return target;
}

SpoonPose Simulation::AimAt(Hit hit) const {
    float side = ScoopSide(hit.position);
    auto along = ScoopDirection(side);
    auto position = hit.position + along * 0.558f;
    position.y = max(0.114f, hit.position.y + 0.025f + 0.114f * hit.normal.y);
    return {position, -std::atan2(along.z, along.x), 0.105f * side, 0.247f};
}

void Simulation::FreeAim(float x, float y) {
    Ray ray = PickingRay(x, y);
    Float3 front = camera.Front();
    Float3 along = ScoopDirection(1);
    float distance = (1.8f - xx::Dot3(camera.eye, front)) / xx::Dot3(ray.direction, front);
    if (distance < 0) {
        return;
    }
    Float3 position = camera.eye + ray.direction * distance + camera.Right() * 0.28f;
    position.y = Clamp(position.y, 0.20f, 2.31f);
    spoon.aim = SpoonPose{position, -std::atan2(along.z, along.x), 0.105f, 0.16f};
}

SpoonPose Simulation::GetReadyPose() const {
    Float3 along = ScoopDirection(1);
    Float3 position = camera.Right() * min(1.91f, 1.73f * max(0.82f, camera.aspect) / 0.9f) + camera.Front() * 1.11f
                      + worldUp * 1.43f;
    return {position, -std::atan2(along.z, along.x), 0.143f, 0.18f};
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
    plan.yaw = -std::atan2(along.z, along.x);
    plan.approach = position + along * 0.546f + normal * 0.044f;
    plan.approach.y = max(0.13f, plan.approach.y - 0.046f);
    plan.pressTarget = plan.center + along * 0.064f;
    plan.pressTarget.y = max(0.054f, plan.center.y - 0.486f);
    plan.liftTarget = LiftTarget(plan.side);
    worker->BeginCut(position, along);

    pudding.pressPosition = position;
    pudding.pressure = 0;
    pudding.push = normal * (-0.62f) - along * 0.31f - worldUp * 0.65f;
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
    if (!garnish.onBite && garnish.visible && xx::Length3(plan.center - garnishRestPosition) < 0.49f
        && plan.center.y > 1.11f) {
        garnish.onBite = true;
        garnish.transform.position = Lerp(garnishRestPosition, plan.center, 0.28f);
        garnish.transform.position.y = garnishRestPosition.y;
    }
    lift = {
        .origin = spoon.pose.position,
        .digTarget = {bite.pivot.x, max(0.045f, bite.pivot.y - 0.016f), bite.pivot.z},
        .startPressure = pudding.pressure,
    };
    spoon.EnterPhase(SpoonPhase::Lift);
    // The spoon is still inside the pudding. Wait for the lift to refresh its reflection.
    reflectionDirty = false;
    pudding.ApplyImpulse(plan.along, -1.16f);
}

void Simulation::UpdateBiteTransform() {
    float attachment =
        spoon.phase == SpoonPhase::Lift ? SmoothStep(spoon.phaseTime / ScoopTiming::attachDuration) : 1;
    bite.transform.rotation = Rotation::X(0.036f * attachment) * Rotation::Z(plan.side * -0.061f * attachment);
    bite.transform.position = Lerp(bite.pivot, spoon.pose.position + worldUp * 0.030f, attachment)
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

bool Simulation::UpdateSpoon(float dt) {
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

void Simulation::UpdateAim(float dt) {
    SpoonPose target;
    if (spoon.phase == SpoonPhase::Aim) {
        target = spoon.aim ? *spoon.aim : GetReadyPose();
    }
    float blend = 1 - std::exp(-dt * (pointer.kind == Drag::DragSpoon ? 31 : 18));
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
    float elapsed = spoon.phaseTime;
    float approach = SmoothStep(elapsed / ScoopTiming::approachDuration);
    float press = SmoothStep((elapsed - ScoopTiming::pressStart) / ScoopTiming::pressDuration);
    auto const& origin = plan.origin;
    Float3 position = Lerp(origin.position, plan.approach, approach);
    position.y += min(1.65f, xx::Length3(origin.position - plan.approach) * 0.27f) * std::sin(pi * approach);
    position = Lerp(position, plan.pressTarget, press) + plan.along * (0.056f * std::sin(pi * press));
    spoon.pose = {position, LerpAngle(origin.yaw, plan.yaw, approach),
                  Lerp(origin.roll, plan.side * (0.23f - 0.15f * press), approach),
                  Lerp(origin.slant, 0.257f - 0.213f * press, approach)};
    pudding.pressure =
        0.271f * SmoothStep((elapsed - 0.24f) / 0.335f) * (1 - 0.34f * SmoothStep((elapsed - 0.58f) / 0.15f));
    if (elapsed >= ScoopTiming::detachAt) {
        TryDetachBite();
    }
}

void Simulation::UpdateLift(float dt) {
    float elapsed = spoon.phaseTime;
    float rise = SmoothStep(elapsed / ScoopTiming::riseDuration);
    float dig = SmoothStep(elapsed / ScoopTiming::digDuration);
    float arc = SmoothStep(elapsed / ScoopTiming::arcDuration);
    Float3 position = Lerp(Lerp(lift.origin, lift.digTarget, dig), plan.liftTarget, rise);
    position.y += std::sin(pi * arc) * (0.284f + 0.06f * (1 - plan.center.y)) + 0.068f * std::sin(tau * rise);
    position += plan.along * (std::sin(pi * rise) * 0.10f);
    spoon.pose = {position, plan.yaw, plan.side * (0.055f + 0.025f * std::sin(pi * rise)), 0.038f + 0.046f * rise};
    pudding.pressure = lift.startPressure * std::exp(-elapsed * 8.1f) * std::cos(19 * elapsed);

    float wobble = 0.138f * std::sin(19 * elapsed) * std::exp(-2.95f * elapsed);
    bite.jiggle = {wobble * plan.side, wobble * 0.63f, wobble * 0.34f};
    bite.stretch = wobble * 0.29f;
    UpdateBiteTransform();

    auto crossed = [elapsed, dt](float mark) { return elapsed > mark && elapsed - dt <= mark; };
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

bool Simulation::UpdateHold(float dt) {
    if (!carry.IsFollowing()) {
        float amplitudeSquared = xx::LengthSquared3(bite.jiggle) + Square(bite.stretch);
        if (amplitudeSquared == 0) {
            return false;
        }
        // Finish at the rest pose. Even a subpixel offset can perturb the finite-difference normals.
        if (amplitudeSquared < Square(1e-7f)) {
            bite.jiggle = {};
            bite.stretch = 0;
            return true;
        }
        float decay = std::exp(-dt * 12);
        bite.jiggle = bite.jiggle * decay;
        bite.stretch *= decay;
        return true;
    }
    carry.followOffset = Lerp(carry.followOffset, carry.handOffset, 1 - std::exp(-dt * 20));
    spoon.pose.position = plan.liftTarget + carry.followOffset;
    Float3 lag = carry.handOffset - carry.followOffset;
    bite.jiggle = {Clamp(-lag.x * 0.39f, -0.17f, 0.17f), Clamp(-lag.y * 0.25f, -0.15f, 0.15f),
                   Clamp(-lag.z * 0.25f, -0.15f, 0.15f)};
    bite.stretch = 0;
    UpdateBiteTransform();
    return true;
}

void Simulation::UpdateReturn() {
    auto travel = camera.Right() * (plan.side * 5.4f) + worldUp * 1.38f;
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
    spoon.EnterPhase(mode == Mode::Scoop ? SpoonPhase::Aim : SpoonPhase::Idle, 1.2f);
    spoon.pose.position = GetReadyPose().position + camera.Right() * 3.2f;
    reflectionDirty = true;
    if (auto next = std::exchange(returning.nextScoop, std::nullopt)) {
        BeginScoop(*next);
    }
}

} // namespace cake
