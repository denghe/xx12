#pragma once
#include "terrain.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace terraex2 {

struct Vec2d {
    double x{}, y{};
    Vec2d operator-() const { return {-x, -y}; }
    Vec2d operator+(Vec2d o) const { return {x + o.x, y + o.y}; }
    Vec2d operator-(Vec2d o) const { return {x - o.x, y - o.y}; }
    Vec2d operator*(double s) const { return {x * s, y * s}; }
    Vec2d& operator+=(Vec2d o) { x += o.x; y += o.y; return *this; }
    Vec2d& operator*=(double s) { x *= s; y *= s; return *this; }
};

inline double Dot(Vec2d a, Vec2d b) { return a.x * b.x + a.y * b.y; }

struct CircleD {
    Vec2d center{};
    double radius{};
};

struct SimulationClock {
    static constexpr int hz = 120;
    double fraction{};
    int Advance(double elapsed) {
        fraction += std::clamp(elapsed, 0.0, 0.25) * hz;
        int steps = int(fraction + 1e-9);
        fraction = std::max(0.0, fraction - steps);
        return steps;
    }
};

struct TileKey {
    uint8_t lod{};
    int32_t tx{};
    int32_t ty{};
    bool operator==(TileKey const&) const = default;
};

struct TileKeyHash {
    size_t operator()(TileKey const& k) const noexcept {
        uint64_t h = (uint64_t(k.lod) << 56) ^ (uint64_t(uint32_t(k.tx)) * 0x9E3779B97F4A7C15ULL)
            ^ (uint64_t(uint32_t(k.ty)) * 0xBF58476D1CE4E5B9ULL);
        h ^= h >> 30;
        h *= 0xBF58476D1CE4E5B9ULL;
        h ^= h >> 27;
        return size_t(h);
    }
};

struct Ship {
    static constexpr double MinSizeScale = 1.0;   // 2 x 4 cells
    static constexpr double MaxSizeScale = 200.0; // 400 x 800 cells (Tier 1 max, cutter r <= 202 < 256)
    static constexpr double BaseWidth = 2.0;
    static constexpr double BaseLength = 4.0;
    static constexpr double BaseMinerPixel = BaseLength / 36.0;
    static constexpr double BaseNozzleOffset = 1.02 * (BaseLength / 2.70);
    static constexpr double BaseMaxForwardSpeed = 10.4;
    static constexpr double BaseMaxReverseSpeed = 6.0;
    static constexpr double BaseAccel = 27.0;
    static constexpr int hitInterval = 5;
    static constexpr int angles = 1440;
    static constexpr size_t MaxParticles = 1400;
    static constexpr size_t MaxShockRings = 24;
    static constexpr size_t MaxImpactFlashes = 20;
    static constexpr size_t MaxDamagedTiles = 512;

    struct Rig {
        Vec2d forward{};
        // All four circles are solid; front pair cuts on contact (normalized to sizeScale == 1).
        std::array<CircleD, 4> hull{};
        std::span<CircleD const> Cutters() const { return std::span{hull}.last<2>(); }
    };

    struct Pose {
        Vec2d position{};
        double heading{};
        Rig const& BaseRig() const;
        Vec2d Forward() const { return BaseRig().forward; }
    };

    struct Input {
        float thrust{};
        float turn{};
        bool drill{};
    };

    struct Particle {
        Vec2d position{}, velocity{};
        float rotation{}, rotSpeed{};
        double size{}; // world cells
        int life{}, maxLife{};
        uint8_t variant{};
        enum Kind : uint8_t { Debris, Dust, Exhaust, Spark, Ember, Shard } kind{};
    };

    struct DamagedTile {
        int lod{};
        int64_t tx{}, ty{};
        uint8_t damage{};
        uint8_t maxHp{3};
        int lastHitTick{};
        float heat{}; // 0..1 drill friction heat glow
    };

    struct ShockRing {
        Vec2d position{};
        double radius{}, maxRadius{};
        int life{}, maxLife{};
        uint8_t kind{}; // 0 = fiery shatter wave, 1 = cyan crystal shockwave
    };

    struct ImpactFlash {
        Vec2d position{};
        double radius{};
        int life{}, maxLife{};
        uint8_t hot{}; // 1 = amber/white shatter flash, 0 = cyan spark flash
    };

    Pose pose{}, previous{};
    double sizeScale{1.0};
    double speed{};
    float exhaust{};      // 0..1 forward travel indicator
    float drillHeat{};    // 0..1 active drill-rock friction glow
    float shatterShake{}; // 0..1 subtle decaying screen shake trauma on shatter
    Vec2d drillContactPos{};
    bool drilling{};
    int ticks{};
    uint64_t mined{};
    int lastPhysLod{};
    double lastTickMs{};
    std::vector<Particle> particles;
    std::vector<ShockRing> shockRings;
    std::vector<ImpactFlash> impactFlashes;
    std::unordered_map<TileKey, DamagedTile, TileKeyHash> damagedTiles;

    double WidthCells() const { return BaseWidth * sizeScale; }
    double LengthCells() const { return BaseLength * sizeScale; }
    double NozzleOffset() const { return BaseNozzleOffset * sizeScale; }
    double MinerPixel() const { return BaseMinerPixel * sizeScale; }
    int PhysLod() const;

    void Spawn(Terrain& world);
    void SetSizeScale(Terrain& world, double newScale);
    void Tick(Terrain& world, Input input);
    Pose Interpolate(double fraction) const;

private:
    int cooldown{};
    uint32_t rng{32997u};
    size_t replaceCursor{};
    std::vector<std::pair<int64_t, int64_t>> scratchCells;
    std::vector<std::pair<int64_t, int64_t>> scratchClear;
    std::vector<std::pair<int64_t, int64_t>> scratchHit;
    std::vector<Terrain::CarveCircle> scratchCircles;

    double Random();
    void PushParticle(Particle const& p, bool highPriority);
    void Emit(Vec2d p, Vec2d velocity, Particle::Kind kind);
    void EmitHitVfx(std::span<std::pair<int64_t, int64_t> const> hitTiles, double cellStep, Vec2d dir);
    void EmitShatterVfx(std::span<std::pair<int64_t, int64_t> const> brokenTiles, double cellStep, Vec2d dir);
    void Drill(Terrain& world);
    double DrillAdvance(Terrain& world, double step, int lod) const;
    bool Resolve(Terrain& world, int lod);
    void CarveHullClearance(Terrain& world);
};

} // namespace terraex2
