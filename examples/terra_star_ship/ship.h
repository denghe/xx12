#pragma once

#include "settings.h"
#include "simulation_clock.h"
#include "universe.h"
#include "xx_camera.h"
#include "xx_gamebase.h"
#include <optional>

namespace terra_star {

struct ExhaustParams {
    xx::XY nozzle, along, across; // clip-space origin and two axes
    float time, power;
    ExhaustTuning tuning;
};
static_assert(sizeof(ExhaustParams) == 80);

// Map-cell coordinates. Keep subpixel motion even far from the origin.
struct Ship {
    static constexpr float speed = 18.f;
    static constexpr double rampSeconds = 2.;
    static constexpr double acceleration = speed / rampSeconds;
    static constexpr double damping = 6.; // per second
    static constexpr double turnDegreesPerSecond = 300;
    static constexpr double tipReach = 1.5; // pivot to drill tip, in cells
    static constexpr double drillRadius = 205; // Miner 07 at the collar, in design units
    static constexpr double reverseSpeed = speed * .5;
    static constexpr double scrapeSpeed = .8; // cells/s at full tangential input
    static constexpr double reboundHeight = .035; // cells
    static constexpr double wingRestitution = .04; // fraction of the wing's closing speed returned as bounce
    static constexpr double wingDrag = 18.; // per second after losing contact

    xx::XYd position{};
    double heading{}; // clockwise radians from +X
    double forwardSpeed{}; // signed cells per second along the hull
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
    struct Input {
        double throttle{}, steering{}; // signed, independent W/S and D/A axes
        std::optional<xx::XYd> target; // desired drill tip position in map cells
    };
    static Input DriveInput(xx::GameBase const& game, std::optional<xx::XYd> target);
    struct Impact {
        double speedLost{};
        bool hit{}, destroyed{};
    };
    Impact Tick(Universe& world, Input const& input, bool drill, bool enabled = true, BrokenTiles* broken = nullptr);
    struct Pose { xx::XYd position; double heading; };
    xx::XYd FollowPosition() const { return position - rebound.offset; }
    Pose Interpolate(double fraction) const;
    void PrepareDraw(Universe const& world, xx::Camera const& camera, Pose pose, double fraction);
    void PreparePreview(xx::XY center, xx::XY area, float power, double fraction);
    void Draw() const;

private:
    struct Motion {
        double throttle{}, turn{}, limit{speed}; // signed thrust, radians this tick, speed cap
        xx::XYd drive{}; // world-space pressure for scraping
        bool advanceIfBlocked{}; // free a pinned stern if steering alone fails
    };
    Motion TurnAround(Universe const& world, xx::XYd delta, double error) const;
    Motion ResolveInput(Universe const& world, Input const& input) const;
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
    struct Rebound {
        xx::XYd normal{}, offset{};
        int elapsed{}, duration{};
    } rebound;
    Pose previous{};
    int spinTicks{}, hitPhase{}, sparkPhase{}, slideTicks{};
    xx::XYd wingVelocity{}; // world-space motion from pushing a wing against terrain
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
