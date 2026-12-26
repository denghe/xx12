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
    UpdateHint();
}
Simulation::~Simulation() = default;

bool Simulation::TryFinishLoading() {
    if (original) return true;
    Mesh mesh;
    if (!worker->TryTakeInitial(mesh)) return false;
    original = pudding.mesh = std::make_shared<Mesh>(std::move(mesh));
    RequestRedraw(1.);
    return true;
}

void Simulation::Reset() {
    if (!original) return;
    CancelInput();
    // Queue the reset after any outstanding cut before discarding its future.
    if (pudding.mesh != original || spoon.phase == SpoonPhase::Press) {
        worker->Reset();
    }
    action = {};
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
    reflectionDirty = true;
    RequestRedraw(.7);
}

FrameChanges Simulation::Tick(double dt) {
    FrameChanges changes;
    int ticks = clock.Advance(dt);
    while (ticks-- > 0)
        changes.redraw |= FixedUpdate();

    // Use the final pose after catch-up. A partial frame must leave the request pending.
    if (changes.redraw && reflectionDirty && spoon.phase != SpoonPhase::Press) {
        changes.refreshReflection = true;
        reflectionDirty = false;
    }
    return changes;
}

bool Simulation::IsIdle() const {
    return redrawTimeLeft <= 0 && pudding.shakeTime <= 0 && !IsBusy() && spoon.followTimeLeft <= 0 &&
           cameraMotionTimeLeft <= 0 && pudding.settleProgress >= 1;
}

bool Simulation::FixedUpdate() {
    constexpr double dt = updateInterval;
    time += dt;
    UpdateHover();
    if (IsIdle()) return false;

    UpdateSettling(dt);
    redrawTimeLeft -= dt;
    UpdateCamera(dt);
    if (spoon.phase != SpoonPhase::Idle || spoon.followTimeLeft > 0) UpdateSpoon(dt);
    // The spoon applies pressure and impulses before the two physics steps.
    UpdatePudding(dt);
    return true;
}

void Simulation::UpdateSettling(double dt) {
    if (pudding.settleProgress >= 1) return;
    pudding.settleProgress = min(1., pudding.settleProgress + dt * (IsBusy() ? 1.65 : .224));
    pudding.settle = pow(1 - pudding.settleProgress, 2.1);
}

void Simulation::UpdateCamera(double dt) {
    cameraMotionTimeLeft -= dt;
    if (!camera.ApproachTarget(dt)) return;
    if (spoon.phase == SpoonPhase::Aim) {
        spoon.followTimeLeft = .52;
        spoon.aim.reset();
    }
}

void Simulation::UpdatePudding(double dt) {
    if (pudding.shakeTime <= 0 && !IsBusy() && pointer.kind != Drag::Shake) return;
    for (int i = 0; i < physicsSubsteps; ++i) {
        auto acceleration = tray.StepPhysics(physicsStep);
        pudding.StepPhysics(physicsStep, acceleration);
    }
    UpdateGarnishPose();
    bool wasShaking = pudding.shakeTime > 0;
    pudding.shakeTime -= dt;
    if (wasShaking && pudding.shakeTime <= 0) reflectionDirty = true;
}

void Camera::UpdateView() {
    double a = clamp((aspect - .65) / .85);
    lookAt = {.036 + .041 * a, .635 - .115 * a, 0};
    double verticalSpan = defaultSpan + .47 * smooth((current.elevation - .57) / .62);
    span = max(verticalSpan, minHorizontalSpan / aspect) / current.zoom;
    eye = lookAt + (Front() * cos(current.elevation) + up * sin(current.elevation)) * distance;
}

bool Camera::ApproachTarget(double dt) {
    double error = abs(current.azimuth - target.azimuth) + abs(current.elevation - target.elevation) +
                   abs(current.zoom - target.zoom);
    if (error <= .00001) return false;
    double k = 1 - exp(-dt * 21);
    current.azimuth = mix(current.azimuth, target.azimuth, k);
    current.elevation = mix(current.elevation, target.elevation, k);
    current.zoom = mix(current.zoom, target.zoom, k);
    UpdateView();
    return true;
}

void Simulation::Resize(double w, double h) {
    viewWidth = w;
    viewHeight = h;
    camera.aspect = w / h;
    camera.UpdateView();
    RequestRedraw();
}

void PuddingState::ApplyImpulse(Vec3d axis, double strength) {
    for (int k = 1; k <= topLayer; ++k)
        velocities[k] += axis * (strength * (.32 + .68 * k / topLayer));
    compressionVelocity -= .46 * strength;
    shearVelocity += .33 * strength;
    warpVelocity -= .39 * strength;
    shakeTime = 2.84;
    ripple = max(ripple, min(1., strength * .68));
}

Vec3d TrayState::StepPhysics(double dt) {
    auto acceleration = ((target - position) * 420 - velocity * 30).Limit(115);
    velocity += acceleration * dt;
    position += velocity * dt;
    return acceleration;
}

void PuddingState::StepPhysics(double dt, Vec3d trayAcceleration) {
    double energy = trayAcceleration.Length();
    std::array<Vec3d, layerCount> accelerations;
    for (int k = 1; k <= topLayer; ++k) {
        int t = min(topLayer, k + 1);
        auto p = offsets[k], v = velocities[k];
        auto a = (offsets[k - 1] + offsets[t] - p * 2) * 6540;
        a += (velocities[k - 1] + velocities[t] - v * 2) * 38 - v * 4.4 - trayAcceleration * .96;
        double len = p.Length();
        if (len > .245) a += p * (-4900 * sq((len - .245) / .21));
        accelerations[k] = a;
    }
    for (int k = 1; k <= topLayer; ++k) {
        velocities[k] = (velocities[k] + accelerations[k] * dt).Limit(10.2);
        offsets[k] = (offsets[k] + velocities[k] * dt).Limit(.445);
    }
    compressionVelocity += dt * (-compression * 505 - compressionVelocity * 6.7 - .24 * energy - pressure * 52);
    compression = clamp(compression + dt * compressionVelocity, -.082, .082);
    shearVelocity += dt * (-shear * 384 - shearVelocity * 6.6 - trayAcceleration.x * .23);
    shear = clamp(shear + dt * shearVelocity, -.064, .064);
    warpVelocity += dt * (-warp * 530 - warpVelocity * 7.8 + trayAcceleration.z * .26);
    warp = clamp(warp + dt * warpVelocity, -.064, .064);
    ripple = clamp(ripple * exp(-dt * 3) + dt * energy * .19);
}

void Simulation::UpdateGarnishPose() {
    if (garnish.onBite) return;
    auto h = pudding.offsets.back();
    garnish.transform.position = garnishOrigin + h;
    garnish.transform.position.y += height * pudding.compression - (garnishOrigin.Dot(h) * .176 + h.Dot(h) * .19);
    garnish.transform.rotation = Rotation::X(-h.z * .177) * Rotation::Z(h.x * .177);
    Vec3d d = garnishOrigin - pudding.pressPosition;
    garnish.transform.position += pudding.push * (pudding.pressure * exp(-d.Dot(d) * 4.5));
}

bool Simulation::IsBusy() const {
    return spoon.phase == SpoonPhase::Press || spoon.phase == SpoonPhase::Lift || spoon.phase == SpoonPhase::Return;
}

bool Simulation::IsDragging() const {
    return pointer.kind != Drag::None;
}

void Simulation::RequestRedraw(double seconds) {
    redrawTimeLeft = max(redrawTimeLeft, seconds);
}

void Simulation::UpdateHint(std::wstring_view text) {
    if (!text.empty()) {
        hint = text;
        return;
    }
    switch (mode) {
    case Mode::Shake:
        hint = L"拖动瓷盘或轻点，让布丁晃一晃";
        break;
    case Mode::Scoop:
        hint =
            spoon.phase == SpoonPhase::Hold ? L"拖动银勺看切面，轻点布丁再挖一勺" : L"在布丁上按住，松开挖起一勺";
        break;
    case Mode::Orbit:
        hint = L"拖动旋转视角，滚轮或双指缩放";
        break;
    }
}

void Simulation::SetMode(Mode next) {
    mode = next;
    cursor = mode == Mode::Scoop ? Cursor::Cross : Cursor::Grab;
    if (mode == Mode::Scoop && spoon.phase == SpoonPhase::Idle) spoon.EnterPhase(SpoonPhase::Aim, .95);
    if (mode != Mode::Scoop && spoon.phase == SpoonPhase::Aim) spoon.EnterPhase(SpoonPhase::Idle, .9);
    if (mode != Mode::Scoop && pointer.kind == Drag::DragSpoon) pointer = {};
    UpdateHint();
    reflectionDirty = true;
    RequestRedraw(1.1);
}

Ray Simulation::PickingRay(double x, double y) const {
    auto forward = (camera.lookAt - camera.eye).Unit();
    auto right = camera.Right(), vertical = right.Cross(forward);
    double scale = camera.span / viewHeight;
    auto direction = forward * Camera::distance + right * ((x - viewWidth * .5) * scale) +
                     vertical * ((viewHeight * .5 - y) * scale);
    return {camera.eye - tray.position, direction.Unit()};
}

std::optional<Hit> Simulation::PickPudding(double x, double y) const {
    return pudding.mesh ? PickingRay(x, y).Intersect(*pudding.mesh) : std::nullopt;
}

bool Simulation::HitsSpoon(double x, double y) const {
    Ray r = PickingRay(x, y);
    return r.Intersect(spoonMesh, spoon.pose.ToTransform()) ||
           (bite.mesh && r.Intersect(*bite.mesh, bite.transform));
}

void Simulation::KnockTray(double x) {
    Vec3d v = camera.Right() * (x > viewWidth * .5 ? -.83 : .83) - camera.Front() * .49;
    tray.velocity += v * 3.62;
    pudding.ApplyImpulse(v, -2.94);
    RequestRedraw(2.92);
}

void Simulation::TriggerPrimaryAction() {
    if (mode == Mode::Scoop) {
        auto hit = PickPudding(viewWidth * .55, viewHeight * .43);
        if (!hit) hit = PickPudding(viewWidth * .47, viewHeight * .55);
        if (hit) BeginScoop(*hit);
    } else
        KnockTray(0);
}

void Simulation::RotateCamera(int x, int y) {
    camera.target.azimuth += x * .115;
    camera.target.elevation = clamp(camera.target.elevation + y * .087, Camera::minElevation, Camera::maxElevation);
    cameraMotionTimeLeft = .65;
    RequestRedraw(.68);
}

void Simulation::SetZoom(double scale) {
    camera.target.zoom = clamp(scale, Camera::minZoom, Camera::maxZoom);
    cameraMotionTimeLeft = .55;
    RequestRedraw(.6);
}

void Simulation::PointerDown(double x, double y, bool orbit) {
    if (IsBusy() || IsDragging()) return;
    Drag kind = Drag::Shake;
    if (orbit || mode == Mode::Orbit) {
        kind = Drag::Orbit;
    } else {
        // While aiming, the spoon may cover the point the player wants to cut.
        bool onSpoon = HitsSpoon(x, y);
        bool testPudding = onSpoon ? spoon.phase == SpoonPhase::Aim : mode == Mode::Scoop;
        auto point = testPudding ? PickPudding(x, y) : std::nullopt;
        if (onSpoon && !point) {
            SetMode(Mode::Scoop);
            kind = spoon.phase == SpoonPhase::Hold ? Drag::Carry : Drag::DragSpoon;
            if (kind == Drag::DragSpoon) UpdateHint(L"把银勺拖到布丁上，松开挖取");
        } else if (mode == Mode::Scoop && point) {
            BeginScoop(*point, true);
            kind = Drag::Dig;
        } else if (mode == Mode::Scoop && spoon.phase == SpoonPhase::Hold) {
            DismissBite();
            kind = Drag::Dismiss;
        } else if (mode == Mode::Scoop) {
            kind = Drag::DragSpoon;
            FreeAim(x, y);
            spoon.followTimeLeft = .7;
        }
    }
    pointer = {kind, x, y, camera.target.azimuth, camera.target.elevation, action.handOffset};
    RequestRedraw(1);
    hover.reset();
}

void Simulation::PointerMove(double x, double y) {
    if (!IsDragging()) {
        if (!IsBusy()) hover = ScreenPoint{x, y};
        return;
    }
    double dx = x - pointer.x, dy = y - pointer.y;
    double scale =
        max(Camera::defaultSpan / viewHeight, Camera::minHorizontalSpan / viewWidth) / camera.current.zoom;
    if (std::hypot(dx, dy) > 4) pointer.moved = true;
    switch (pointer.kind) {
    case Drag::Shake:
        tray.target = camera.Right() * (.44 * tanh(dx * scale / .46)) +
                      camera.Front() * (.30 * tanh(1.17 * dy * scale / .33));
        pudding.shakeTime = 2.64;
        break;
    case Drag::Orbit:
        camera.target.azimuth = pointer.startAzimuth - dx * 5.15 / viewWidth;
        camera.target.elevation =
            clamp(pointer.startElevation + dy * 2.09 / viewHeight, Camera::minElevation, Camera::maxElevation);
        cameraMotionTimeLeft = .5;
        break;
    case Drag::DragSpoon:
        hover = ScreenPoint{x, y};
        break;
    case Drag::Carry: {
        Vec3d hand = pointer.initialHand + camera.Right() * (dx * scale * .82) - up * (dy * scale * .91);
        Vec3d at = action.liftTarget + hand;
        double lateral = clamp(at.Dot(camera.Right()), -2.85, 2.85);
        Vec3d p = camera.Right() * lateral + camera.Front() * max(1.21, at.Dot(camera.Front()));
        p.y = clamp(at.y, abs(lateral) < 1.80 ? 1.68 : .28, 2.37);
        action.handOffset = p - action.liftTarget;
        break;
    }
    default:
        break;
    }
    RequestRedraw(.55);
}

void Simulation::PointerUp(double x, double y, bool cancelled) {
    switch (pointer.kind) {
    case Drag::Shake:
        tray.target = {};
        if (!pointer.moved && !cancelled)
            KnockTray(x);
        else
            pudding.shakeTime = 2.72;
        break;
    case Drag::Dig:
        spoon.pressHeld = false;
        break;
    case Drag::DragSpoon:
        if (auto target = cancelled ? std::nullopt : PickPudding(x, y))
            BeginScoop(*target);
        else {
            UpdateHint();
            spoon.aim.reset();
            spoon.followTimeLeft = .72;
        }
        break;
    case Drag::Carry:
        if (!pointer.moved && !cancelled) DismissBite();
        reflectionDirty = true;
        break;
    default:
        break;
    }
    pointer = {};
    hover.reset();
    RequestRedraw(.88);
}

void Simulation::CancelInput() {
    if (IsDragging()) PointerUp(0, 0, true);
    hover.reset();
    spoon.pressHeld = false;
    tray.target = {};
}

void Simulation::PointerLeave() {
    hover.reset();
    if (!IsDragging() && spoon.phase == SpoonPhase::Aim) {
        spoon.aim.reset();
        spoon.followTimeLeft = .8;
        RequestRedraw(.88);
    }
}

void Simulation::UpdateHover() {
    if (!hover) return;
    auto [x, y] = *hover;
    hover.reset();
    if (spoon.phase == SpoonPhase::Aim) {
        auto h = PickPudding(x, y);
        bool drag = pointer.kind == Drag::DragSpoon;
        if (h)
            spoon.aim = AimAt(*h);
        else if (drag)
            FreeAim(x, y);
        else
            spoon.aim.reset();
        spoon.followTimeLeft = .61;
        RequestRedraw(.66);
        cursor = h ? Cursor::Cross : drag ? Cursor::Grab : Cursor::Hand;
    } else if (mode != Mode::Orbit)
        cursor = HitsSpoon(x, y) ? Cursor::Hand : mode == Mode::Scoop ? Cursor::Cross : Cursor::Grab;
}

} // namespace cake
