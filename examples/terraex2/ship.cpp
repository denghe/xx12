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
    exhaust = 0.f;
    drillHeat = 0.f;
    shatterShake = 0.f;
    drillContactPos = pose.position;
    cooldown = 0;
    drilling = false;
    particles.clear();
    particles.reserve(MaxParticles);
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
    if (particles.size() < MaxParticles) {
        particles.push_back(p);
        return;
    }
    if (!highPriority) return;
    // Recycle an existing slot so dramatic shatter bursts stay dense at zero extra memory/CPU cost.
    size_t idx = replaceCursor++ % particles.size();
    particles[idx] = p;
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

    // Grinding sparks spraying backward along the drill bit rotation tangent.
    int sparkCount = std::min<int>(14, 5 + int(hitTiles.size()));
    for (int i = 0; i < sparkCount; ++i) {
        auto [tx, ty] = hitTiles[size_t(Random() * double(hitTiles.size())) % hitTiles.size()];
        Vec2d pt{(double(tx) + 0.25 + 0.5 * Random()) * cellStep, (double(ty) + 0.25 + 0.5 * Random()) * cellStep};
        double fan = (Random() - 0.5) * 2.4;
        double spd = (8.5 + 13.5 * Random()) * s;
        Vec2d vel = (-dir * (0.65 + 0.5 * Random()) + side * fan) * (spd * 0.55);
        int life = int((14.0 + 18.0 * Random()));
        PushParticle({pt, vel, float(std::atan2(vel.y, vel.x)), 0.f, (0.34 + 0.35 * Random()) * s,
                      life, life, uint8_t(Random() < 0.22 ? 1 : 0), Particle::Spark}, true);
    }

    // Fine stone dust puffs rising from the grinding face.
    int dustCount = std::min<int>(6, 2 + int(hitTiles.size()) / 2);
    for (int i = 0; i < dustCount; ++i) {
        auto [tx, ty] = hitTiles[size_t(Random() * double(hitTiles.size())) % hitTiles.size()];
        Vec2d pt{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
        Vec2d jitter{(Random() - 0.5) * 0.5 * s, (Random() - 0.5) * 0.5 * s};
        Vec2d vel = (-dir * (1.2 + 2.0 * Random()) + side * ((Random() - 0.5) * 3.0)) * s;
        int life = int(28.0 + 22.0 * Random());
        PushParticle({pt + jitter, vel, float(Random() * tau), float((Random() - 0.5) * 0.045),
                      (0.28 + 0.30 * Random()) * s, life, life, uint8_t(i & 1), Particle::Dust}, false);
    }
}

void Ship::EmitShatterVfx(std::span<std::pair<int64_t, int64_t> const> brokenTiles, double cellStep, Vec2d dir) {
    if (brokenTiles.empty()) return;
    Vec2d side{-dir.y, dir.x};
    double s = sizeScale;
    int n = int(brokenTiles.size());

    // Compute centroid of the shattered zone for shockwave & impact flash placement.
    Vec2d centroid{};
    int sampleN = std::min(n, 16);
    for (int i = 0; i < sampleN; ++i) {
        auto [tx, ty] = brokenTiles[size_t(i * n / sampleN)];
        centroid += Vec2d{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
    }
    centroid *= (1.0 / double(sampleN));

    // 1. Faceted tumbling basalt rock chunks (heavy boulders + mid slabs).
    int chunkBudget = std::min<int>(28, 8 + n * 3);
    for (int i = 0; i < chunkBudget; ++i) {
        auto [tx, ty] = brokenTiles[size_t(Random() * double(n)) % size_t(n)];
        Vec2d pt{(double(tx) + 0.2 + 0.6 * Random()) * cellStep, (double(ty) + 0.2 + 0.6 * Random()) * cellStep};
        double angle = Random() * tau;
        double burst = (4.5 + 10.5 * Random()) * s;
        Vec2d vel{std::cos(angle) * burst, std::sin(angle) * burst};
        vel += (-dir * (2.6 + 4.8 * Random()) + side * ((Random() - 0.5) * 6.5)) * s;
        bool heavy = (Random() < 0.40);
        double sz = (heavy ? (0.30 + 0.24 * Random()) : (0.15 + 0.16 * Random())) * s;
        int life = int((heavy ? 64.0 : 48.0) * (0.65 + 0.65 * Random()));
        float rotSpd = float((Random() - 0.5) * (heavy ? 0.26 : 0.46));
        uint8_t var = uint8_t(int(Random() * 4.0) & 3);
        PushParticle({pt, vel, float(Random() * tau), rotSpd, sz, life, life, var, Particle::Debris}, true);
    }

    // 2. Glinting mineral crystal & molten-edged rock shards.
    int shardBudget = std::min<int>(16, 4 + n * 2);
    for (int i = 0; i < shardBudget; ++i) {
        auto [tx, ty] = brokenTiles[size_t(Random() * double(n)) % size_t(n)];
        Vec2d pt{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
        double angle = Random() * tau;
        double burst = (6.8 + 12.5 * Random()) * s;
        Vec2d vel{std::cos(angle) * burst, std::sin(angle) * burst};
        vel += (-dir * (3.2 + 4.8 * Random()) + side * ((Random() - 0.5) * 5.0)) * s;
        double sz = (0.18 + 0.18 * Random()) * s;
        int life = int(38.0 + 30.0 * Random());
        uint8_t var = uint8_t(Random() < 0.48 ? 0 : 1); // 0 = cosmic cyan crystal, 1 = fiery molten splinter
        PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.52),
                      sz, life, life, var, Particle::Shard}, true);
    }

    // 3. Blazing high-velocity spark streaks fanning out from the shattered rock.
    int sparkBudget = std::min<int>(30, 10 + n * 3);
    for (int i = 0; i < sparkBudget; ++i) {
        auto [tx, ty] = brokenTiles[size_t(Random() * double(n)) % size_t(n)];
        Vec2d pt{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
        double fan = (Random() - 0.5) * 3.2;
        double spd = (14.0 + 22.0 * Random()) * s;
        Vec2d vel = (-dir * (0.65 + 0.85 * Random()) + side * fan) * (spd * 0.62);
        int life = int(18.0 + 22.0 * Random());
        PushParticle({pt, vel, float(std::atan2(vel.y, vel.x)), 0.f, (0.52 + 0.58 * Random()) * s,
                      life, life, uint8_t(Random() < 0.20 ? 1 : 0), Particle::Spark}, true);
    }

    // 4. Incandescent glowing embers drifting from the shatter core.
    int emberBudget = std::min<int>(12, 3 + n);
    for (int i = 0; i < emberBudget; ++i) {
        auto [tx, ty] = brokenTiles[size_t(Random() * double(n)) % size_t(n)];
        Vec2d pt{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
        double angle = Random() * tau;
        Vec2d vel{std::cos(angle) * (3.2 + 6.0 * Random()) * s, std::sin(angle) * (3.2 + 6.0 * Random()) * s};
        vel += -dir * (2.4 * s);
        int life = int(42.0 + 32.0 * Random());
        PushParticle({pt, vel, float(Random() * tau), 0.12f, (0.12 + 0.12 * Random()) * s,
                      life, life, uint8_t(i & 1), Particle::Ember}, true);
    }

    // 5. Billowing warm rock-dust clouds expanding around the blast.
    int dustBudget = std::min<int>(14, 4 + n);
    for (int i = 0; i < dustBudget; ++i) {
        auto [tx, ty] = brokenTiles[size_t(Random() * double(n)) % size_t(n)];
        Vec2d pt{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
        double angle = Random() * tau;
        Vec2d vel{std::cos(angle) * (2.0 + 3.8 * Random()) * s, std::sin(angle) * (2.0 + 3.8 * Random()) * s};
        vel += -dir * ((1.8 + 2.8 * Random()) * s);
        int life = int(42.0 + 30.0 * Random());
        PushParticle({pt, vel, float(Random() * tau), float((Random() - 0.5) * 0.05),
                      (0.42 + 0.42 * Random()) * s, life, life, uint8_t((i & 1) | (Random() < 0.48 ? 2 : 0)), Particle::Dust}, false);
    }

    // 6. Expanding shatter shockwave rings (1..3 rings per break burst).
    int ringCount = std::min<int>(3, 1 + n / 7);
    for (int i = 0; i < ringCount; ++i) {
        Vec2d pt = centroid;
        if (i > 0) {
            auto [tx, ty] = brokenTiles[size_t(Random() * double(n)) % size_t(n)];
            pt = {(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
        }
        int life = int(15.0 + 8.0 * Random());
        double r0 = (0.20 + 0.14 * Random()) * s;
        double r1 = (1.10 + 0.85 * Random()) * s;
        ShockRing ring{pt, r0, r1, life, life, uint8_t(i == 1 && Random() < 0.45 ? 1 : 0)};
        if (shockRings.size() < MaxShockRings) shockRings.push_back(ring);
        else shockRings[size_t(ticks + i) % shockRings.size()] = ring;
    }

    // 7. Blazing impact flash glows at the break core.
    int flashCount = std::min<int>(3, 1 + n / 10);
    for (int i = 0; i < flashCount; ++i) {
        Vec2d pt = (i == 0) ? centroid : [&] {
            auto [tx, ty] = brokenTiles[size_t(Random() * double(n)) % size_t(n)];
            return Vec2d{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
        }();
        int life = int(10.0 + 6.0 * Random());
        ImpactFlash fl{pt, (0.95 + 0.65 * Random()) * s, life, life, uint8_t(i == 0 ? 1 : (Random() < 0.7 ? 1 : 0))};
        if (impactFlashes.size() < MaxImpactFlashes) impactFlashes.push_back(fl);
        else impactFlashes[size_t(ticks + i) % impactFlashes.size()] = fl;
    }

    shatterShake = std::min(1.0f, shatterShake + 0.36f + std::min(0.32f, float(n) * 0.03f));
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

void Ship::Drill(Terrain& world) {
    auto const& rig = pose.BaseRig();
    int lod = PhysLod();
    double cellStep = double(Terrain::CellSize(lod));

    // Unified LOD-adaptive progressive tile damage for all ship sizes (1x .. 200x).
    // skin >= 0.75 * cellStep guarantees tiles touching the cutter box corners are always reached.
    double skin = std::max(0.75 * cellStep, 0.22 * sizeScale + 0.35 * cellStep) + std::max(0.0, speed) * dt;
    auto cutters = rig.Cutters();
    Vec2d c0 = pose.position + cutters[0].center * sizeScale;
    double r0 = cutters[0].radius * sizeScale;
    Vec2d c1 = pose.position + cutters[1].center * sizeScale;
    double r1 = cutters[1].radius * sizeScale;

    scratchCells.clear();
    world.CollectSolidCells(c0.x, c0.y, r0 + skin, lod, scratchCells, 256);
    world.CollectSolidCells(c1.x, c1.y, r1 + skin, lod, scratchCells, 256);
    if (scratchCells.empty()) return;

    std::sort(scratchCells.begin(), scratchCells.end());
    scratchCells.erase(std::unique(scratchCells.begin(), scratchCells.end()), scratchCells.end());

    cooldown = hitInterval;
    drillHeat = 1.0f;
    drillContactPos = pose.position + cutters[1].center * sizeScale;

    if (damagedTiles.size() > MaxDamagedTiles) {
        damagedTiles.clear();
    }

    constexpr uint8_t kMaxHp = 3;
    double coreMargin = 0.55 * skin;
    scratchClear.clear();
    scratchHit.clear();

    for (auto [tx, ty] : scratchCells) {
        Vec2d pt{(double(tx) + 0.5) * cellStep, (double(ty) + 0.5) * cellStep};
        double d0 = std::hypot(pt.x - c0.x, pt.y - c0.y) - r0;
        double d1 = std::hypot(pt.x - c1.x, pt.y - c1.y) - r1;
        double dist = std::min(d0, d1);
        uint8_t dmgStep = (dist <= coreMargin) ? 2u : 1u;

        TileKey key{uint8_t(lod), int32_t(tx), int32_t(ty)};
        auto& entry = damagedTiles[key];
        if (entry.maxHp == 0) {
            entry = {lod, tx, ty, 0, kMaxHp, ticks, 1.0f};
        }
        entry.lod = lod;
        entry.tx = tx;
        entry.ty = ty;
        entry.maxHp = kMaxHp;
        entry.lastHitTick = ticks;
        entry.heat = 1.0f;
        uint8_t nextDmg = uint8_t(std::min<int>(kMaxHp, int(entry.damage) + int(dmgStep)));
        entry.damage = nextDmg;

        if (nextDmg >= kMaxHp) {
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
}

void Ship::Tick(Terrain& world, Input input) {
    previous = pose;
    ++ticks;
    lastPhysLod = PhysLod();

    drillHeat *= 0.90f;
    if (drillHeat < 0.005f) drillHeat = 0.f;
    shatterShake *= 0.84f;
    if (shatterShake < 0.005f) shatterShake = 0.f;

    // Cool down damaged tiles & prune erased/stale tiles immediately so cracks never float over air.
    for (auto it = damagedTiles.begin(); it != damagedTiles.end(); ) {
        auto& d = it->second;
        d.heat *= 0.93f;
        if (ticks - d.lastHitTick > 480 || !world.IsSolidAt(d.lod, d.tx, d.ty)) {
            it = damagedTiles.erase(it);
        } else {
            ++it;
        }
    }

    // O(1) swap-pop particle update.
    for (size_t i = 0; i < particles.size(); ) {
        auto& p = particles[i];
        switch (p.kind) {
        case Particle::Dust: {
            Vec2d swirl{-p.velocity.y, p.velocity.x};
            p.velocity += swirl * ((p.variant & 1) ? -0.045 : 0.045);
            p.size += 0.0075 * sizeScale;
            p.velocity *= 0.968;
            break;
        }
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
            particles[i] = particles.back();
            particles.pop_back();
        } else {
            ++i;
        }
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

    double turnRate = 1.1 * std::numbers::pi_v<double> / std::pow(sizeScale, 0.10);
    pose.heading += double(input.turn) * turnRate * dt;
    Vec2d dir = pose.Forward();

    double maxFwd = BaseMaxForwardSpeed * sizeScale;
    double maxRev = BaseMaxReverseSpeed * sizeScale;
    double accel = BaseAccel * sizeScale;
    double target = double(input.thrust) * (input.thrust < 0.f ? maxRev : maxFwd);
    speed += std::clamp(target - speed, -accel * dt, accel * dt);

    drilling = input.drill || input.thrust > 0.f;
    double step = speed * dt;
    if (drilling && input.turn == 0.f && step > 0.0) {
        step = DrillAdvance(world, step, lastPhysLod);
    }
    pose.position += dir * step;
    double margin = 2.5 * sizeScale;
    pose.position.x = std::clamp(pose.position.x, margin, double(Terrain::MapSize) - margin);
    pose.position.y = std::clamp(pose.position.y, margin, double(Terrain::MapSize) - margin);

    if (!Resolve(world, lastPhysLod)) {
        pose = previous;
        dir = pose.Forward();
        speed = 0.0;
    }

    if (cooldown) --cooldown;
    if (drilling && !cooldown) Drill(world);

    double travel = Dot(pose.position - previous.position, dir) / dt;
    double forward = std::clamp(travel, 0.0, std::max(0.0, speed));
    exhaust = std::lerp(exhaust, float(forward / std::max(maxFwd, 1e-6)), 0.1f);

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
