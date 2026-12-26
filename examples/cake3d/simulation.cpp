#include "simulation.h"
#include "volume_worker.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace cake {
using std::abs;
using std::max;
using std::min;

Simulation::Simulation(Mesh const& mesh) : worker(std::make_unique<VolumeWorker>()), spoonMesh(mesh) {
    camera.UpdateView();
}

Simulation::~Simulation() = default;

bool Simulation::TryFinishLoading() {
    if (original) {
        return true;
    }
    Mesh mesh;
    if (!worker->TryTakeInitial(mesh)) {
        return false;
    }
    original = std::make_shared<Mesh>(std::move(mesh));
    pudding.mesh = original;
    sceneDirty = true;
    return true;
}

void Simulation::Reset() {
    if (!original) {
        return;
    }
    CancelInput();
    // Queue the reset after any outstanding cut before discarding its future.
    if (pudding.mesh != original || spoon.phase == SpoonPhase::Press) {
        worker->Reset();
    }
    plan = {};
    lift = {};
    carry = {};
    returning = {};
    clock.Reset();
    tray = {};
    pudding = {};
    pudding.mesh = original;
    spoon = {};
    bite = {};
    garnish = {};
    camera = {};
    Resize(viewWidth, viewHeight);
    SetMode(Mode::Shake);
    UpdateGarnishPose();
}

FrameChanges Simulation::Tick(float dt) {
    FrameChanges changes;
    int ticks = clock.Advance(dt);
    if (ticks == 0) {
        return changes;
    }
    while (ticks-- > 0) {
        changes.redraw |= FixedUpdate();
    }

    // Consume one-shot requests only after stepping, using the final pose after catch-up.
    changes.redraw |= std::exchange(sceneDirty, false);
    if (reflectionDirty && spoon.phase != SpoonPhase::Press) {
        changes.redraw = true;
        changes.refreshReflection = true;
        reflectionDirty = false;
    }
    return changes;
}

bool Simulation::FixedUpdate() {
    constexpr float dt = updateInterval;
    ++ticks;
    UpdateHover();
    bool changed = pudding.IsSettling();
    if (changed) {
        UpdateSettling(dt);
    }
    changed |= UpdateCamera(dt);
    changed |= UpdateSpoon(dt);
    // The spoon applies pressure and impulses before the two physics steps.
    if (pudding.IsShaking() || IsBusy()) {
        UpdatePudding(dt);
        changed = true;
    }
    return changed;
}

void Simulation::UpdateSettling(float dt) {
    pudding.settleProgress = min(1.0f, pudding.settleProgress + dt * (IsBusy() ? 1.65f : 0.224f));
    pudding.settle = std::pow(1 - pudding.settleProgress, 2.1f);
}

bool Simulation::UpdateCamera(float dt) {
    if (!camera.ApproachTarget(dt)) {
        return false;
    }
    if (spoon.phase == SpoonPhase::Aim) {
        spoon.followTimeLeft = 0.52f;
        spoon.aim.reset();
    }
    return true;
}

void Simulation::UpdatePudding(float dt) {
    for (int i = 0; i < physicsSubsteps; ++i) {
        auto acceleration = tray.StepPhysics(physicsStep);
        pudding.StepPhysics(physicsStep, acceleration);
    }
    UpdateGarnishPose();
    if (pudding.IsShaking()) {
        pudding.shakeTimeLeft = max(0.0f, pudding.shakeTimeLeft - dt);
        if (!pudding.IsShaking()) {
            reflectionDirty = true;
        }
    }
}

void Camera::UpdateView() {
    float aspectBlend = Clamp((aspect - 0.65f) / 0.85f);
    lookAt = {0.036f + 0.041f * aspectBlend, 0.635f - 0.115f * aspectBlend, 0};
    float verticalSpan = defaultSpan + 0.47f * SmoothStep((current.elevation - 0.57f) / 0.62f);
    span = max(verticalSpan, minHorizontalSpan / aspect) / current.zoom;
    eye = lookAt + (Front() * std::cos(current.elevation) + worldUp * std::sin(current.elevation)) * distance;
}

bool Camera::ApproachTarget(float dt) {
    float error = abs(current.azimuth - target.azimuth) + abs(current.elevation - target.elevation)
                  + abs(current.zoom - target.zoom);
    if (error <= 0.00001f) {
        return false;
    }
    float blend = 1 - std::exp(-dt * 21);
    current.azimuth = Lerp(current.azimuth, target.azimuth, blend);
    current.elevation = Lerp(current.elevation, target.elevation, blend);
    current.zoom = Lerp(current.zoom, target.zoom, blend);
    UpdateView();
    return true;
}

void Simulation::Resize(float windowWidth, float windowHeight) {
    viewWidth = windowWidth;
    viewHeight = windowHeight;
    camera.aspect = windowWidth / windowHeight;
    camera.UpdateView();
    sceneDirty = true;
}

void PuddingState::ApplyImpulse(Float3 axis, float strength) {
    for (int k = 1; k <= topLayer; ++k) {
        velocities[k] += axis * (strength * (0.32f + 0.68f * k / topLayer));
    }
    compressionVelocity -= 0.46f * strength;
    shearVelocity += 0.33f * strength;
    warpVelocity -= 0.39f * strength;
    shakeTimeLeft = 2.84f;
    ripple = max(ripple, min(1.0f, strength * 0.68f));
}

Float3 TrayState::StepPhysics(float dt) {
    auto acceleration = LimitLength((target - position) * 420 - velocity * 30, 115);
    velocity += acceleration * dt;
    position += velocity * dt;
    return acceleration;
}

void PuddingState::StepPhysics(float dt, Float3 trayAcceleration) {
    float accelerationMagnitude = xx::Length3(trayAcceleration);
    std::array<Float3, layerCount> accelerations;
    for (int k = 1; k <= topLayer; ++k) {
        int above = min(topLayer, k + 1);
        auto offset = offsets[k];
        auto velocity = velocities[k];
        auto acceleration = (offsets[k - 1] + offsets[above] - offset * 2) * 6540;
        acceleration += (velocities[k - 1] + velocities[above] - velocity * 2) * 38 - velocity * 4.4f
                        - trayAcceleration * 0.96f;
        float displacement = xx::Length3(offset);
        if (displacement > 0.245f) {
            acceleration += offset * (-4900 * Square((displacement - 0.245f) / 0.21f));
        }
        accelerations[k] = acceleration;
    }

    // Read all neighboring layers before integrating any velocities.
    for (int k = 1; k <= topLayer; ++k) {
        velocities[k] = LimitLength(velocities[k] + accelerations[k] * dt, 10.2f);
        offsets[k] = LimitLength(offsets[k] + velocities[k] * dt, 0.445f);
    }

    compressionVelocity +=
        dt * (-compression * 505 - compressionVelocity * 6.7f - 0.24f * accelerationMagnitude - pressure * 52);
    compression = Clamp(compression + dt * compressionVelocity, -0.082f, 0.082f);
    shearVelocity += dt * (-shear * 384 - shearVelocity * 6.6f - trayAcceleration.x * 0.23f);
    shear = Clamp(shear + dt * shearVelocity, -0.064f, 0.064f);
    warpVelocity += dt * (-warp * 530 - warpVelocity * 7.8f + trayAcceleration.z * 0.26f);
    warp = Clamp(warp + dt * warpVelocity, -0.064f, 0.064f);
    ripple = Clamp(ripple * std::exp(-dt * 3) + dt * accelerationMagnitude * 0.19f);
}

void Simulation::UpdateGarnishPose() {
    if (garnish.onBite) {
        return;
    }
    auto topOffset = pudding.offsets.back();
    garnish.transform.position = garnishRestPosition + topOffset;
    garnish.transform.position.y +=
        puddingHeight * pudding.compression
        - (xx::Dot3(garnishRestPosition, topOffset) * 0.176f + xx::LengthSquared3(topOffset) * 0.19f);
    garnish.transform.rotation = Rotation::X(-topOffset.z * 0.177f) * Rotation::Z(topOffset.x * 0.177f);
    Float3 pressDelta = garnishRestPosition - pudding.pressPosition;
    garnish.transform.position +=
        pudding.push * (pudding.pressure * std::exp(-xx::LengthSquared3(pressDelta) * 4.5f));
}

bool Simulation::IsBusy() const {
    return spoon.phase == SpoonPhase::Press || spoon.phase == SpoonPhase::Lift || spoon.phase == SpoonPhase::Return;
}

bool Simulation::IsDragging() const {
    return pointer.kind != Drag::None;
}

void Simulation::SetMode(Mode next) {
    mode = next;
    hoverTarget = HoverTarget::None;
    spoon.cutRejected = false;
    if (mode == Mode::Scoop && spoon.phase == SpoonPhase::Idle) {
        spoon.EnterPhase(SpoonPhase::Aim, 0.95f);
    }
    if (mode != Mode::Scoop && spoon.phase == SpoonPhase::Aim) {
        spoon.EnterPhase(SpoonPhase::Idle, 0.9f);
    }
    if (mode != Mode::Scoop && pointer.kind == Drag::DragSpoon) {
        pointer = {};
    }
    reflectionDirty = true;
}

Ray Simulation::PickingRay(float x, float y) const {
    auto forward = xx::Normalize3(camera.lookAt - camera.eye);
    auto right = camera.Right();
    auto vertical = xx::Cross3(right, forward);
    float scale = camera.span / viewHeight;
    auto direction = forward * Camera::distance + right * ((x - viewWidth * 0.5f) * scale)
                     + vertical * ((viewHeight * 0.5f - y) * scale);
    return {camera.eye - tray.position, xx::Normalize3(direction)};
}

std::optional<Hit> Simulation::PickPudding(float x, float y) const {
    return pudding.mesh ? PickingRay(x, y).Intersect(*pudding.mesh) : std::nullopt;
}

bool Simulation::HitsSpoon(float x, float y) const {
    Ray ray = PickingRay(x, y);
    return ray.Intersect(spoonMesh, spoon.pose.ToTransform())
           || (bite.mesh && ray.Intersect(*bite.mesh, bite.transform));
}

void Simulation::KnockTray(float x) {
    Float3 direction = camera.Right() * (x > viewWidth * 0.5f ? -0.83f : 0.83f) - camera.Front() * 0.49f;
    tray.velocity += direction * 3.62f;
    pudding.ApplyImpulse(direction, -2.94f);
}

void Simulation::TriggerPrimaryAction() {
    if (mode == Mode::Scoop) {
        auto hit = PickPudding(viewWidth * 0.55f, viewHeight * 0.43f);
        if (!hit) {
            hit = PickPudding(viewWidth * 0.47f, viewHeight * 0.55f);
        }
        if (hit) {
            BeginScoop(*hit);
        }
    } else {
        KnockTray(0);
    }
}

void Simulation::RotateCamera(int x, int y) {
    camera.target.azimuth += x * 0.115f;
    camera.target.elevation =
        Clamp(camera.target.elevation + y * 0.087f, Camera::minElevation, Camera::maxElevation);
}

void Simulation::SetZoom(float scale) {
    camera.target.zoom = Clamp(scale, Camera::minZoom, Camera::maxZoom);
}

void Simulation::PointerDown(float x, float y, PointerAction input) {
    if (IsBusy() || IsDragging()) {
        return;
    }
    Drag kind = Drag::Shake;
    if (input == PointerAction::Orbit || mode == Mode::Orbit) {
        kind = Drag::Orbit;
    } else {
        // While aiming, the spoon may cover the point the player wants to cut.
        bool onSpoon = HitsSpoon(x, y);
        bool testPudding = onSpoon ? spoon.phase == SpoonPhase::Aim : mode == Mode::Scoop;
        auto point = testPudding ? PickPudding(x, y) : std::nullopt;
        if (onSpoon && !point) {
            SetMode(Mode::Scoop);
            kind = spoon.phase == SpoonPhase::Hold ? Drag::Carry : Drag::DragSpoon;
        } else if (mode == Mode::Scoop && point) {
            BeginScoop(*point, true);
            kind = Drag::Dig;
        } else if (mode == Mode::Scoop && spoon.phase == SpoonPhase::Hold) {
            DismissBite();
            kind = Drag::Dismiss;
        } else if (mode == Mode::Scoop) {
            kind = Drag::DragSpoon;
            spoon.cutRejected = false;
            FreeAim(x, y);
            spoon.followTimeLeft = 0.7f;
        }
    }
    pointer = {kind, x, y, camera.target.azimuth, camera.target.elevation, carry.handOffset};
    hover.reset();
}

void Simulation::PointerMove(float x, float y) {
    if (!IsDragging()) {
        if (!IsBusy()) {
            hover = ScreenPoint{x, y};
        }
        return;
    }
    float dx = x - pointer.x, dy = y - pointer.y;
    float scale =
        max(Camera::defaultSpan / viewHeight, Camera::minHorizontalSpan / viewWidth) / camera.current.zoom;
    if (std::hypot(dx, dy) > 4) {
        pointer.moved = true;
    }
    switch (pointer.kind) {
    case Drag::Shake:
        tray.target = camera.Right() * (0.44f * std::tanh(dx * scale / 0.46f))
                      + camera.Front() * (0.30f * std::tanh(1.17f * dy * scale / 0.33f));
        pudding.shakeTimeLeft = 2.64f;
        break;
    case Drag::Orbit:
        camera.target.azimuth = pointer.startAzimuth - dx * 5.15f / viewWidth;
        camera.target.elevation =
            Clamp(pointer.startElevation + dy * 2.09f / viewHeight, Camera::minElevation, Camera::maxElevation);
        break;
    case Drag::DragSpoon:
        hover = ScreenPoint{x, y};
        break;
    case Drag::Carry: {
        Float3 hand = pointer.initialHand + camera.Right() * (dx * scale * 0.82f) - worldUp * (dy * scale * 0.91f);
        Float3 targetPosition = plan.liftTarget + hand;
        float lateral = Clamp(xx::Dot3(targetPosition, camera.Right()), -2.85f, 2.85f);
        Float3 clampedPosition =
            camera.Right() * lateral + camera.Front() * max(1.21f, xx::Dot3(targetPosition, camera.Front()));
        clampedPosition.y = Clamp(targetPosition.y, abs(lateral) < 1.80f ? 1.68f : 0.28f, 2.37f);
        carry.handOffset = clampedPosition - plan.liftTarget;
        break;
    }
    default:
        break;
    }
}

void Simulation::PointerUp(float x, float y, bool cancelled) {
    switch (pointer.kind) {
    case Drag::Shake:
        if (!pointer.moved && !cancelled) {
            KnockTray(x);
        } else if (pointer.moved || xx::LengthSquared3(tray.target) > 0) {
            pudding.shakeTimeLeft = 2.72f;
        }
        tray.target = {};
        break;
    case Drag::Dig:
        spoon.pressHeld = false;
        break;
    case Drag::DragSpoon:
        if (auto target = cancelled ? std::nullopt : PickPudding(x, y)) {
            BeginScoop(*target);
        } else {
            spoon.aim.reset();
            spoon.followTimeLeft = 0.72f;
        }
        break;
    case Drag::Carry:
        if (!pointer.moved && !cancelled) {
            DismissBite();
        }
        reflectionDirty = true;
        break;
    default:
        break;
    }
    pointer = {};
    hover.reset();
}

void Simulation::CancelInput() {
    if (IsDragging()) {
        PointerUp(0, 0, true);
    }
    hover.reset();
    hoverTarget = HoverTarget::None;
    spoon.pressHeld = false;
    tray.target = {};
}

void Simulation::PointerLeave() {
    hover.reset();
    hoverTarget = HoverTarget::None;
    if (!IsDragging() && spoon.phase == SpoonPhase::Aim) {
        spoon.aim.reset();
        spoon.followTimeLeft = 0.8f;
    }
}

void Simulation::UpdateHover() {
    if (!hover) {
        return;
    }
    auto [x, y] = *hover;
    hover.reset();
    if (spoon.phase == SpoonPhase::Aim) {
        auto hit = PickPudding(x, y);
        hoverTarget = hit ? HoverTarget::Pudding : HoverTarget::Background;
        if (hit) {
            spoon.aim = AimAt(*hit);
        } else if (IsDraggingSpoon()) {
            FreeAim(x, y);
        } else {
            spoon.aim.reset();
        }
        spoon.followTimeLeft = 0.61f;
    } else if (mode != Mode::Orbit) {
        hoverTarget = HitsSpoon(x, y) ? HoverTarget::Spoon : HoverTarget::Background;
    }
}

} // namespace cake
