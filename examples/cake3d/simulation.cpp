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

FrameChanges Simulation::Tick(double dt) {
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
    constexpr double dt = updateInterval;
    time += dt;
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

void Simulation::UpdateSettling(double dt) {
    pudding.settleProgress = min(1.0, pudding.settleProgress + dt * (IsBusy() ? 1.65 : 0.224));
    pudding.settle = pow(1 - pudding.settleProgress, 2.1);
}

bool Simulation::UpdateCamera(double dt) {
    if (!camera.ApproachTarget(dt)) {
        return false;
    }
    if (spoon.phase == SpoonPhase::Aim) {
        spoon.followTimeLeft = 0.52;
        spoon.aim.reset();
    }
    return true;
}

void Simulation::UpdatePudding(double dt) {
    for (int i = 0; i < physicsSubsteps; ++i) {
        auto acceleration = tray.StepPhysics(physicsStep);
        pudding.StepPhysics(physicsStep, acceleration);
    }
    UpdateGarnishPose();
    if (pudding.IsShaking()) {
        pudding.shakeTimeLeft = max(0.0, pudding.shakeTimeLeft - dt);
        if (!pudding.IsShaking()) {
            reflectionDirty = true;
        }
    }
}

void Camera::UpdateView() {
    double aspectBlend = Clamp((aspect - 0.65) / 0.85);
    lookAt = {0.036 + 0.041 * aspectBlend, 0.635 - 0.115 * aspectBlend, 0};
    double verticalSpan = defaultSpan + 0.47 * SmoothStep((current.elevation - 0.57) / 0.62);
    span = max(verticalSpan, minHorizontalSpan / aspect) / current.zoom;
    eye = lookAt + (Front() * cos(current.elevation) + worldUp * sin(current.elevation)) * distance;
}

bool Camera::ApproachTarget(double dt) {
    double error = abs(current.azimuth - target.azimuth) + abs(current.elevation - target.elevation)
                   + abs(current.zoom - target.zoom);
    if (error <= 0.00001) {
        return false;
    }
    double blend = 1 - exp(-dt * 21);
    current.azimuth = Lerp(current.azimuth, target.azimuth, blend);
    current.elevation = Lerp(current.elevation, target.elevation, blend);
    current.zoom = Lerp(current.zoom, target.zoom, blend);
    UpdateView();
    return true;
}

void Simulation::Resize(double windowWidth, double windowHeight) {
    viewWidth = windowWidth;
    viewHeight = windowHeight;
    camera.aspect = windowWidth / windowHeight;
    camera.UpdateView();
    sceneDirty = true;
}

void PuddingState::ApplyImpulse(Vec3d axis, double strength) {
    for (int k = 1; k <= topLayer; ++k) {
        velocities[k] += axis * (strength * (0.32 + 0.68 * k / topLayer));
    }
    compressionVelocity -= 0.46 * strength;
    shearVelocity += 0.33 * strength;
    warpVelocity -= 0.39 * strength;
    shakeTimeLeft = 2.84;
    ripple = max(ripple, min(1.0, strength * 0.68));
}

Vec3d TrayState::StepPhysics(double dt) {
    auto acceleration = ((target - position) * 420 - velocity * 30).Limit(115);
    velocity += acceleration * dt;
    position += velocity * dt;
    return acceleration;
}

void PuddingState::StepPhysics(double dt, Vec3d trayAcceleration) {
    double accelerationMagnitude = trayAcceleration.Length();
    std::array<Vec3d, layerCount> accelerations;
    for (int k = 1; k <= topLayer; ++k) {
        int above = min(topLayer, k + 1);
        auto offset = offsets[k];
        auto velocity = velocities[k];
        auto acceleration = (offsets[k - 1] + offsets[above] - offset * 2) * 6540;
        acceleration +=
            (velocities[k - 1] + velocities[above] - velocity * 2) * 38 - velocity * 4.4 - trayAcceleration * 0.96;
        double displacement = offset.Length();
        if (displacement > 0.245) {
            acceleration += offset * (-4900 * Square((displacement - 0.245) / 0.21));
        }
        accelerations[k] = acceleration;
    }

    // Read all neighboring layers before integrating any velocities.
    for (int k = 1; k <= topLayer; ++k) {
        velocities[k] = (velocities[k] + accelerations[k] * dt).Limit(10.2);
        offsets[k] = (offsets[k] + velocities[k] * dt).Limit(0.445);
    }

    compressionVelocity +=
        dt * (-compression * 505 - compressionVelocity * 6.7 - 0.24 * accelerationMagnitude - pressure * 52);
    compression = Clamp(compression + dt * compressionVelocity, -0.082, 0.082);
    shearVelocity += dt * (-shear * 384 - shearVelocity * 6.6 - trayAcceleration.x * 0.23);
    shear = Clamp(shear + dt * shearVelocity, -0.064, 0.064);
    warpVelocity += dt * (-warp * 530 - warpVelocity * 7.8 + trayAcceleration.z * 0.26);
    warp = Clamp(warp + dt * warpVelocity, -0.064, 0.064);
    ripple = Clamp(ripple * exp(-dt * 3) + dt * accelerationMagnitude * 0.19);
}

void Simulation::UpdateGarnishPose() {
    if (garnish.onBite) {
        return;
    }
    auto topOffset = pudding.offsets.back();
    garnish.transform.position = garnishRestPosition + topOffset;
    garnish.transform.position.y +=
        puddingHeight * pudding.compression
        - (garnishRestPosition.Dot(topOffset) * 0.176 + topOffset.Dot(topOffset) * 0.19);
    garnish.transform.rotation = Rotation::X(-topOffset.z * 0.177) * Rotation::Z(topOffset.x * 0.177);
    Vec3d pressDelta = garnishRestPosition - pudding.pressPosition;
    garnish.transform.position += pudding.push * (pudding.pressure * exp(-pressDelta.Dot(pressDelta) * 4.5));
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
        spoon.EnterPhase(SpoonPhase::Aim, 0.95);
    }
    if (mode != Mode::Scoop && spoon.phase == SpoonPhase::Aim) {
        spoon.EnterPhase(SpoonPhase::Idle, 0.9);
    }
    if (mode != Mode::Scoop && pointer.kind == Drag::DragSpoon) {
        pointer = {};
    }
    reflectionDirty = true;
}

Ray Simulation::PickingRay(double x, double y) const {
    auto forward = (camera.lookAt - camera.eye).Unit();
    auto right = camera.Right();
    auto vertical = right.Cross(forward);
    double scale = camera.span / viewHeight;
    auto direction = forward * Camera::distance + right * ((x - viewWidth * 0.5) * scale)
                     + vertical * ((viewHeight * 0.5 - y) * scale);
    return {camera.eye - tray.position, direction.Unit()};
}

std::optional<Hit> Simulation::PickPudding(double x, double y) const {
    return pudding.mesh ? PickingRay(x, y).Intersect(*pudding.mesh) : std::nullopt;
}

bool Simulation::HitsSpoon(double x, double y) const {
    Ray ray = PickingRay(x, y);
    return ray.Intersect(spoonMesh, spoon.pose.ToTransform())
           || (bite.mesh && ray.Intersect(*bite.mesh, bite.transform));
}

void Simulation::KnockTray(double x) {
    Vec3d direction = camera.Right() * (x > viewWidth * 0.5 ? -0.83 : 0.83) - camera.Front() * 0.49;
    tray.velocity += direction * 3.62;
    pudding.ApplyImpulse(direction, -2.94);
}

void Simulation::TriggerPrimaryAction() {
    if (mode == Mode::Scoop) {
        auto hit = PickPudding(viewWidth * 0.55, viewHeight * 0.43);
        if (!hit) {
            hit = PickPudding(viewWidth * 0.47, viewHeight * 0.55);
        }
        if (hit) {
            BeginScoop(*hit);
        }
    } else {
        KnockTray(0);
    }
}

void Simulation::RotateCamera(int x, int y) {
    camera.target.azimuth += x * 0.115;
    camera.target.elevation =
        Clamp(camera.target.elevation + y * 0.087, Camera::minElevation, Camera::maxElevation);
}

void Simulation::SetZoom(double scale) {
    camera.target.zoom = Clamp(scale, Camera::minZoom, Camera::maxZoom);
}

void Simulation::PointerDown(double x, double y, PointerAction input) {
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
            spoon.followTimeLeft = 0.7;
        }
    }
    pointer = {kind, x, y, camera.target.azimuth, camera.target.elevation, carry.handOffset};
    hover.reset();
}

void Simulation::PointerMove(double x, double y) {
    if (!IsDragging()) {
        if (!IsBusy()) {
            hover = ScreenPoint{x, y};
        }
        return;
    }
    double dx = x - pointer.x, dy = y - pointer.y;
    double scale =
        max(Camera::defaultSpan / viewHeight, Camera::minHorizontalSpan / viewWidth) / camera.current.zoom;
    if (std::hypot(dx, dy) > 4) {
        pointer.moved = true;
    }
    switch (pointer.kind) {
    case Drag::Shake:
        tray.target = camera.Right() * (0.44 * tanh(dx * scale / 0.46))
                      + camera.Front() * (0.30 * tanh(1.17 * dy * scale / 0.33));
        pudding.shakeTimeLeft = 2.64;
        break;
    case Drag::Orbit:
        camera.target.azimuth = pointer.startAzimuth - dx * 5.15 / viewWidth;
        camera.target.elevation =
            Clamp(pointer.startElevation + dy * 2.09 / viewHeight, Camera::minElevation, Camera::maxElevation);
        break;
    case Drag::DragSpoon:
        hover = ScreenPoint{x, y};
        break;
    case Drag::Carry: {
        Vec3d hand = pointer.initialHand + camera.Right() * (dx * scale * 0.82) - worldUp * (dy * scale * 0.91);
        Vec3d targetPosition = plan.liftTarget + hand;
        double lateral = Clamp(targetPosition.Dot(camera.Right()), -2.85, 2.85);
        Vec3d clampedPosition =
            camera.Right() * lateral + camera.Front() * max(1.21, targetPosition.Dot(camera.Front()));
        clampedPosition.y = Clamp(targetPosition.y, abs(lateral) < 1.80 ? 1.68 : 0.28, 2.37);
        carry.handOffset = clampedPosition - plan.liftTarget;
        break;
    }
    default:
        break;
    }
}

void Simulation::PointerUp(double x, double y, bool cancelled) {
    switch (pointer.kind) {
    case Drag::Shake:
        if (!pointer.moved && !cancelled) {
            KnockTray(x);
        } else if (pointer.moved || tray.target.Dot(tray.target) > 0) {
            pudding.shakeTimeLeft = 2.72;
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
            spoon.followTimeLeft = 0.72;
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
        spoon.followTimeLeft = 0.8;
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
        spoon.followTimeLeft = 0.61;
    } else if (mode != Mode::Orbit) {
        hoverTarget = HitsSpoon(x, y) ? HoverTarget::Spoon : HoverTarget::Background;
    }
}

} // namespace cake
