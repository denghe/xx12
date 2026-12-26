#pragma once

#include "geometry.h"
#include "xx_fixed_clock.h"
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string_view>

namespace cake {

class VolumeWorker;
enum class Mode { Shake, Scoop, Orbit };
enum class SpoonPhase { Idle, Aim, Press, Lift, Hold, Return };
enum class Cursor { Grab, Cross, Hand };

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
    static constexpr double minElevation = .208, maxElevation = 1.19;
    static constexpr double minZoom = .72, maxZoom = 1.78;

    struct State {
        double azimuth{}, elevation = .394, zoom = 1;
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
    double ripple{}, shakeTime{};
    double settle = 1, settleProgress{};
    Vec3d pressPosition, push;
    double pressure{};
    std::shared_ptr<Mesh const> mesh;

    void ApplyImpulse(Vec3d axis, double strength);
    void StepPhysics(double dt, Vec3d trayAcceleration);
};

struct SpoonPose {
    Vec3d position{2.435, .051, .535};
    double yaw = -1.052, roll = .105, slant = .046;
    Transform ToTransform() const { return {position, Rotation::Y(yaw) * Rotation::X(roll) * Rotation::Z(slant)}; }
};

struct SpoonState {
    SpoonPose pose;
    SpoonPhase phase = SpoonPhase::Idle;
    double phaseTime{}, followTimeLeft{};
    bool pressHeld{};
    std::optional<SpoonPose> aim;

    void EnterPhase(SpoonPhase next, double followDuration = 0) {
        phase = next;
        phaseTime = 0;
        pressHeld = false;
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
    Transform transform{garnishOrigin};
    bool visible = true, onBite{};
};

struct ScoopAction {
    SpoonPose origin;
    double side{}, yaw{}, startPressure{};
    Vec3d along, center, approach, pressTarget;
    Vec3d liftOrigin, digTarget, liftTarget;
    Vec3d handOffset, followOffset, returnOrigin;
    std::optional<Hit> pendingHit;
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
    Cursor cursor = Cursor::Grab;
    std::wstring_view hint;
    double time{};

    explicit Simulation(Mesh const& spoonMesh);
    ~Simulation();
    Simulation(Simulation const&) = delete;
    Simulation& operator=(Simulation const&) = delete;

    bool TryFinishLoading();
    FrameChanges Tick(double dt);
    void Resize(double width, double height);
    void Reset();

    void SetMode(Mode next);
    void DismissBite();
    void TriggerPrimaryAction();
    void RotateCamera(int x, int y);
    void SetZoom(double scale);

    void PointerDown(double x, double y, bool orbit);
    void PointerMove(double x, double y);
    void PointerUp(double x, double y, bool cancelled = false);
    void PointerLeave();
    void CancelInput();

    bool IsBusy() const;
    bool IsDragging() const;
    Ray PickingRay(double x, double y) const;
    std::optional<Hit> PickPudding(double x, double y) const;
    bool HitsSpoon(double x, double y) const;

  private:
    enum class Drag { None, Shake, Orbit, Dig, DragSpoon, Carry, Dismiss };
    struct PointerState {
        Drag kind{};
        double x{}, y{}, startAzimuth{}, startElevation{};
        Vec3d initialHand;
        bool moved{};
    };

    std::unique_ptr<VolumeWorker> worker;
    std::shared_ptr<Mesh const> original;
    Mesh const& spoonMesh;

    Clock clock;
    double viewWidth = 1, viewHeight = 1;
    double redrawTimeLeft{}, cameraMotionTimeLeft{};
    bool reflectionDirty = true;
    PointerState pointer;
    std::optional<ScreenPoint> hover;
    ScoopAction action;

    bool FixedUpdate();
    bool IsIdle() const;
    void UpdateSettling(double dt);
    void UpdateCamera(double dt);
    void UpdatePudding(double dt);
    void RequestRedraw(double seconds = .3);
    void UpdateHint(std::wstring_view text = {});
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
    void UpdateSpoon(double dt);
    void UpdateAim(double dt);
    void UpdatePress();
    void UpdateLift(double dt);
    void UpdateHold(double dt);
    void UpdateReturn();
};

} // namespace cake
