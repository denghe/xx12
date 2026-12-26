#pragma once

#include "settings.h"
#include "simulation_clock.h"
#include "universe.h"
#include "xx_camera.h"
#include "xx_gamebase.h"

namespace terra_star {

struct ExhaustParams {
    xx::XY nozzle, along, across; // clip-space origin and two axes
    float time, power;
    ExhaustTuning tuning;
};
static_assert(sizeof(ExhaustParams) == 80);

// Map-cell coordinates. Keep subpixel stick motion even far from the origin.
struct Ship {
    static constexpr float speed = 18.f;
    static constexpr double rampSeconds = 2.;
    static constexpr double acceleration = speed / rampSeconds;
    static constexpr double damping = 6.; // per second
    static constexpr double turnDegreesPerSecond = 300;

    xx::XYd position{};
    double heading{}; // clockwise radians from +X
    double forwardSpeed{}; // cells per second
    bool drilling{};
    bool movedThisTick{};
    ShipSettings tuning;

    xx::Shared<xx::Texture> atlas;
    ExhaustParams exhaust{};

    static xx::Shared<xx::Texture> LoadAtlas();
    void Reset();
    void Spawn(Universe& world);
    void TickRotation();
    void PrepareRotation(double fraction);
    double RotationSpeed() const { return tuning.drill.rotationFramesPerSecond * double(spinTicks) / rampTicks; }
    static xx::XY StickInput(xx::XY stick);
    static xx::XY DriveInput(xx::GameBase const& game);
    void Tick(Universe& world, xx::XY input, bool drill, bool enabled = true);
    struct Pose { xx::XYd position; double heading; };
    Pose Interpolate(double fraction) const;
    void PrepareDraw(Universe const& world, xx::Camera const& camera, Pose pose, double fraction);
    void PreparePreview(xx::XY center, xx::XY area, float power, double fraction);
    void Draw() const;

private:
    struct Spark {
        xx::XYd position, velocity;
        float life{}, duration{}, size{};
        float angle{};
    };
    struct SparkDraw {
        xx::XY position, size;
        float angle{}, glowRadius{};
        xx::RGBA8 color, glow;
    };
    struct ContactDraw {
        xx::XY point, bar, trackSize, fillSize;
        float glowRadius;
    };
    static constexpr int rampTicks = int(rampSeconds * SimulationClock::hz);
    Pose previous{};
    int spinTicks{}, hitPhase{}, sparkPhase{};
    double drillFrame{}, frameAdvance{};
    struct Contact { int x, y; xx::XYd point; };
    std::vector<Contact> contacts;
    uint32_t sparkSeed = 0x6d2b79f5u;
    std::vector<Spark> sparks;
    std::vector<SparkDraw> sparkDraws;
    std::vector<ContactDraw> contactDraws;
    xx::UVRect drawFrame{};
    xx::XY drawCenter{};
    float drawAngle{}, drawScale{};

    void SpawnSpark(xx::XYd point, xx::XYd normal, bool destroyed);
    void TickSparks();
    void PrepareExhaust();
};

} // namespace terra_star
