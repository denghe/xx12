#pragma once

#include "settings.h"
#include "simulation_clock.h"
#include "universe.h"
#include "xx_camera.h"
#include "xx_gamebase.h"
#include <optional>
#include <utility>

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
    // World size scale: the ship, its collision footprint and drill reach are
    // all 1/3 of the original design (linear dimensions).
    static constexpr double shipScale = 1. / 3.;
    static constexpr double designLength = 668.; // stern-to-tip pixels in the source frame
    static constexpr double sternReach = 1. * shipScale; // pivot to stern, in cells
    static constexpr double tipReach = 1.5 * shipScale; // pivot to drill tip, in cells
    static constexpr double lengthInCells = sternReach + tipReach;
    static constexpr double designToCells = lengthInCells / designLength;
    static constexpr double drillRadius = 205; // Miner 07 at the collar, in design units
    // Separate drill physics from mining: the red drill cone is shrunk 2%
    // about its centroid for collision and expanded 2% as the damage zone.
    static constexpr double drillPhysicsScale = .98, drillDamageScale = 1.02;
    static constexpr double drillBaseReach = (309-14)*designToCells - sternReach;
    static constexpr double drillBaseRadius = drillRadius * designToCells;
    static constexpr double drillCentroidReach = (tipReach + 2*drillBaseReach) / 3.;
    static constexpr double physicalTipReach = drillCentroidReach
        + drillPhysicsScale * (tipReach - drillCentroidReach);
    static constexpr double damageTipReach = drillCentroidReach
        + drillDamageScale * (tipReach - drillCentroidReach);
    static constexpr double physicalDrillBaseReach = drillCentroidReach
        + drillPhysicsScale * (drillBaseReach - drillCentroidReach);
    static constexpr double damageDrillBaseReach = drillCentroidReach
        + drillDamageScale * (drillBaseReach - drillCentroidReach);
    static constexpr double physicalDrillBaseRadius = drillBaseRadius * drillPhysicsScale;
    static constexpr double damageDrillBaseRadius = drillBaseRadius * drillDamageScale;
    // Ctrl + wheel runtime scaling: the base ship is the minimum, up to 200x.
    static constexpr double minScale = 1., maxScale = 200.;
    static constexpr double reverseSpeed = speed * .5;
    static constexpr double scrapeSpeed = .8; // cells/s at full tangential input
    static constexpr double reboundHeight = .035 * shipScale; // cells
    static constexpr double wingRestitution = .04; // fraction of the wing's closing speed returned as bounce
    static constexpr double wingDrag = 18.; // per second after losing contact
    static constexpr double ghostSpeedMultiplier = 100.; // Space: ignore terrain collisions and move 100x faster
    static constexpr double ghostVisionMultiplier = 100.;
    // The drill rim is wider than the wings. Use the same design units as the hull.
    static constexpr float visualHeight = float(2 * drillRadius * lengthInCells / designLength) * Universe::tile;
    static constexpr double initialVisionRadius = 60.; // tiles at 1x scale; grows linearly with runtime scale
    static constexpr double spawnSearchRadius = 500.; // cells; beyond this spawn digs the launch area
    // Logic-scale camera bounds that keep the visible hull between 1/50 and
    // 1/4 of the logical viewport height. Larger ships may zoom farther out.
    static constexpr float minScreenFraction = 1.f / 50.f, maxScreenFraction = 1.f / 4.f;
    static std::pair<float, float> ZoomLimits(float viewHeight, double scaleMultiplier = 1.) {
        double s = scaleMultiplier > 1. ? scaleMultiplier : 1.;
        return {viewHeight / (50.f * visualHeight * float(s)), viewHeight / (4.f * visualHeight)};
    }

    xx::XYd position{};
    double heading{}; // clockwise radians from +X
    double scale = 1.; // runtime linear scale: minScale (base) .. maxScale
    double forwardSpeed{}; // signed cells per second along the hull
    double SternReach() const { return sternReach * scale; }
    double TipReach() const { return tipReach * scale; }
    double PhysicalTipReach() const { return physicalTipReach * scale; }
    double DamageTipReach() const { return damageTipReach * scale; }
    double LengthInCells() const { return lengthInCells * scale; }
    double CellsPerPixel() const { return designToCells * scale; }
    double DrillRadiusCells() const { return drillRadius * designToCells * scale; }
    double ReboundHeight() const { return reboundHeight * scale; }
    bool ghostExpandsVision = false; // HUD switch (default off); kept across Reset/Spawn
    double revealedX{}, revealedY{}, revealedRadius = -1.; // last sight circle already published
    double VisionRadius() const {
        return initialVisionRadius * scale * (ghosting && ghostExpandsVision ? ghostVisionMultiplier : 1.);
    }
    bool drilling{};
    bool movedThisTick{};
    bool showCollisionBoxes{}; // debug overlay checkbox
    ShipSettings tuning;

    xx::Shared<xx::Texture> atlas;
    ExhaustParams exhaust{};

    struct Pose { xx::XYd position; double heading; double scale = 1.; };

    static xx::Shared<xx::Texture> LoadAtlas();
    void Reset();
    // With no pose, lands in the nearest empty cell within spawnSearchRadius of
    // the entry point; only when none is close enough does it dig the 4x4 launch
    // area. Rooms always dig and center the hull in the cleared launch area. With
    // a saved pose, restores position/heading/scale without touching terrain.
    void Spawn(Universe& world, std::optional<Pose> pose = {});
    void SetScale(double value, Universe const& world);
    void ScaleByWheel(double steps, Universe const& world);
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
    // ghost: ignore terrain collisions and multiply top speed + acceleration
    // by ghostSpeedMultiplier (100x). Releasing inside solid terrain keeps the
    // collision bypass only until the hull is free again.
    Impact Tick(Universe& world, Input const& input, bool drill, bool enabled = true,
                BrokenTiles* broken = nullptr, bool ghost = false);
    xx::XYd FollowPosition() const { return position - rebound.offset; }
    Pose Interpolate(double fraction) const;
    void PrepareDraw(Universe const& world, xx::Camera const& camera, Pose pose, double fraction);
    void PreparePreview(xx::XY center, xx::XY area, float power, double fraction);
    void Draw(xx::DX12Pipeline& detail, xx::Texture const& noise) const;

private:
    Impact Move(Universe& world, Input const& input, bool drill, bool enabled, BrokenTiles* broken, bool ghost);
    struct Motion {
        double throttle{}, turn{}, limit{speed}; // signed thrust, radians this tick, speed cap
        xx::XYd drive{}; // world-space pressure for scraping
        bool advanceIfBlocked{}; // free a pinned stern if steering alone fails
    };
    Motion TurnAround(Universe const& world, xx::XYd delta, double error, bool ghost = false) const;
    Motion ResolveInput(Universe const& world, Input const& input, bool ghost = false, double speedCap = speed) const;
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
        xx::XY point;
        float glowRadius;
    };
    struct DebugLine { xx::XY a, b; float thickness; xx::RGBA8 color; };
    struct DebugBox { xx::XY center, size; xx::RGBA8 fill, border; };
    struct DebugMarker { xx::XY pos; float size; xx::RGBA8 color; };
    static constexpr int rampTicks = int(rampSeconds * SimulationClock::hz);
    struct Rebound {
        xx::XYd normal{}, offset{};
        int elapsed{}, duration{};
    } rebound;
    Pose previous{};
    bool ghosting{};
    bool escapingTerrain{}; // only after ghost flight or restoring a saved pose
    int spinTicks{}, hitPhase{}, sparkPhase{}, slideTicks{};
    xx::XYd wingVelocity{}; // world-space motion from pushing a wing against terrain
    double drillFrame{}, frameAdvance{};
    struct Contact { int x, y; xx::XYd point; };
    std::vector<Contact> contacts;
    uint32_t sparkSeed = 0x6d2b79f5u;
    std::vector<Spark> sparks;
    std::vector<SparkDraw> sparkDraws;
    std::vector<ContactDraw> contactDraws;
    std::vector<DebugLine> debugLines;
    std::vector<DebugBox> debugBoxes;
    std::vector<DebugMarker> debugMarkers;
    xx::UVRect drawFrame{};
    xx::XY drawCenter{};
    float drawAngle{}, drawScale{};
    struct DetailParams {
        xx::XY clipScale, center, frameOrigin, frameSize, invAtlas;
        float scale, angle, anchorX, outline, grainScale, grainBlend;
    } detailParams{};
    static_assert(sizeof(DetailParams) == 64);

    void SpawnSpark(xx::XYd point, xx::XYd normal, bool destroyed);
    void TickSparks();
    void PrepareVisuals();
};

} // namespace terra_star
