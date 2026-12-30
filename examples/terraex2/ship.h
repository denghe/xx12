#pragma once
#include "terrain.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>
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
    static constexpr double MinSizeScale = 1.0;    // 1x is the smallest ship
    static constexpr double MaxSizeScale = 140.0;  // 28 x 56 cells
    static constexpr double DefaultSizeScale = MaxSizeScale;
    static constexpr double MinSpeedScale = 0.25;
    static constexpr double MaxSpeedScale = 5.0;
    static constexpr double DefaultSpeedScale = MaxSpeedScale;
    static constexpr double MinTurnSpeedScale = 0.10;
    static constexpr double MaxTurnSpeedScale = 5.0;
    static constexpr double DefaultTurnSpeedScale = 1.0;
    static constexpr double BaseWidth = 0.2;
    static constexpr double BaseLength = 0.4;
    static constexpr double BaseMinerPixel = BaseLength / 36.0;
    static constexpr double BaseNozzleOffset = 1.02 * (BaseLength / 2.70);
    static constexpr double BaseMaxForwardSpeed = 1.04;
    static constexpr double BaseMaxReverseSpeed = 0.6;
    static constexpr double BaseAccel = 2.7;
    static constexpr double BoostSpeedMul = 20.0;
    static constexpr int hitInterval = 5;
    static constexpr double MinDrillRate = 1.0;       // attacks per second
    static constexpr double MaxDrillRate = 120.0;     // up to once per simulation tick
    static constexpr double DefaultDrillRate = 120.0; // once per simulation tick
    static constexpr int MinDrillStrength = 1;
    static constexpr int MaxDrillStrength = 50;
    static constexpr int DefaultDrillStrength = 10;
    static constexpr double MinDrillRecoil = 0.0;
    static constexpr double MaxDrillRecoil = 50.0;
    static constexpr double DefaultDrillRecoil = 0.50;
    static constexpr int MinTileHp = 1;
    static constexpr int MaxTileHp = 100;
    static constexpr int DefaultTileHp = 5;
    static constexpr double MinCrackFadeSeconds = 1.0;
    static constexpr double MaxCrackFadeSeconds = 300.0; // 5 minutes max
    static constexpr double DefaultCrackFadeSeconds = 8.0; // ~4.0s hold + ~4.0s smooth fade-out
    static constexpr double MinFracturePlaySpeed = 0.01;
    static constexpr double MaxFracturePlaySpeed = 2.0;
    static constexpr double DefaultFracturePlaySpeed = 0.50;
    static constexpr int MinFractureShards = 10;
    static constexpr int MaxFractureShards = 500;
    static constexpr int DefaultFractureShards = 15;
    static constexpr double MinFractureFrontRatio = 0.0;
    static constexpr double MaxFractureFrontRatio = 1.0;
    static constexpr double DefaultFractureFrontRatio = 0.50;
    static constexpr double MinFractureShardLifeSeconds = 0.5;
    static constexpr double MaxFractureShardLifeSeconds = 60.0;
    static constexpr double DefaultFractureShardLifeSeconds = 5.0;
    static constexpr double MinFractureShardOpacity = 0.0;
    static constexpr double MaxFractureShardOpacity = 1.0;
    static constexpr double DefaultFractureShardOpacity = 0.66;
    static constexpr double MinFractureShardDrag = 0.0;          // linear flight damping (1/s), 0 = no damping
    static constexpr double MaxFractureShardDrag = 20.0;
    static constexpr double DefaultFractureShardDrag = 0.16;
    static constexpr double DefaultFractureShardSpinDrag = 1.69; // rotational damping at reference linear drag 3.16
    static constexpr int MinFractureTiles = 100;
    static constexpr int MaxFractureTiles = 20000;
    static constexpr int DefaultFractureTiles = 20000;
    static constexpr int FracturePlanCount = 16;
    static constexpr int angles = 1440;
    static constexpr size_t MaxParticles = 6000;
    static constexpr size_t MaxFogParticles = 3000;
    static constexpr size_t MaxShockRings = 256;
    static constexpr size_t MaxImpactFlashes = 256;
    static constexpr size_t MaxDamagedTiles = 4096;

    enum class ParticleMode : uint8_t {
        GpuQuarterRt    = 0, // 组合A: GPU Compute 模拟 + 1/4 离屏雾效 RT
        CpuDirect       = 1, // 原版 CPU 模拟 + 全分辨率直画 (对比基准)
        Count
    };

    static std::string_view ParticleModeKey(ParticleMode mode);
    static bool ParseParticleMode(std::string_view s, ParticleMode& out);

    enum class VfxStyle : uint8_t {
        Sandstorm = 0, // 沙暴漫天: 浓厚遮天沙雾 + 超密集碎石砂砾 + 火花
        Molten    = 1, // 熔岩爆裂: 密集炽热火花 + 余烬 + 熔融碎片 + 火山黑烟
        Crystal   = 2, // 晶石迸溅: 锐利青蓝晶石碎片 + 电光火花 + 冰蓝冲击波
        Classic   = 3, // 经典碎石: 均衡碎石块 + 火花 + 适度尘雾
        Minimal   = 4, // 极简轻量: 少量碎屑与微火花，无烟雾震屏
        Fracture  = 5, // 裂纹崩解: 瓦片被闪电状裂纹切割为多边形碎片并四散炸开+烟尘
        Count
    };

    struct VfxParams {
        float density{1.0f};        // 碎石/碎屑密度倍率 (0.10 .. 3.00)
        float debrisScale{1.0f};    // 碎石/碎片尺寸倍率 (0.30 .. 2.50)
        float burstSpeed{1.0f};     // 飞溅初速倍率     (0.25 .. 2.50)
        float lifeScale{1.0f};      // 特效持续时间倍率 (0.25 .. 2.50)
        float fogDensity{1.0f};     // 浓雾/尘雾数量倍率 (0.00 .. 3.00)
        float fogScale{1.0f};       // 浓雾/尘雾范围倍率 (0.30 .. 2.50)
        float fogAlpha{0.84f};      // 浓雾/尘雾透明度   (0.00 .. 1.00)
        float fogFrontAlpha{0.26f}; // 前景雾遮蔽透明度 (0.00 .. 1.00)
        float sparkIntensity{1.0f}; // 火花/余烬/晶光倍率 (0.00 .. 3.00)
        float shakeScale{1.0f};     // 震屏与冲击波倍率 (0.00 .. 2.50)

        void Clamp();
    };

    static VfxParams DefaultVfxParams(VfxStyle style);
    static std::string_view VfxStyleKey(VfxStyle style);
    static bool ParseVfxStyle(std::string_view s, VfxStyle& out);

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
        bool boost{};
    };

    struct Particle {
        Vec2d position{}, velocity{};
        float rotation{}, rotSpeed{};
        double size{}; // world cells
        float life{};
        int maxLife{};
        uint8_t variant{};
        enum Kind : uint8_t { Debris, Dust, SandFog, Grit, Exhaust, Spark, Ember, Shard } kind{};
        float refScale{1.f}; // world reference at spawn: tile side or ship half-width
    };

    struct PendingGpuParticle {
        Vec2d position{};
        float vx{}, vy{};
        float rotation{}, rotSpeed{};
        float size{}, sizeScale{};
        float life{}, maxLife{};
        uint8_t kind{}, variant{};
    };

    struct DamagedTile {
        int lod{};
        int64_t tx{}, ty{};
        uint16_t damage{};
        uint16_t maxHp{5};
        int lastHitTick{};
        float heat{}; // 0..1 drill friction heat glow
    };

    struct ShockRing {
        Vec2d position{};
        double radius{}, maxRadius{};
        float life{};
        int maxLife{};
        uint8_t kind{}; // 0 = fiery shatter wave, 1 = cyan crystal shockwave
    };

    struct ImpactFlash {
        Vec2d position{};
        double radius{};
        float life{};
        int maxLife{};
        uint8_t hot{}; // 1 = amber/white shatter flash, 0 = cyan spark flash
    };

    struct TileFracture {
        int lod{};
        int64_t tx{}, ty{};
        double cellStep{1.0};
        float age{};          // elapsed ticks (advances by vfxMul each tick)
        int maxLife{};        // total lifetime ticks
        float heat{1.0f};     // brief electric/hot fracture seam glow
        float impactDx{};     // drill push direction x
        float impactDy{};     // drill push direction y
        float burstScale{1.f};
        float seedPhase{};    // deterministic per-tile variation
        uint16_t planIndex{}; // 0 .. FracturePlanCount - 1
        uint8_t baseR{196}, baseG{210}, baseB{232};
        bool colorReady{};
    };

    Pose pose{}, previous{};
    double sizeScale{DefaultSizeScale};
    double speedScale{DefaultSpeedScale};
    double turnSpeedMinScale{DefaultTurnSpeedScale}; // turn rate multiplier at MinSizeScale
    double turnSpeedMaxScale{DefaultTurnSpeedScale}; // turn rate multiplier at MaxSizeScale
    double drillAttackRate{DefaultDrillRate};
    int drillStrength{DefaultDrillStrength};
    double drillRecoil{DefaultDrillRecoil};
    int tileHp{DefaultTileHp};
    double crackFadeMaxSeconds{DefaultCrackFadeSeconds};
    double fracturePlaySpeed{DefaultFracturePlaySpeed};
    int fractureShardCount{DefaultFractureShards};
    int fractureMaxTiles{DefaultFractureTiles};
    double fractureFrontRatio{DefaultFractureFrontRatio};
    double fractureShardLifeSeconds{DefaultFractureShardLifeSeconds};
    double fractureShardOpacity{DefaultFractureShardOpacity};
    double fractureShardDrag{DefaultFractureShardDrag};
    bool shockRingsEnabled{false};
    VfxStyle vfxStyle{VfxStyle::Fracture};
    std::array<VfxParams, size_t(VfxStyle::Count)> vfxParams{
        DefaultVfxParams(VfxStyle::Sandstorm),
        DefaultVfxParams(VfxStyle::Molten),
        DefaultVfxParams(VfxStyle::Crystal),
        DefaultVfxParams(VfxStyle::Classic),
        DefaultVfxParams(VfxStyle::Minimal),
        DefaultVfxParams(VfxStyle::Fracture)
    };
    double speed{};
    Vec2d recoilVel{};    // damped backward kickback velocity (world cells/sec) on tile hit
    float exhaust{};      // 0..1 forward travel indicator
    float drillHeat{};    // 0..1 active drill-rock friction glow
    float shatterShake{}; // 0..1 subtle decaying screen shake trauma on shatter
    float pendingShake{}; // hit or shatter impulse consumed after each physics tick
    Vec2d drillContactPos{};
    bool drilling{};
    int ticks{};
    uint64_t mined{};
    int lastPhysLod{};
    double lastTickMs{};
    std::vector<Particle> particles;
    std::vector<Particle> fogParticles;
    std::vector<PendingGpuParticle> pendingGpuFog;
    std::vector<PendingGpuParticle> pendingGpuSolid;
    bool useGpuParticles{true};
    bool gpuParticlesClearPending{};
    std::vector<ShockRing> shockRings;
    std::vector<ImpactFlash> impactFlashes;
    std::vector<TileFracture> tileFractures;
    std::unordered_map<TileKey, DamagedTile, TileKeyHash> damagedTiles;

    double WidthCells() const { return BaseWidth * sizeScale; }
    double HalfWidthCells() const { return WidthCells() * 0.5; }
    double LengthCells() const { return BaseLength * sizeScale; }
    double NozzleOffset() const { return BaseNozzleOffset * sizeScale; }
    double MinerPixel() const { return BaseMinerPixel * sizeScale; }
    int CrackTotalTicks() const {
        double secs = std::clamp(crackFadeMaxSeconds, MinCrackFadeSeconds, MaxCrackFadeSeconds);
        return std::max(2, int(std::lround(secs * SimulationClock::hz)));
    }
    int CrackHoldTicks() const { return CrackTotalTicks() / 2; }
    int CrackFadeTicks() const { return std::max(1, CrackTotalTicks() - CrackHoldTicks()); }
    static constexpr double DrillReachScale = 1.15; // large cutter (0.68 hull unit) attack ring = 1.15x its radius
    // Shared outward expansion for every cutter: the small head cutter ring extends by the same
    // absolute radius as the large cutter ring instead of a smaller proportional amount.
    static constexpr double DrillReachMargin = (DrillReachScale - 1.0) * 0.68 * BaseLength / 2.70;
    int PhysLod() const;

    VfxParams& ActiveVfxParams() { return vfxParams[size_t(vfxStyle) % size_t(VfxStyle::Count)]; }
    VfxParams const& ActiveVfxParams() const { return vfxParams[size_t(vfxStyle) % size_t(VfxStyle::Count)]; }
    void ResetActiveVfxParams() { ActiveVfxParams() = DefaultVfxParams(vfxStyle); }
    void SetUseGpuParticles(bool enabled);
    void ClearParticles();
    float TakePendingShake() { float v = pendingShake; pendingShake = 0.f; return v; }
    void Spawn(Terrain& world);
    void SetSizeScale(Terrain& world, double newScale);
    void SetSpeedScale(double newSpeedScale);
    void SetTurnSpeedScales(double minScale, double maxScale);
    double TurnSpeedScaleForSize(double sz) const;
    void SetTileHp(int newTileHp);
    void SetVfxStyle(VfxStyle style);
    void SetShockRingsEnabled(bool enabled);
    void Tick(Terrain& world, Input input);
    Pose Interpolate(double fraction) const;

private:
    double drillAccum{1.0};
    uint32_t rng{32997u};
    size_t replaceCursor{};
    size_t fogReplaceCursor{};
    std::vector<std::pair<int64_t, int64_t>> scratchCells;
    std::vector<std::pair<int64_t, int64_t>> scratchClear;
    std::vector<std::pair<int64_t, int64_t>> scratchHit;
    std::vector<Terrain::CarveCircle> scratchCircles;

    double Random();
    void PushParticle(Particle const& p, bool highPriority, double refScale);
    void Emit(Vec2d p, Vec2d velocity, Particle::Kind kind);
    void EmitHitVfx(std::span<std::pair<int64_t, int64_t> const> hitTiles, double cellStep, Vec2d dir);
    void EmitShatterVfx(std::span<std::pair<int64_t, int64_t> const> brokenTiles, double cellStep, Vec2d dir);
    void EmitFractureTile(int lod, int64_t tx, int64_t ty, double cellStep, Vec2d dir);
    bool Drill(Terrain& world);
    double DrillAdvance(Terrain& world, double step, int lod) const;
    bool Resolve(Terrain& world, int lod);
    void CarveHullClearance(Terrain& world);
};

} // namespace terraex2
