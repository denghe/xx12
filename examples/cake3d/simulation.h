#pragma once

#include "geometry.h"
#include "xx_fixed_clock.h"
#include <array>
#include <cmath>
#include <memory>
#include <optional>

namespace cake {

class VolumeWorker;
enum class Mode { Shake, Scoop, Orbit };
enum class SpoonPhase { Idle, Aim, Press, Lift, Hold, Return };
enum class HoverTarget { None, Background, Spoon, Pudding };
enum class PointerAction { Primary, Orbit };

struct ScreenPoint {
    double x{}, y{};
};

struct FrameChanges {
    bool redraw{};
    bool refreshReflection{};
};

struct Camera {
    static constexpr double distance = 11.8;
    static constexpr double defaultSpan = 4.97, minHorizontalSpan = 4.78;
    static constexpr double minElevation = 0.208, maxElevation = 1.19;
    static constexpr double minZoom = 0.72, maxZoom = 1.78;

    struct State {
        double azimuth{}, elevation = 0.394, zoom = 1;
    };

    State current, target;
    double aspect = 1, span = defaultSpan;
    Vec3d lookAt, eye;

    Vec3d Front() const { return {sin(current.azimuth), 0, cos(current.azimuth)}; }
    Vec3d Right() const { return {cos(current.azimuth), 0, -sin(current.azimuth)}; }

    void UpdateView();
    bool ApproachTarget(double dt);
};

struct TrayState {
    Vec3d position, velocity, target;

    Vec3d StepPhysics(double dt);
};

struct PuddingState {
    // Layer zero stays on the plate; the other eight drive scene.hlsl's sway array.
    static constexpr int layerCount = 9;
    static constexpr int topLayer = layerCount - 1;
    std::array<Vec3d, layerCount> offsets{}, velocities{};
    double compression{}, compressionVelocity{};
    double shear{}, shearVelocity{};
    double warp{}, warpVelocity{};
    double ripple{}, shakeTimeLeft{};
    double settle = 1, settleProgress{};
    Vec3d pressPosition, push;
    double pressure{};
    std::shared_ptr<Mesh const> mesh;

    bool IsShaking() const { return shakeTimeLeft > 0; }
    bool IsSettling() const { return settleProgress < 1; }
    void ApplyImpulse(Vec3d axis, double strength);
    void StepPhysics(double dt, Vec3d trayAcceleration);
};

struct SpoonPose {
    Vec3d position{2.435, 0.051, 0.535};
    double yaw = -1.052, roll = 0.105, slant = 0.046;

    Transform ToTransform() const { return {position, Rotation::Y(yaw) * Rotation::X(roll) * Rotation::Z(slant)}; }
};

struct SpoonState {
    SpoonPose pose;
    SpoonPhase phase = SpoonPhase::Idle;
    double phaseTime{}, followTimeLeft{};
    bool pressHeld{}, cutRejected{};
    std::optional<SpoonPose> aim;

    void EnterPhase(SpoonPhase next, double followDuration = 0) {
        phase = next;
        phaseTime = 0;
        pressHeld = false;
        cutRejected = false;
        aim.reset();
        // Only Idle and Aim consume this timer. A cut can interrupt either motion.
        followTimeLeft = followDuration;
    }
};

struct BiteState {
    std::shared_ptr<Mesh const> mesh;
    Transform transform;
    Vec3d pivot, jiggle;
    double stretch{};
};

struct GarnishState {
    Transform transform{garnishRestPosition};
    bool visible = true, onBite{};
};

struct ScoopPlan {
    SpoonPose origin;
    double side{}, yaw{};
    Vec3d along, center, approach, pressTarget, liftTarget;
};

struct LiftState {
    Vec3d origin, digTarget;
    double startPressure{};
};

struct CarryState {
    Vec3d handOffset, followOffset;

    bool IsFollowing() const {
        Vec3d delta = handOffset - followOffset;
        return delta.Dot(delta) > 1e-6;
    }
};

struct ReturnState {
    Vec3d origin;
    std::optional<Hit> nextScoop;
};

struct Simulation {
    using Clock = xx::FixedClock<120>;
    static constexpr double updateInterval = Clock::step;
    static constexpr int physicsSubsteps = 2;
    static constexpr double physicsStep = updateInterval / physicsSubsteps;

    Camera camera;
    TrayState tray;
    PuddingState pudding;
    SpoonState spoon;
    BiteState bite;
    GarnishState garnish;

    Mode mode = Mode::Shake;
    HoverTarget hoverTarget{};
    double time{};

    explicit Simulation(Mesh const& spoonMesh);
    ~Simulation();
    Simulation(Simulation const&) = delete;
    Simulation& operator=(Simulation const&) = delete;

    bool TryFinishLoading();
    FrameChanges Tick(double dt);
    void Resize(double windowWidth, double windowHeight);
    void Reset();

    void SetMode(Mode next);
    void DismissBite();
    void TriggerPrimaryAction();
    void RotateCamera(int x, int y);
    void SetZoom(double scale);

    void PointerDown(double x, double y, PointerAction input = PointerAction::Primary);
    void PointerMove(double x, double y);
    void PointerUp(double x, double y, bool cancelled = false);
    void PointerLeave();
    void CancelInput();

    bool IsBusy() const;
    bool IsDragging() const;
    bool IsDraggingSpoon() const { return pointer.kind == Drag::DragSpoon; }
    bool HasQueuedScoop() const { return returning.nextScoop.has_value(); }
    Ray PickingRay(double x, double y) const;
    std::optional<Hit> PickPudding(double x, double y) const;
    bool HitsSpoon(double x, double y) const;

private:
    enum class Drag { None, Shake, Orbit, Dig, DragSpoon, Carry, Dismiss };

    struct PointerState {
        Drag kind{};
        double x{}, y{};
        double startAzimuth{}, startElevation{};
        Vec3d initialHand;
        bool moved{};
    };

    std::unique_ptr<VolumeWorker> worker;
    std::shared_ptr<Mesh const> original;
    Mesh const& spoonMesh;

    Clock clock;
    double viewWidth = 1, viewHeight = 1;
    bool sceneDirty = true;
    bool reflectionDirty = true;
    PointerState pointer;
    std::optional<ScreenPoint> hover;
    ScoopPlan plan;
    LiftState lift;
    CarryState carry;
    ReturnState returning;

    bool FixedUpdate();
    void UpdateSettling(double dt);
    bool UpdateCamera(double dt);
    void UpdatePudding(double dt);
    void UpdateHover();
    void KnockTray(double x);
    void UpdateGarnishPose();

    double ScoopSide(Vec3d position) const;
    Vec3d ScoopDirection(double side) const;
    Vec3d LiftTarget(double side) const;
    SpoonPose AimAt(Hit hit) const;
    SpoonPose GetReadyPose() const;
    void FreeAim(double x, double y);
    void BeginScoop(Hit hit, bool hold = false);
    void BeginReturn(std::optional<Hit> next);
    void TryDetachBite();
    void UpdateBiteTransform();
    bool UpdateSpoon(double dt);
    void UpdateAim(double dt);
    void UpdatePress();
    void UpdateLift(double dt);
    bool UpdateHold(double dt);
    void UpdateReturn();
};

} // namespace cake
