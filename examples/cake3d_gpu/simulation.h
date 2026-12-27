#pragma once

#include "geometry.h"
#include "xx_fixed_clock.h"
#include <array>
#include <cmath>
#include <optional>

namespace cake {

class GpuVolume;
enum class Mode { Shake, Scoop, Orbit };
enum class SpoonPhase { Idle, Aim, Press, Lift, Hold, Return };
enum class HoverTarget { None, Background, Spoon, Pudding };
enum class PointerAction { Primary, Orbit };

struct ScreenPoint {
    float x{}, y{};
};

struct FrameChanges {
    bool redraw{};
    bool refreshReflection{};
};

struct Camera {
    static constexpr float distance = 11.8f;
    static constexpr float defaultSpan = 4.97f, minHorizontalSpan = 4.78f;
    static constexpr float minElevation = 0.208f, maxElevation = 1.19f;
    static constexpr float minZoom = 0.72f, maxZoom = 1.78f;

    struct State {
        float azimuth{}, elevation = 0.394f, zoom = 1;
    };

    State current, target;
    float aspect = 1, span = defaultSpan;
    Float3 lookAt{}, eye{};

    Float3 Front() const { return {std::sin(current.azimuth), 0, std::cos(current.azimuth)}; }
    Float3 Right() const { return {std::cos(current.azimuth), 0, -std::sin(current.azimuth)}; }

    void UpdateView();
    bool ApproachTarget(float dt);
};

struct TrayState {
    Float3 position{}, velocity{}, target{};

    Float3 StepPhysics(float dt);
};

struct PuddingState {
    // Layer zero stays on the plate; the other eight drive scene.hlsl's sway array.
    static constexpr int layerCount = 9;
    static constexpr int topLayer = layerCount - 1;
    std::array<Float3, layerCount> offsets{}, velocities{};
    float compression{}, compressionVelocity{};
    float shear{}, shearVelocity{};
    float warp{}, warpVelocity{};
    float ripple{}, shakeTimeLeft{};
    float settle = 1, settleProgress{};
    Float3 pressPosition{}, push{};
    float pressure{};

    bool IsShaking() const { return shakeTimeLeft > 0; }
    bool IsSettling() const { return settleProgress < 1; }
    void ApplyImpulse(Float3 axis, float strength);
    void StepPhysics(float dt, Float3 trayAcceleration);
};

struct SpoonPose {
    Float3 position{2.435f, 0.051f, 0.535f};
    float yaw = -1.052f, roll = 0.105f, slant = 0.046f;

    Transform ToTransform() const { return {position, Rotation::Y(yaw) * Rotation::X(roll) * Rotation::Z(slant)}; }
};

struct SpoonState {
    SpoonPose pose;
    SpoonPhase phase = SpoonPhase::Idle;
    float phaseTime{}, followTimeLeft{};
    bool pressHeld{}, cutRejected{};
    std::optional<SpoonPose> aim;

    void EnterPhase(SpoonPhase next, float followDuration = 0) {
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
    bool visible{};
    Transform transform;
    Float3 pivot{}, jiggle{};
    float stretch{};
};

struct GarnishState {
    Transform transform{garnishRestPosition};
    bool visible = true, onBite{};
};

struct ScoopPlan {
    SpoonPose origin;
    float side{}, yaw{};
    Float3 along{}, center{}, approach{}, pressTarget{}, liftTarget{};
};

struct LiftState {
    Float3 origin{}, digTarget{};
    float startPressure{};
};

struct CarryState {
    Float3 handOffset{}, followOffset{};

    bool IsFollowing() const {
        Float3 delta = handOffset - followOffset;
        return xx::LengthSquared3(delta) > 1e-6f;
    }
};

struct ReturnState {
    Float3 origin{};
    std::optional<Hit> nextScoop;
};

struct Simulation {
    using Clock = xx::FixedClock<120, float>;
    static constexpr float updateInterval = Clock::step;
    static constexpr int physicsSubsteps = 2;
    static constexpr float physicsStep = updateInterval / physicsSubsteps;

    Camera camera;
    TrayState tray;
    PuddingState pudding;
    SpoonState spoon;
    BiteState bite;
    GarnishState garnish;

    Mode mode = Mode::Shake;
    HoverTarget hoverTarget{};
    uint64_t ticks{};

    explicit Simulation(GpuVolume& gpu);
    Simulation(Simulation const&) = delete;
    Simulation& operator=(Simulation const&) = delete;

    FrameChanges Tick(float dt);
    void Resize(float windowWidth, float windowHeight);
    void Reset();

    void SetMode(Mode next);
    void DismissBite();
    void TriggerPrimaryAction();
    void RotateCamera(int x, int y);
    void SetZoom(float scale);

    void PointerDown(float x, float y, PointerAction input = PointerAction::Primary);
    void PointerMove(float x, float y);
    void PointerUp(float x, float y, bool cancelled = false);
    void PointerLeave();
    void CancelInput();

    bool IsBusy() const;
    bool IsDragging() const;
    bool IsDraggingSpoon() const { return pointer.kind == Drag::DragSpoon; }
    bool HasQueuedScoop() const { return returning.nextScoop.has_value(); }
    Ray PickingRay(float x, float y) const;

private:
    enum class Drag { None, Shake, Orbit, Dig, DragSpoon, Carry, Dismiss };

    struct PointerState {
        Drag kind{};
        float x{}, y{};
        float startAzimuth{}, startElevation{};
        Float3 initialHand{};
        bool moved{};
    };

    GpuVolume& volume;
    enum class Query { None, Hover, Down, Release, Primary, Fallback };
    Query query{};
    ScreenPoint queryPoint{};
    std::optional<ScreenPoint> deferredMove, deferredUp;
    void StartPick(Query kind, float x, float y);
    void FinishPick();
    void CancelPick();
    void StartDrag(float x, float y, bool onSpoon, std::optional<Hit> hit);

    Clock clock;
    float viewWidth = 1, viewHeight = 1;
    bool sceneDirty = true;
    bool reflectionDirty = true;
    PointerState pointer;
    std::optional<ScreenPoint> hover;
    ScoopPlan plan;
    LiftState lift;
    CarryState carry;
    ReturnState returning;

    bool FixedUpdate();
    void UpdateSettling(float dt);
    bool UpdateCamera(float dt);
    void UpdatePudding(float dt);
    void UpdateHover();
    void KnockTray(float x);
    void UpdateGarnishPose();

    float ScoopSide(Float3 position) const;
    Float3 ScoopDirection(float side) const;
    Float3 LiftTarget(float side) const;
    SpoonPose AimAt(Hit hit) const;
    SpoonPose GetReadyPose() const;
    void FreeAim(float x, float y);
    void BeginScoop(Hit hit, bool hold = false);
    void BeginReturn(std::optional<Hit> next);
    void TryDetachBite();
    void UpdateBiteTransform();
    bool UpdateSpoon(float dt);
    void UpdateAim(float dt);
    void UpdatePress();
    void UpdateLift(float dt);
    bool UpdateHold(float dt);
    void UpdateReturn();
};

} // namespace cake
