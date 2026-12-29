#include "ship.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace terraex2 {
namespace {

constexpr double dt = 1.0 / SimulationClock::hz;
constexpr double tau = std::numbers::pi_v<double> * 2.0;
constexpr double kHullScale = Ship::BaseLength / 2.70; // maps TerraEx 2.70-cell ship to 4.00-cell (2x4) base

auto const kRigs = [] {
    constexpr std::array<CircleD, 4> baseHull{{
        {{(0.54 - 1.02) * kHullScale, 0.0}, 0.54 * kHullScale},
        {{0.12 * kHullScale, 0.0},          0.47 * kHullScale},
        {{0.78 * kHullScale, 0.0},          0.68 * kHullScale},
        {{1.34 * kHullScale, 0.0},          0.34 * kHullScale}
    }};
    std::array<Ship::Rig, Ship::angles> result{};
    for (int i = 0; i < Ship::angles; ++i) {
        double a = tau * double(i) / double(Ship::angles);
        Vec2d d{std::cos(a), std::sin(a)};
        auto& rig = result[i];
        rig.forward = d;
        for (size_t j = 0; j < baseHull.size(); ++j) {
            auto c = baseHull[j];
            rig.hull[j] = {d * c.center.x, c.radius};
        }
    }
    return result;
}();

inline double TileHash01(int64_t x, int64_t y) {
    uint64_t h = (uint64_t(x) * 0x9E3779B97F4A7C15ULL) ^ (uint64_t(y) * 0xBF58476D1CE4E5B9ULL);
    h ^= h >> 30;
    h *= 0x94D049BB133111EBULL;
    h ^= h >> 31;
    return double(h & 0xFFFFFFu) * (1.0 / 16777216.0);
}

} // namespace

Ship::Rig const& Ship::Pose::BaseRig() const {
    double raw = std::floor(heading * (double(angles) / tau) + 0.5);
    int64_t i = int64_t(raw) % angles;
    if (i < 0) i += angles;
    return kRigs[size_t(i)];
}

int Ship::PhysLod() const {
    double maxR = 0.68 * kHullScale * sizeScale;
    int lod = 0;
    while (lod < Terrain::MaxLod && (maxR / double(int64_t(1) << lod)) > 16.0) ++lod;
    return lod;
}

void Ship::CarveHullClearance(Terrain& world) {
    auto const& rig = pose.BaseRig();
    int lod = PhysLod();
    double pad = (lod > 0 ? 0.90 * double(Terrain::CellSize(lod)) : 0.25) + 0.08 * sizeScale;
    double mainR = rig.hull[2].radius * sizeScale + pad;
    std::array<Terrain::CarveCircle, 4> circles;
    for (size_t i = 0; i < 4; ++i) {
        Vec2d c = pose.position + rig.hull[i].center * sizeScale;
        double r = (i < 3) ? mainR : (rig.hull[i].radius * sizeScale + pad);
        circles[i] = {c.x, c.y, r};
    }
    world.CarveCircles(circles);
}

void Ship::Spawn(Terrain& world) {
    sizeScale = std::clamp(sizeScale, MinSizeScale, MaxSizeScale);
    pose = previous = {{world.homeX, world.homeY}, 0.25};
    speed = 0.0;
    recoilVel = {};
    exhaust = 0.f;
    drillHeat = 0.f;
    shatterShake = 0.f;
    pendingShake = 0.f;
    drillContactPos = pose.position;
    drillAccum = 1.0;
    drilling = false;
    particles.clear();
    particles.reserve(MaxParticles);
    fogParticles.clear();
    fogParticles.reserve(MaxFogParticles);
    pendingGpuFog.clear();
    pendingGpuFog.reserve(1024);
    pendingGpuSolid.clear();
    pendingGpuSolid.reserve(1024);
    gpuParticlesClearPending = true;
    shockRings.clear();
    shockRings.reserve(MaxShockRings);
    impactFlashes.clear();
    impactFlashes.reserve(MaxImpactFlashes);
    damagedTiles.clear();
    damagedTiles.reserve(MaxDamagedTiles);
    lastPhysLod = PhysLod();
    Pose orig = pose;
    if (!Resolve(world, lastPhysLod)) {
        pose = orig;
        CarveHullClearance(world);
        Resolve(world, lastPhysLod);
    }
    previous = pose;
}

void Ship::SetSizeScale(Terrain& world, double newScale) {
    newScale = std::clamp(newScale, MinSizeScale, MaxSizeScale);
    if (std::abs(newScale - sizeScale) < 1e-6) return;
    sizeScale = newScale;
    recoilVel = {};
    damagedTiles.clear();
    lastPhysLod = PhysLod();
    Pose orig = pose;
    if (!Resolve(world, lastPhysLod)) {
        pose = orig;
        CarveHullClearance(world);
        Resolve(world, lastPhysLod);
    }
    previous = pose;
}

void Ship::VfxParams::Clamp() {
    density = std::clamp(density, 0.10f, 3.00f);
    debrisScale = std::clamp(debrisScale, 0.30f, 2.50f);
    burstSpeed = std::clamp(burstSpeed, 0.25f, 2.50f);
    lifeScale = std::clamp(lifeScale, 0.25f, 2.50f);
    fogDensity = std::clamp(fogDensity, 0.00f, 3.00f);
    fogScale = std::clamp(fogScale, 0.30f, 2.50f);
    fogAlpha = std::clamp(fogAlpha, 0.00f, 1.00f);
    fogFrontAlpha = std::clamp(fogFrontAlpha, 0.00f, 1.00f);
    sparkIntensity = std::clamp(sparkIntensity, 0.00f, 3.00f);
    shakeScale = std::clamp(shakeScale, 0.00f, 2.50f);
}

Ship::VfxParams Ship::DefaultVfxParams(VfxStyle style) {
    VfxParams p{};
    switch (style) {
    case VfxStyle::Sandstorm:
        p.fogAlpha = 0.84f;
        p.fogFrontAlpha = 0.26f;
        break;
    case VfxStyle::Molten:
        p.fogAlpha = 0.68f;
        p.fogFrontAlpha = 0.24f;
        break;
    case VfxStyle::Crystal:
        p.fogDensity = 0.80f;
        p.fogAlpha = 0.45f;
        p.fogFrontAlpha = 0.00f;
        break;
    case VfxStyle::Classic:
        p.fogAlpha = 0.52f;
        p.fogFrontAlpha = 0.00f;
        break;
    case VfxStyle::Minimal:
        p.fogDensity = 0.00f;
        p.fogScale = 0.80f;
        p.fogAlpha = 0.35f;
        p.fogFrontAlpha = 0.00f;
        p.shakeScale = 0.00f;
        break;
    default:
        break;
    }
    return p;
}

std::string_view Ship::VfxStyleKey(VfxStyle style) {
    switch (style) {
    case VfxStyle::Sandstorm: return "sandstorm";
    case VfxStyle::Molten:    return "molten";
    case VfxStyle::Crystal:   return "crystal";
    case VfxStyle::Classic:   return "classic";
    case VfxStyle::Minimal:   return "minimal";
    default:                  return "sandstorm";
    }
}

bool Ship::ParseVfxStyle(std::string_view s, VfxStyle& out) {
    if (s == "0" || s == "sandstorm") { out = VfxStyle::Sandstorm; return true; }
    if (s == "1" || s == "molten")    { out = VfxStyle::Molten;    return true; }
    if (s == "2" || s == "crystal")   { out = VfxStyle::Crystal;   return true; }
    if (s == "3" || s == "classic")   { out = VfxStyle::Classic;   return true; }
    if (s == "4" || s == "minimal")   { out = VfxStyle::Minimal;   return true; }
    return false;
}

std::string_view Ship::ParticleModeKey(ParticleMode mode) {
    switch (mode) {
    case ParticleMode::GpuQuarterRt:    return "gpu_rt";
    case ParticleMode::CpuDirect:       return "cpu";
    default:                            return "gpu_rt";
    }
}

bool Ship::ParseParticleMode(std::string_view s, ParticleMode& out) {
    if (s == "0" || s == "gpu_rt" || s == "gpu-rt" || s == "rt")       { out = ParticleMode::GpuQuarterRt;    return true; }
    if (s == "1" || s == "cpu" || s == "cpu_direct" || s == "cpu-direct") { out = ParticleMode::CpuDirect; return true; }
    return false;
}

void Ship::SetUseGpuParticles(bool enabled) {
    if (useGpuParticles == enabled) return;
    useGpuParticles = enabled;
    ClearParticles();
}

void Ship::ClearParticles() {
    particles.clear();
    fogParticles.clear();
    pendingGpuFog.clear();
    pendingGpuSolid.clear();
    gpuParticlesClearPending = true;
}

void Ship::SetSpeedScale(double newSpeedScale) {
    speedScale = std::clamp(newSpeedScale, MinSpeedScale, MaxSpeedScale);
}

void Ship::SetTileHp(int newTileHp) {
    int clamped = std::clamp(newTileHp, MinTileHp, MaxTileHp);
    if (clamped == tileHp) return;
    tileHp = clamped;
    uint16_t maxHp = uint16_t(tileHp);
    for (auto& [k, d] : damagedTiles) {
        if (d.maxHp == 0) {
            d.maxHp = maxHp;
            continue;
        }
        double ratio = std::clamp(double(d.damage) / double(d.maxHp), 0.0, 1.0);
        int scaled = int(std::lround(ratio * double(maxHp)));
        d.damage = uint16_t(std::clamp(scaled, 0, int(maxHp) - 1));
        d.maxHp = maxHp;
    }
}

void Ship::SetVfxStyle(VfxStyle style) {
    if (uint8_t(style) >= uint8_t(VfxStyle::Count)) style = VfxStyle::Sandstorm;
    if (vfxStyle == style) return;
    vfxStyle = style;
    // Clear active shatter particles/rings/flashes so switching styles gives an immediate clean comparison.
    ClearParticles();
    shockRings.clear();
    impactFlashes.clear();
}

Ship::Pose Ship::Interpolate(double fraction) const {
    return {
        previous.position + (pose.position - previous.position) * fraction,
        previous.heading + (pose.heading - previous.heading) * fraction
    };
}

double Ship::Random() {
    rng = 1664525u * rng + 1013904223u;
    return double(rng >> 8) * (1.0 / 16777216.0);
}

void Ship::PushParticle(Particle const& p, bool highPriority) {
    bool isFog = (p.kind == Particle::SandFog || p.kind == Particle::Dust);
    if (useGpuParticles) {
        auto& dst = isFog ? pendingGpuFog : pendingGpuSolid;
        constexpr size_t kMaxPendingPerBatch = 8192;
        if (dst.size() < kMaxPendingPerBatch) {
            dst.push_back({
                p.position,
                float(p.velocity.x), float(p.velocity.y),
                p.rotation, p.rotSpeed,
                float(p.size), float(sizeScale),
                float(p.life), float(std::max(1, p.maxLife)),
                uint8_t(p.kind), p.variant
            });
        }
        return;
    }
    auto& pool = isFog ? fogParticles : particles;
    size_t cap = isFog ? MaxFogParticles : MaxParticles;
    size_t& cursor = isFog ? fogReplaceCursor : replaceCursor;
    if (pool.size() < cap) {
        pool.push_back(p);
        return;
    }
    if (!highPriority) return;
    // Recycle within the particle's own pool so dense debris can never evict long-lived fog clouds (or vice versa).
    size_t idx = cursor++ % pool.size();
    pool[idx] = p;
}

void Ship::Emit(Vec2d p, Vec2d velocity, Particle::Kind kind) {
    bool debris = (kind == Particle::Debris);
    bool dust = (kind == Particle::Dust);
    double spread = (debris ? 6.5 : dust ? 2.4 : 4.1) * sizeScale;
    velocity += Vec2d{Random() - 0.5, Random() - 0.5} * spread;
    double size = (debris ? 0.24 * (0.65 + Random()) :
                   dust ? 0.34 * (0.65 + 0.9 * Random()) :
                   0.11 * (0.5 + 1.1 * Random())) * sizeScale;
    if (kind == Particle::Exhaust) {
        double sc = std::lerp(0.4, 1.0, double(exhaust));
        velocity *= sc;
        size *= sc;
    }
    int maxL = int((debris ? 52.0 : dust ? 42.0 : 34.0) * (0.55 + Random()));
    float rotSpd = debris ? float((Random() - 0.5) * 0.32) : dust ? float((Random() - 0.5) * 0.04) : 0.08f;
    uint8_t var = uint8_t(int(Random() * 4.0) & 3);
    PushParticle({p, velocity, float(Random() * tau), rotSpd, size, maxL, maxL, var, kind}, debris);
}

void Ship::EmitHitVfx(std::span<std::pair<int64_t, int64_t> const> hitTiles, double cellStep, Vec2d dir) {
    if (hitTiles.empty()) return;
    Vec2d side{-dir.y, dir.x};
    double s = sizeScale;
    int n = int(hitTiles.size());
    auto const& vp = ActiveVfxParams();
    double vMul = double(vp.burstSpeed);
    double lMul = double(vp.lifeScale);
    double dMul = double(vp.debrisScale);
    double fMul = double(vp.fogScale);

    auto scaleCount = [](int base, float mul, int cap) -> int {
        if (mul <= 0.001f || base <= 0) return 0;
        return std::clamp(int(std::lround(double(base) * double(mul))), 1, cap);
    };
    auto scaleLife = [&](double base) -> int {
        return std::max(4, int(std::lround(base * lMul)));
    };
    auto pickTile = [&]() -> Vec2d {
        auto [tx, ty] = hitTiles[size_t(Random() * double(n)) % size_t(n)];
        return {(double(tx) + 0.25 + 0.5 * Random()) * cellStep, (double(ty) + 0.25 + 0.5 * Random()) * cellStep};
    };

    bool isSand = (vfxStyle == VfxStyle::Sandstorm);
    bool isMolten = (vfxStyle == VfxStyle::Molten);
    bool isCrystal = (vfxStyle == VfxStyle::Crystal);
    bool isMinimal = (vfxStyle == VfxStyle::Minimal);

    // 1. Grinding sparks spraying backward along the drill tangent.
    int baseSparks = isMolten  ? std::min<int>(26, 10 + n * 2)
                   : isSand    ? std::min<int>(20, 7 + n * 2)
                   : isCrystal ? std::min<int>(18, 6 + n)
                   : isMinimal ? std::min<int>(5, 2 + n / 2)
                               : std::min<int>(14, 5 + n);
    int sparkCount = scaleCount(baseSparks, vp.sparkIntensity, 64);
    for (int i = 0; i < sparkCount; ++i) {
        Vec2d pt = pickTile();
        double fan = (Random() - 0.5) * (isMolten ? 3.0 : isMinimal ? 1.8 : 2.5);
        double spd = ((isMinimal ? 6.5 : 9.5) + (isMinimal ? 9.0 : 15.0) * Random()) * s * vMul;
        Vec2d vel = (-dir * (0.65 + 0.55 * Random()) + side * fan) * (spd * 0.56);
        int life = scaleLife((isMolten ? 18.0 : isMinimal ? 10.0 : 14.0) + (isMinimal ? 10.0 : 18.0) * Random());
        uint8_t var = isCrystal ? uint8_t(Random() < 0.85 ? 1 : 0)
                    : (isMolten || isMinimal) ? 0u
                                              : uint8_t(Random() < 0.20 ? 1 : 0);
        double sz = ((isMinimal ? 0.24 : 0.36) + (isMinimal ? 0.22 : 0.38) * Random()) * s * (0.7 + 0.3 * double(vp.debrisScale));
        PushParticle({pt, vel, float(std::atan2(vel.y, vel.x)), 0.f, sz, life, life, var, Particle::Spark}, true);
    }

    // 2. Style-specific contact spray (gravel grit + billowing sand fog / molten embers / crystal splinters).
    if (isSand) {
        int gritCount = scaleCount(std::min<int>(12, 4 + n), vp.density, 40);
        for (int i = 0; i < gritCount; ++i) {
            Vec2d pt = pickTile();
            Vec2d vel = (-dir * (4.2 + 8.5 * Random()) + side * ((Random() - 0.5) * 11.0)) * (s * vMul);
            int life = scaleLife(32.0 + 28.0 * Random());
            PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.28),
                          (0.75 + 0.70 * Random()) * s * dMul, life, life, uint8_t((i & 1) | 2), Particle::Grit}, true);
        }
    } else if (isMolten) {
        int emberCount = scaleCount(std::min<int>(9, 3 + n), vp.sparkIntensity, 32);
        for (int i = 0; i < emberCount; ++i) {
            Vec2d pt = pickTile();
            Vec2d vel = (-dir * (2.5 + 5.0 * Random()) + side * ((Random() - 0.5) * 6.5)) * (s * vMul);
            int life = scaleLife(28.0 + 26.0 * Random());
            PushParticle({pt, vel, float(Random() * tau), 0.14f, (0.12 + 0.12 * Random()) * s * dMul,
                          life, life, uint8_t(i & 1), Particle::Ember}, true);
        }
    } else if (isCrystal) {
        int shardCount = scaleCount(std::min<int>(7, 2 + n / 2), 0.5f * (vp.density + vp.sparkIntensity), 28);
        for (int i = 0; i < shardCount; ++i) {
            Vec2d pt = pickTile();
            Vec2d vel = (-dir * (4.0 + 7.5 * Random()) + side * ((Random() - 0.5) * 8.5)) * (s * vMul);
            int life = scaleLife(24.0 + 18.0 * Random());
            PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.55),
                          (0.14 + 0.14 * Random()) * s * dMul, life, life, 0, Particle::Shard}, true);
        }
    }

    // Contact SandFog billowing (always active for Sandstorm; also responds if user turns up fogDensity & fogFrontAlpha on other styles).
    if (vp.fogDensity > 0.01f && (isSand || vp.fogFrontAlpha > 0.02f)) {
        int baseFog = isSand ? std::min<int>(10, 4 + n) : std::min<int>(5, 2 + n / 2);
        int fogCount = scaleCount(baseFog, vp.fogDensity, 36);
        for (int i = 0; i < fogCount; ++i) {
            Vec2d pt = pickTile();
            Vec2d vel = (-dir * (2.6 + 6.0 * Random()) + side * ((Random() - 0.5) * 9.5)) * (s * vMul);
            int life = scaleLife(95.0 + 80.0 * Random());
            uint8_t pal = isMolten ? 3u : uint8_t(int(Random() * 3.0) % 3);
            uint8_t front = (vp.fogFrontAlpha > 0.01f && Random() < 0.32) ? 8u : 0u;
            uint8_t var = uint8_t((i & 1) | (pal << 1) | front);
            PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.028),
                          (1.40 + 1.60 * Random()) * s * fMul, life, life, var, Particle::SandFog}, true);
        }
    }

    // 3. Fine stone dust puffs rising from the grinding face.
    if (vp.fogDensity > 0.01f) {
        int baseDust = isSand ? std::min<int>(14, 5 + n) : std::min<int>(6, 2 + n / 2);
        int dustCount = scaleCount(baseDust, vp.fogDensity, 42);
        for (int i = 0; i < dustCount; ++i) {
            Vec2d pt = pickTile();
            Vec2d jitter{(Random() - 0.5) * 0.55 * s, (Random() - 0.5) * 0.55 * s};
            Vec2d vel = (-dir * (1.4 + 2.6 * Random()) + side * ((Random() - 0.5) * 3.8)) * (s * vMul);
            int life = scaleLife((isSand ? 44.0 : 28.0) + 24.0 * Random());
            uint8_t var = uint8_t((i & 1) | (isSand ? 2u : (isMolten ? 4u : 0u)));
            PushParticle({pt + jitter, vel, float(Random() * tau), float((Random() - 0.5) * 0.045),
                          ((isSand ? 0.45 : 0.28) + 0.38 * Random()) * s * fMul, life, life, var, Particle::Dust}, isSand);
        }
    }
}

void Ship::EmitShatterVfx(std::span<std::pair<int64_t, int64_t> const> brokenTiles, double cellStep, Vec2d dir) {
    if (brokenTiles.empty()) return;
    Vec2d side{-dir.y, dir.x};
    double s = sizeScale;
    int n = int(brokenTiles.size());
    auto const& vp = ActiveVfxParams();
    double vMul = double(vp.burstSpeed);
    double lMul = double(vp.lifeScale);
    double dMul = double(vp.debrisScale);
    double fMul = double(vp.fogScale);

    auto scaleCount = [](int base, float mul, int cap) -> int {
        if (mul <= 0.001f || base <= 0) return 0;
        return std::clamp(int(std::lround(double(base) * double(mul))), 1, cap);
    };
    auto scaleLife = [&](double base) -> int {
        return std::max(4, int(std::lround(base * lMul)));
    };
    auto pickTile = [&](bool jitterCell = false) -> Vec2d {
        auto [tx, ty] = brokenTiles[size_t(Random() * double(n)) % size_t(n)];
        double ox = jitterCell ? (0.15 + 0.70 * Random()) : 0.5;
        double oy = jitterCell ? (0.15 + 0.70 * Random()) : 0.5;
        return {(double(tx) + ox) * cellStep, (double(ty) + oy) * cellStep};
    };

    bool isSand = (vfxStyle == VfxStyle::Sandstorm);
    bool isMolten = (vfxStyle == VfxStyle::Molten);
    bool isCrystal = (vfxStyle == VfxStyle::Crystal);
    bool isMinimal = (vfxStyle == VfxStyle::Minimal);

    // Compute centroid of the shattered zone for shockwave & impact flash placement.
    Vec2d centroid{};
    int sampleN = std::min(n, 16);
    for (int i = 0; i < sampleN; ++i) {
        auto [tx, ty] = brokenTiles[size_t(i * n / sampleN)];
        centroid += Vec2d{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
    }
    centroid *= (1.0 / double(sampleN));

    // 1. Faceted tumbling basalt rock chunks (heavy boulders + mid slabs).
    int baseChunks = isSand    ? std::min<int>(64, 22 + n * 6)
                   : isMolten  ? std::min<int>(44, 14 + n * 4)
                   : isCrystal ? std::min<int>(38, 12 + n * 4)
                   : isMinimal ? std::min<int>(12, 4 + n)
                               : std::min<int>(32, 10 + n * 3);
    int chunkBudget = scaleCount(baseChunks, vp.density, 150);
    for (int i = 0; i < chunkBudget; ++i) {
        Vec2d pt = pickTile(true);
        double angle = Random() * tau;
        double burst = ((isMinimal ? 3.0 : 5.5) + (isSand ? 16.5 : isMinimal ? 6.5 : 11.5) * Random()) * s * vMul;
        Vec2d vel{std::cos(angle) * burst, std::sin(angle) * burst};
        vel += (-dir * ((isMinimal ? 2.0 : 3.0) + (isMinimal ? 1.5 : 6.8) * Random())
                + side * ((Random() - 0.5) * (isMinimal ? 3.0 : 9.5))) * (s * vMul);
        bool heavy = !isMinimal && (Random() < (isSand ? 0.42 : 0.38));
        double sz = (heavy ? (0.32 + 0.28 * Random()) : (0.14 + 0.17 * Random())) * s * dMul;
        int life = scaleLife((heavy ? 82.0 : isMinimal ? 36.0 : 58.0) * (0.65 + 0.65 * Random()));
        float rotSpd = float((Random() - 0.5) * (heavy ? 0.26 : 0.48));
        uint8_t var = uint8_t((int(Random() * 4.0) & 3) | (isMolten ? 4u : 0u));
        PushParticle({pt, vel, float(Random() * tau), rotSpd, sz, life, life, var, Particle::Debris}, true);
    }

    // 2. Dense multi-pebble / sand-grit spray clusters (each quad renders ~22 micro-pebbles -> huge visual density).
    if (!isMinimal) {
        int baseGrit = isSand    ? std::min<int>(44, 16 + n * 5)
                     : isCrystal ? std::min<int>(22, 8 + n * 2)
                     : isMolten  ? std::min<int>(18, 6 + n * 2)
                                 : std::min<int>(14, 5 + n);
        int gritBudget = scaleCount(baseGrit, vp.density, 108);
        for (int i = 0; i < gritBudget; ++i) {
            Vec2d pt = pickTile(true);
            double angle = Random() * tau;
            double burst = (6.5 + (isSand ? 18.0 : 13.0) * Random()) * s * vMul;
            Vec2d vel{std::cos(angle) * burst, std::sin(angle) * burst};
            vel += (-dir * (3.5 + 8.5 * Random()) + side * ((Random() - 0.5) * 12.0)) * (s * vMul);
            double sz = (isSand ? (1.05 + 1.25 * Random()) : (0.68 + 0.72 * Random())) * s * dMul;
            int life = scaleLife((isSand ? 74.0 : 46.0) + 46.0 * Random());
            uint8_t tone = isSand ? 2u : isCrystal ? 4u : 0u;
            PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.24),
                          sz, life, life, uint8_t((i & 1) | tone), Particle::Grit}, true);
        }
    }

    // 3. Glinting mineral crystal & molten-edged rock shards.
    if (!isMinimal) {
        int baseShards = isCrystal ? std::min<int>(42, 14 + n * 4)
                       : isMolten  ? std::min<int>(30, 10 + n * 3)
                       : isSand    ? std::min<int>(18, 6 + n * 2)
                                   : std::min<int>(16, 4 + n * 2);
        float shardMul = isCrystal ? (0.5f * (vp.density + vp.sparkIntensity)) : vp.density;
        int shardBudget = scaleCount(baseShards, shardMul, 100);
        for (int i = 0; i < shardBudget; ++i) {
            Vec2d pt = pickTile();
            double angle = Random() * tau;
            double burst = (7.0 + 13.5 * Random()) * s * vMul;
            Vec2d vel{std::cos(angle) * burst, std::sin(angle) * burst};
            vel += (-dir * (3.2 + 5.0 * Random()) + side * ((Random() - 0.5) * 5.8)) * (s * vMul);
            double sz = (isCrystal ? (0.22 + 0.22 * Random()) : (0.18 + 0.18 * Random())) * s * dMul;
            int life = scaleLife(40.0 + 32.0 * Random());
            uint8_t var = isCrystal ? 0u
                        : isMolten  ? 1u
                        : isSand    ? uint8_t(Random() < 0.22 ? 0 : 1)
                                    : uint8_t(Random() < 0.48 ? 0 : 1);
            PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.54),
                          sz, life, life, var, Particle::Shard}, true);
        }
    }

    // 4. Blazing high-velocity spark streaks fanning out from the shattered rock.
    int baseSparks = isMolten  ? std::min<int>(64, 22 + n * 5)
                   : isCrystal ? std::min<int>(48, 16 + n * 4)
                   : isSand    ? std::min<int>(44, 14 + n * 4)
                   : isMinimal ? std::min<int>(10, 4 + n)
                               : std::min<int>(30, 10 + n * 3);
    int sparkBudget = scaleCount(baseSparks, vp.sparkIntensity, 140);
    for (int i = 0; i < sparkBudget; ++i) {
        Vec2d pt = pickTile();
        double fan = (Random() - 0.5) * (isMolten ? 3.8 : isMinimal ? 2.4 : 3.2);
        double spd = ((isMinimal ? 8.0 : 15.0) + (isMinimal ? 10.0 : 24.0) * Random()) * s * vMul;
        Vec2d vel = (-dir * (0.65 + 0.85 * Random()) + side * fan) * (spd * 0.62);
        int life = scaleLife((isMolten ? 22.0 : isMinimal ? 12.0 : 18.0) + (isMinimal ? 12.0 : 24.0) * Random());
        uint8_t var = isCrystal ? uint8_t(Random() < 0.88 ? 1 : 0)
                    : (isMolten || isMinimal) ? 0u
                    : isSand    ? uint8_t(Random() < 0.10 ? 1 : 0)
                                : uint8_t(Random() < 0.20 ? 1 : 0);
        double sz = ((isMinimal ? 0.32 : 0.54) + (isMinimal ? 0.30 : 0.62) * Random()) * s * (0.75 + 0.25 * double(vp.debrisScale));
        PushParticle({pt, vel, float(std::atan2(vel.y, vel.x)), 0.f, sz, life, life, var, Particle::Spark}, true);
    }

    // 5. Incandescent glowing embers drifting from the shatter core.
    if (!isMinimal) {
        int baseEmbers = isMolten  ? std::min<int>(34, 12 + n * 3)
                       : isSand    ? std::min<int>(18, 6 + n * 2)
                       : isCrystal ? std::min<int>(8, 2 + n / 2)
                                   : std::min<int>(12, 3 + n);
        int emberBudget = scaleCount(baseEmbers, vp.sparkIntensity, 80);
        for (int i = 0; i < emberBudget; ++i) {
            Vec2d pt = pickTile();
            double angle = Random() * tau;
            Vec2d vel{std::cos(angle) * (3.2 + 6.5 * Random()) * s * vMul,
                      std::sin(angle) * (3.2 + 6.5 * Random()) * s * vMul};
            vel += -dir * (2.6 * s * vMul);
            int life = scaleLife((isMolten ? 56.0 : 42.0) + 36.0 * Random());
            uint8_t var = uint8_t((i & 1) | (isCrystal ? 2u : 0u));
            PushParticle({pt, vel, float(Random() * tau), 0.12f, (0.13 + 0.13 * Random()) * s * dMul,
                          life, life, var, Particle::Ember}, true);
        }
    }

    // 6. Billowing sky-obscuring SandFog clouds (Sandstorm / Molten, or any style when fogDensity > 0 and fogFrontAlpha > 0).
    if (vp.fogDensity > 0.01f && (isSand || isMolten || vp.fogFrontAlpha > 0.02f)) {
        int baseFog = isSand ? std::min<int>(54, 22 + n * 5)
                    : isMolten ? std::min<int>(20, 8 + n * 2)
                               : std::min<int>(16, 6 + n * 2);
        int fogBudget = scaleCount(baseFog, vp.fogDensity, 130);
        for (int i = 0; i < fogBudget; ++i) {
            Vec2d pt = pickTile(true);
            double angle = Random() * tau;
            bool giantVeil = isSand && (i % 3 == 0);
            double burst = (isSand ? (giantVeil ? (5.0 + 13.0 * Random()) : (3.2 + 9.0 * Random()))
                                   : (2.8 + 6.2 * Random())) * s * vMul;
            Vec2d vel{std::cos(angle) * burst, std::sin(angle) * burst};
            vel += (-dir * ((giantVeil ? 4.5 : 3.0) + 8.0 * Random()) + side * ((Random() - 0.5) * 13.5)) * (s * vMul);
            int life = scaleLife((isSand ? (giantVeil ? 150.0 : 120.0) : 80.0) + (isSand ? 105.0 : 50.0) * Random());
            double sz = (isSand ? (giantVeil ? (2.40 + 2.60 * Random()) : (1.50 + 1.65 * Random()))
                                : (0.95 + 0.90 * Random())) * s * fMul;
            uint8_t pal = isMolten ? 3u : uint8_t(int(Random() * 3.0) % 3);
            uint8_t front = (vp.fogFrontAlpha > 0.01f && Random() < (isSand ? 0.26 : 0.22)) ? 8u : 0u;
            uint8_t var = uint8_t((i & 1) | (pal << 1) | front);
            PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.026),
                          sz, life, life, var, Particle::SandFog}, true);
        }
    }

    // 7. Mid-scale swirling rock-dust clouds expanding around the blast.
    if (vp.fogDensity > 0.01f) {
        int baseDust = isSand ? std::min<int>(24, 8 + n * 2) : std::min<int>(14, 4 + n);
        int dustBudget = scaleCount(baseDust, vp.fogDensity, 64);
        for (int i = 0; i < dustBudget; ++i) {
            Vec2d pt = pickTile();
            double angle = Random() * tau;
            Vec2d vel{std::cos(angle) * (2.2 + 4.4 * Random()) * s * vMul,
                      std::sin(angle) * (2.2 + 4.4 * Random()) * s * vMul};
            vel += -dir * ((2.0 + 3.2 * Random()) * s * vMul);
            int life = scaleLife((isSand ? 56.0 : 42.0) + 34.0 * Random());
            uint8_t tone = isSand ? 2u : isMolten ? 4u : isCrystal ? 0u : (Random() < 0.48 ? 2u : 0u);
            PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.055),
                          ((isSand ? 0.56 : 0.42) + 0.46 * Random()) * s * fMul, life, life,
                          uint8_t((i & 1) | tone), Particle::Dust}, isSand);
        }
    }

    // 8. Expanding shatter shockwave rings.
    if (vp.shakeScale > 0.01f) {
        int baseRings = (isMolten || isCrystal) ? std::min<int>(4, 2 + n / 6) : std::min<int>(3, 1 + n / 6);
        int ringCount = scaleCount(baseRings, std::min(vp.shakeScale, 1.8f), 8);
        for (int i = 0; i < ringCount; ++i) {
            Vec2d pt = (i == 0) ? centroid : pickTile();
            int life = scaleLife(16.0 + 9.0 * Random());
            double r0 = (0.22 + 0.14 * Random()) * s;
            double r1 = ((isSand || isMolten) ? 1.30 : 1.10) * (0.85 + 0.70 * Random()) * s * (0.75 + 0.25 * double(vp.shakeScale));
            uint8_t rKind = isCrystal ? 1u : isMolten ? 0u : uint8_t(i == 1 && Random() < 0.40 ? 1 : 0);
            ShockRing ring{pt, r0, r1, life, life, rKind};
            if (shockRings.size() < MaxShockRings) shockRings.push_back(ring);
            else shockRings[size_t(ticks + i) % shockRings.size()] = ring;
        }
    }

    // 9. Blazing impact flash glows at the break core.
    if (!isMinimal && vp.sparkIntensity > 0.01f) {
        int baseFlashes = isMolten ? std::min<int>(5, 2 + n / 6) : std::min<int>(3, 1 + n / 8);
        int flashCount = scaleCount(baseFlashes, std::min(vp.sparkIntensity, 2.0f), 10);
        for (int i = 0; i < flashCount; ++i) {
            Vec2d pt = (i == 0) ? centroid : pickTile();
            int life = scaleLife((isMolten ? 13.0 : 10.0) + 6.0 * Random());
            uint8_t hot = isCrystal ? 0u : isMolten ? 1u : uint8_t(i == 0 ? 1 : (Random() < 0.75 ? 1 : 0));
            ImpactFlash fl{pt, ((isMolten ? 1.25 : 1.00) + 0.70 * Random()) * s * (0.75 + 0.25 * double(vp.sparkIntensity)), life, life, hot};
            if (impactFlashes.size() < MaxImpactFlashes) impactFlashes.push_back(fl);
            else impactFlashes[size_t(ticks + i) % impactFlashes.size()] = fl;
        }
    }

    // Camera shatter impulse (independent of VFX style so explicit UI shake always works).
    {
        float impulse = 0.55f + std::min(0.45f, float(n) * 0.05f);
        pendingShake = std::min(1.5f, pendingShake + impulse);
    }

    if (vp.shakeScale > 0.01f) {
        float shakeBoost = (isSand ? 0.42f : isMolten ? 0.48f : 0.34f) * vp.shakeScale;
        shatterShake = std::min(1.5f, shatterShake + shakeBoost + std::min(0.35f, float(n) * 0.032f) * vp.shakeScale);
    }
}

double Ship::DrillAdvance(Terrain& world, double step, int lod) const {
    auto const& rig = pose.BaseRig();
    double best = step;
    for (auto const& cutter : rig.Cutters()) {
        Vec2d c = pose.position + cutter.center * sizeScale;
        double r = cutter.radius * sizeScale;
        best = std::min(best, world.SweepCutterDistance(c.x, c.y, r, rig.forward.x, rig.forward.y, best, lod));
        if (best <= 0.0) return 0.0;
    }
    return best;
}

bool Ship::Resolve(Terrain& world, int lod) {
    auto const& hull = pose.BaseRig().hull;
    double cellStep = double(Terrain::CellSize(lod));
    double eps = 0.00003 * sizeScale;
    double pushPad = 0.00002 * sizeScale;

    auto deepestContact = [&] {
        Terrain::Contact deepest{};
        for (auto const& body : hull) {
            Vec2d c = pose.position + body.center * sizeScale;
            double r = body.radius * sizeScale;
            world.FindDeepestContact(c.x, c.y, r, lod, deepest);
        }
        return deepest;
    };

    for (int pass = 0; pass < 10; ++pass) {
        auto deepest = deepestContact();
        if (deepest.depth < eps) return true;
        pose.position.x += deepest.normalX * (deepest.depth + pushPad);
        pose.position.y += deepest.normalY * (deepest.depth + pushPad);
    }
    double residualLimit = std::max(0.02 * sizeScale, 0.25 * cellStep);
    return deepestContact().depth < residualLimit;
}

bool Ship::Drill(Terrain& world) {
    auto const& rig = pose.BaseRig();
    int lod = PhysLod();
    double cellStep = double(Terrain::CellSize(lod));

    // Concentric cutter reach (1.15x physical cutter radius) tested against tile AABBs,
    // so attack geometry matches the visual drill ring at every ship scale (0.1x .. 200x).
    auto cutters = rig.Cutters();
    Vec2d c0 = pose.position + cutters[0].center * sizeScale;
    double r0 = cutters[0].radius * sizeScale;
    Vec2d c1 = pose.position + cutters[1].center * sizeScale;
    double r1 = cutters[1].radius * sizeScale;

    scratchCells.clear();
    world.CollectSolidCells(c0.x, c0.y, r0 * DrillReachScale, lod, scratchCells, 256);
    world.CollectSolidCells(c1.x, c1.y, r1 * DrillReachScale, lod, scratchCells, 256);
    if (scratchCells.empty()) return false;

    std::sort(scratchCells.begin(), scratchCells.end());
    scratchCells.erase(std::unique(scratchCells.begin(), scratchCells.end()), scratchCells.end());

    drillHeat = 1.0f;
    drillContactPos = pose.position + cutters[1].center * sizeScale;

    if (drillRecoil > 0.0) {
        double mass = std::max(0.5, sizeScale);
        double kick = drillRecoil / mass;
        recoilVel.x -= rig.forward.x * kick;
        recoilVel.y -= rig.forward.y * kick;
        double maxRecoilSpd = std::min(120.0, std::max(drillRecoil * 3.0, 12.0));
        double curLenSq = recoilVel.x * recoilVel.x + recoilVel.y * recoilVel.y;
        if (curLenSq > maxRecoilSpd * maxRecoilSpd) {
            recoilVel *= (maxRecoilSpd / std::sqrt(curLenSq));
        }
        if (speed > 0.0) {
            speed = std::max(0.0, speed - kick);
        }
    }

    if (damagedTiles.size() > MaxDamagedTiles) {
        std::vector<std::pair<int, TileKey>> byAge;
        byAge.reserve(damagedTiles.size());
        for (auto const& [k, v] : damagedTiles) {
            byAge.push_back({v.lastHitTick, k});
        }
        size_t keep = MaxDamagedTiles - MaxDamagedTiles / 4;
        size_t drop = byAge.size() - keep;
        std::nth_element(byAge.begin(), byAge.begin() + drop, byAge.end(),
                         [](auto const& a, auto const& b) { return a.first < b.first; });
        for (size_t i = 0; i < drop; ++i) {
            damagedTiles.erase(byAge[i].second);
        }
    }

    uint16_t maxHp = uint16_t(std::clamp(tileHp, MinTileHp, MaxTileHp));
    int baseDmg = std::clamp(drillStrength, MinDrillStrength, MaxDrillStrength);
    scratchClear.clear();
    scratchHit.clear();

    auto distToBox = [](Vec2d c, double bx0, double by0, double step) {
        double nx = std::clamp(c.x, bx0, bx0 + step);
        double ny = std::clamp(c.y, by0, by0 + step);
        return std::hypot(c.x - nx, c.y - ny);
    };

    for (auto [tx, ty] : scratchCells) {
        double bx0 = double(tx) * cellStep;
        double by0 = double(ty) * cellStep;
        double d0 = distToBox(c0, bx0, by0, cellStep) - r0;
        double d1 = distToBox(c1, bx0, by0, cellStep) - r1;
        int dmgStep = (d0 <= r0 * 0.05 || d1 <= r1 * 0.05) ? baseDmg * 2 : baseDmg;

        TileKey key{uint8_t(lod), int32_t(tx), int32_t(ty)};
        auto& entry = damagedTiles[key];
        if (entry.maxHp == 0) {
            entry = {lod, tx, ty, 0, maxHp, ticks, 1.0f};
        } else if (entry.maxHp != maxHp) {
            double ratio = std::clamp(double(entry.damage) / double(entry.maxHp), 0.0, 1.0);
            int scaled = int(std::lround(ratio * double(maxHp)));
            entry.damage = uint16_t(std::clamp(scaled, 0, int(maxHp) - 1));
            entry.maxHp = maxHp;
        }
        entry.lod = lod;
        entry.tx = tx;
        entry.ty = ty;
        entry.maxHp = maxHp;
        entry.lastHitTick = ticks;
        entry.heat = 1.0f;
        int nextDmg = std::min<int>(int(maxHp), int(entry.damage) + dmgStep);
        entry.damage = uint16_t(nextDmg);

        if (nextDmg >= int(maxHp)) {
            scratchClear.push_back({tx, ty});
            damagedTiles.erase(key);
        } else {
            scratchHit.push_back({tx, ty});
        }
    }

    if (!scratchHit.empty()) {
        EmitHitVfx(scratchHit, cellStep, rig.forward);
    }

    if (!scratchClear.empty()) {
        uint64_t cleared = 0;
        if (lod == 0) {
            cleared = world.ClearCells(scratchClear);
        } else {
            scratchCircles.clear();
            scratchCircles.reserve(scratchClear.size());
            for (auto [tx, ty] : scratchClear) {
                double wx = (double(tx) + 0.5) * cellStep;
                double wy = (double(ty) + 0.5) * cellStep;
                // Radius >= 0.74 * cellStep strictly covers all 4 corners of the physLod tile
                // (guaranteeing clean majority-downsample clearing) while leaving organic rocky edges at LOD 0.
                double r = cellStep * (0.74 + 0.11 * TileHash01(tx, ty));
                scratchCircles.push_back({wx, wy, r});
            }
            cleared = world.CarveCircles(scratchCircles);
        }
        if (cleared) {
            mined += cleared;
            EmitShatterVfx(scratchClear, cellStep, rig.forward);
            Resolve(world, lod);
        }
    }
    return true;
}

void Ship::Tick(Terrain& world, Input input) {
    previous = pose;
    ++ticks;
    lastPhysLod = PhysLod();

    drillHeat *= 0.90f;
    if (drillHeat < 0.005f) drillHeat = 0.f;
    shatterShake *= 0.84f;
    if (shatterShake < 0.005f) shatterShake = 0.f;

    // Cool down damaged tiles & prune erased or fully faded tiles so cracks never float over air or pop out.
    int maxCrackAge = CrackTotalTicks();
    for (auto it = damagedTiles.begin(); it != damagedTiles.end(); ) {
        auto& d = it->second;
        d.heat *= 0.93f;
        if (ticks - d.lastHitTick >= maxCrackAge || !world.IsSolidAt(d.lod, d.tx, d.ty)) {
            it = damagedTiles.erase(it);
        } else {
            ++it;
        }
    }

    // O(1) swap-pop particle update across both dedicated pools (solid/sparks and fog/dust).
    double fogGrowMul = double(ActiveVfxParams().fogScale);
    auto tickPool = [&](std::vector<Particle>& pool) {
        for (size_t i = 0; i < pool.size(); ) {
            auto& p = pool[i];
            switch (p.kind) {
            case Particle::Dust: {
                Vec2d swirl{-p.velocity.y, p.velocity.x};
                p.velocity += swirl * ((p.variant & 1) ? -0.045 : 0.045);
                p.size += 0.0085 * sizeScale * fogGrowMul;
                p.velocity *= 0.968;
                break;
            }
            case Particle::SandFog: {
                Vec2d swirl{-p.velocity.y, p.velocity.x};
                p.velocity += swirl * ((p.variant & 1) ? -0.018 : 0.018);
                p.size += 0.044 * sizeScale * fogGrowMul; // billows outward into sweeping sky-obscuring plumes
                p.velocity *= 0.976;
                break;
            }
            case Particle::Grit:
                p.size += 0.009 * sizeScale; // spray cluster disperses naturally as it flies outward
                p.velocity *= 0.975;
                break;
            case Particle::Spark:
                p.velocity *= 0.955;
                p.rotation = float(std::atan2(p.velocity.y, p.velocity.x));
                break;
            case Particle::Debris:
                p.velocity *= 0.980;
                break;
            case Particle::Shard:
                p.velocity *= 0.976;
                break;
            case Particle::Ember: {
                Vec2d swirl{-p.velocity.y, p.velocity.x};
                p.velocity += swirl * ((p.variant & 1) ? 0.06 : -0.06);
                p.velocity *= 0.972;
                break;
            }
            case Particle::Exhaust:
                p.velocity *= 0.982;
                break;
            }
            p.position += p.velocity * dt;
            p.rotation += p.rotSpeed;
            if (--p.life <= 0) {
                pool[i] = pool.back();
                pool.pop_back();
            } else {
                ++i;
            }
        }
    };
    if (!useGpuParticles) {
        tickPool(particles);
        tickPool(fogParticles);
    }

    for (size_t i = 0; i < shockRings.size(); ) {
        auto& r = shockRings[i];
        if (--r.life <= 0) {
            shockRings[i] = shockRings.back();
            shockRings.pop_back();
        } else {
            double t = 1.0 - double(r.life) / double(std::max(1, r.maxLife));
            double eased = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
            r.radius = std::lerp(r.maxRadius * 0.18, r.maxRadius, eased);
            ++i;
        }
    }

    for (size_t i = 0; i < impactFlashes.size(); ) {
        if (--impactFlashes[i].life <= 0) {
            impactFlashes[i] = impactFlashes.back();
            impactFlashes.pop_back();
        } else {
            ++i;
        }
    }

    double spdMul = std::clamp(speedScale, MinSpeedScale, MaxSpeedScale);
    double turnRate = (1.1 * std::numbers::pi_v<double> / std::pow(sizeScale, 0.10))
        * (0.75 + 0.25 * std::min(2.5, spdMul));
    pose.heading += double(input.turn) * turnRate * dt;
    Vec2d dir = pose.Forward();

    double baseMaxFwd = BaseMaxForwardSpeed * sizeScale * spdMul;
    double baseMaxRev = BaseMaxReverseSpeed * sizeScale * spdMul;
    double baseAccel = BaseAccel * sizeScale * std::max(0.5, spdMul);
    double boostMul = input.boost ? BoostSpeedMul : 1.0;
    double maxFwd = baseMaxFwd * boostMul;
    double maxRev = baseMaxRev * boostMul;
    bool overspeed = (speed > baseMaxFwd + 1e-6) || (speed < -baseMaxRev - 1e-6);
    double accel = baseAccel * ((input.boost || overspeed) ? BoostSpeedMul : 1.0);
    double target = double(input.thrust) * (input.thrust < 0.f ? maxRev : maxFwd);
    speed += std::clamp(target - speed, -accel * dt, accel * dt);

    drilling = input.drill || input.thrust > 0.f;
    double rawStep = speed * dt;
    double moveLen = std::hypot(dir.x * rawStep + recoilVel.x * dt, dir.y * rawStep + recoilVel.y * dt);
    double margin = 2.5 * sizeScale;
    double maxSubStep = std::max(0.25 * sizeScale, 0.25 * double(Terrain::CellSize(lastPhysLod)));
    int subSteps = (moveLen > maxSubStep) ? std::clamp(int(std::ceil(moveLen / maxSubStep)), 1, 16) : 1;

    bool resolved = true;
    Pose safePose = previous;
    for (int s = 0; s < subSteps; ++s) {
        double step = rawStep / double(subSteps);
        double stepRecX = recoilVel.x * dt / double(subSteps);
        double stepRecY = recoilVel.y * dt / double(subSteps);
        if (drilling && (input.turn == 0.f || input.boost) && step > 0.0) {
            double clamped = DrillAdvance(world, step, lastPhysLod);
            if (clamped < step) {
                step = clamped;
                speed = clamped * double(subSteps) / dt;
            }
        }
        pose.position.x = std::clamp(pose.position.x + dir.x * step + stepRecX, margin, double(Terrain::MapSize) - margin);
        pose.position.y = std::clamp(pose.position.y + dir.y * step + stepRecY, margin, double(Terrain::MapSize) - margin);
        if (!Resolve(world, lastPhysLod)) {
            resolved = false;
            break;
        }
        safePose = pose;
        if (drilling && (input.turn == 0.f || input.boost) && rawStep > 0.0 && step <= 0.0) {
            break;
        }
    }
    if (!resolved) {
        pose = safePose;
        dir = pose.Forward();
        speed = 0.0;
        recoilVel = {};
    }
    recoilVel *= std::exp(-dt / 0.08);
    if (recoilVel.x * recoilVel.x + recoilVel.y * recoilVel.y < 1e-6) {
        recoilVel = {};
    }

    double rate = std::clamp(drillAttackRate, MinDrillRate, MaxDrillRate);
    if (drillAccum < 1.0) {
        drillAccum = std::min(1.0, drillAccum + rate * dt);
    }
    if (drillAccum >= 1.0 && Drill(world)) {
        drillAccum -= 1.0;
    }

    double travel = Dot(pose.position - previous.position, dir) / dt;
    double forward = std::clamp(travel, 0.0, std::max(0.0, speed));
    exhaust = std::lerp(exhaust, float(std::min(1.0, forward / std::max(baseMaxFwd, 1e-6))), 0.1f);

    Vec2d nozzle = pose.position - dir * NozzleOffset();
    int sparks = int(4.f * exhaust + 0.5f);
    if (sparks) {
        Vec2d side{-dir.y, dir.x};
        for (int i = 0; i < sparks; ++i) {
            double fan = (Random() - 0.5) * 2.0;
            Vec2d velocity = (-dir * (3.8 + 9.5 * Random()) + side * (fan * 7.5)) * sizeScale;
            Emit(nozzle - dir * ((0.07 + 0.40 * double(exhaust) * Random()) * sizeScale), velocity, Particle::Exhaust);
        }
        if (ticks % 3 == 0) {
            Vec2d velocity = (-dir * (2.0 + 3.2 * Random()) + Vec2d{Random() - 0.5, Random() - 0.5} * 2.3) * sizeScale;
            Emit(nozzle, velocity * double(exhaust), Particle::Dust);
        }
    } else if (ticks % 4 == 0) {
        Emit(nozzle, -dir * (2.2 * sizeScale), Particle::Exhaust);
    }
}

} // namespace terraex2
