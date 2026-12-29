#include "ship.h"
#include "camera_shake.h"
#include "settings.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>

using namespace terraex2;

namespace {

void Check(bool ok, char const* message) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

void DrillFromRoundCavity(Terrain& world, double scale) {
    world.Reset();
    Ship ship;
    ship.sizeScale = scale;
    ship.speedScale = 5;
    ship.drillAttackRate = 20;
    ship.drillStrength = 8;
    ship.drillRecoil = 0.5;
    ship.SetVfxStyle(Ship::VfxStyle::Minimal);
    ship.Spawn(world);

    // One hit breaks a tile. Check the actual fine terrain after every cut,
    // including the curved edge left by spawn clearance and both cutter heads.
    uint64_t worst = 0;
    for (int tick = 0; tick < 144; ++tick) {
        uint64_t before = ship.mined;
        ship.Tick(world, {.thrust = 1.f, .drill = true});
        if (ship.mined == before) continue;
        for (auto const& cutter : ship.pose.BaseRig().Cutters()) {
            Vec2d c = ship.pose.position + cutter.center * scale;
            double r = cutter.radius * scale * Ship::DrillReachScale;
            worst = std::max(worst, world.CountSolidInCircle(c.x, c.y, r, 0));
        }
    }
    std::printf("scale=%.1f lod=%d mined=%llu max residual cells=%llu\n", scale, ship.PhysLod(), ship.mined, worst);
    Check(ship.mined > 0, "test path must reach rock");
    Check(worst == 0, "a successful cut left rock inside the drill");
}

void CheckScaleRebase() {
    for (double scale : {1., 10., 100., 250., 500., 1000., 2000.}) {
        Ship ship;
        ship.sizeScale = scale;
        double legacyScale = scale * 0.1;
        Check(std::abs(ship.WidthCells() - 2.0 * legacyScale) < 1e-12, "width changed during scale rebase");
        Check(std::abs(ship.LengthCells() - 4.0 * legacyScale) < 1e-12, "length changed during scale rebase");
        Check(std::abs(ship.HalfWidthCells() - 0.1 * scale) < 1e-12, "particle reference changed during scale rebase");
    }

    std::istringstream oldConfig("[general]\nship_scale = 0.1\n");
    AppSettings old = AppSettings::Read(oldConfig);
    Check(old.shipScale == 1.0, "unversioned config was not migrated");

    std::istringstream newConfig("[general]\nship_scale_version = 2\nship_scale = 125\n");
    AppSettings current = AppSettings::Read(newConfig);
    Check(current.shipScale == 125.0, "versioned config was scaled twice");
}

void CheckCameraShake() {
    std::istringstream shakeConfig("[general]\nscreen_shake_speed = 3000\nscreen_shake_duration = 0.26\n");
    AppSettings shake = AppSettings::Read(shakeConfig);
    Check(std::abs(shake.screenShakeSpeed - 3000.0) < 1e-12, "shake speed was not loaded");
    Check(std::abs(shake.screenShakeDuration - 0.26) < 1e-12, "shake duration should not be quantized");
    Check(shake.screenShakeMaxRadius == 100 && CameraShake{}.RadiusPx() == 100, "default shake radius changed");

    std::istringstream lowShakeConfig("[general]\nscreen_shake_speed = 119\n");
    AppSettings lowShake = AppSettings::Read(lowShakeConfig);
    Check(std::abs(lowShake.screenShakeSpeed - 120.0) < 1e-12, "shake speed did not clamp to its minimum");

    CameraShake fast, slow, shortShake;
    for (int tick = 1; tick <= 33; ++tick) {
        float impulse = tick == 1 ? 1.f : 0.f;
        Vec2d before = fast.OffsetPx();
        fast.Tick(impulse, shake.screenShakeSpeed, shake.screenShakeDuration);
        slow.Tick(impulse, lowShake.screenShakeSpeed, shake.screenShakeDuration);
        shortShake.Tick(impulse, shake.screenShakeSpeed, 0.10);
        Vec2d current = fast.OffsetPx();
        Vec2d delta = current - before;
        Vec2d brief = shortShake.OffsetPx();
        if (tick < 12) {
            Check(current.x == brief.x && current.y == brief.y, "duration affected the active shake path");
        } else {
            Check(brief.x == 0 && brief.y == 0, "short shake did not stop at its deadline");
        }
        if (tick < 32) {
            Check(std::abs(std::hypot(delta.x, delta.y) - 25.0) < 1e-10, "shake did not travel 25 px per tick");
            Check(Dot(before, delta) <= 1e-10, "shake drifted away from the camera");
            Vec2d error = current - slow.OffsetPx() * 25.0;
            Check(std::hypot(error.x, error.y) < 1e-10, "shake did not scale linearly with speed");
        } else {
            Check(current.x == 0 && current.y == 0, "fractional duration left a residual offset");
        }
    }

    CameraShake hits;
    hits.Tick(0.25f, 1200, 0.26);
    Vec2d hit = hits.OffsetPx();
    Check(std::abs(std::hypot(hit.x, hit.y) - 2.5) < 1e-10, "ordinary impact lost its attenuation");
    for (int i = 0; i < 40; ++i) {
        Vec2d before = hits.OffsetPx();
        hits.Tick(1.f, 1200, 0.26);
        Vec2d delta = hits.OffsetPx() - before;
        Check(std::abs(std::hypot(delta.x, delta.y) - 10.0) < 1e-10, "repeated breaks interrupted shake travel");
    }
    hits.Reset();
    hits.Tick(0.f, 1200, 0.26);
    Check(hits.OffsetPx().x == 0 && hits.OffsetPx().y == 0, "reset left a pending shake");
}

void CheckShakeRadius() {
    std::istringstream config("[general]\nscreen_shake_max_radius = 17\nscreen_shake_speed = 5000\nscreen_shake_duration = 0.26\n");
    auto settings = AppSettings::Read(config);
    Check(settings.screenShakeMaxRadius == 17, "shake radius was not loaded");
    std::stringstream saved;
    settings.Write(saved);
    auto restored = AppSettings::Read(saved);
    Check(restored.screenShakeMaxRadius == 17 && restored.screenShakeSpeed == 5000 && restored.screenShakeDuration == 0.26,
          "shake settings did not round-trip independently");
    std::istringstream low("screen_shake_max_radius = 0\n"), high("screen_shake_max_radius = 301\nscreen_shake_speed = 5001\n");
    auto clamped = AppSettings::Read(high);
    Check(AppSettings::Read(low).screenShakeMaxRadius == 1 && clamped.screenShakeMaxRadius == 300 && clamped.screenShakeSpeed == 5000,
          "shake limits were not applied");

    CameraShake live;
    live.Tick(1.f, 3000, 0.26);
    Vec2d first = live.OffsetPx();
    live.SetRadiusPx(1);
    Vec2d error = live.OffsetPx() - first * (1.0 / 25.0);
    Check(std::hypot(error.x, error.y) < 1e-10, "shrinking the radius did not immediately constrain the offset");
    for (int tick = 2; tick <= 32; ++tick) live.Tick(0.f, 3000, 0.26);
    Check(live.OffsetPx().x == 0 && live.OffsetPx().y == 0 && live.RadiusPx() == 1,
          "changing radius restarted the timer or expiration reset the radius");

    // At 5000 px/s one tick travels 41 2/3 px. The last partial step must survive
    // even inside a 1 px circle: 40 single-pixel ticks plus 1 2/3 px at 200 px/s.
    CameraShake fast, reference;
    fast.SetRadiusPx(1);
    reference.SetRadiusPx(1);
    fast.Tick(1.f, 5000, 1.50);
    for (int i = 0; i < 40; ++i) reference.Tick(i == 0 ? 1.f : 0.f, 120, 1.50);
    reference.Tick(0.f, 200, 1.50);
    error = fast.OffsetPx() - reference.OffsetPx();
    Check(std::hypot(error.x, error.y) < 1e-10, "small radius discarded part of a high-speed step");

    CameraShake contact;
    contact.SetRadiusPx(1);
    contact.Tick(0.25f, 5000, 1.50);
    error = contact.OffsetPx() - fast.OffsetPx() * 0.25;
    Check(std::hypot(error.x, error.y) < 1e-10, "small radius lost the weaker drill contact feedback");

    for (int radius = 1; radius <= 300; ++radius) {
        CameraShake bounded;
        bounded.SetRadiusPx(radius);
        Check(bounded.RadiusPx() == radius, "shake radius setting was truncated");
        for (double speed : {120., 1651., 3000., 5000.}) {
            for (int i = 0; i < SimulationClock::hz; ++i) {
                Vec2d before = bounded.OffsetPx();
                bounded.Tick(1.f, speed, 1.50);
                Vec2d offset = bounded.OffsetPx();
                Check(std::hypot(offset.x, offset.y) <= radius + 1e-10, "shake escaped its circular radius");
                double step = speed / SimulationClock::hz;
                if (step <= radius) {
                    Vec2d delta = offset - before;
                    Check(std::abs(std::hypot(delta.x, delta.y) - step) < 1e-10, "radius slowed an in-bounds step");
                }
            }
        }
    }
}

void DrillAcrossChunkBoundary(Terrain& world) {
    world.Reset();
    Ship ship;
    ship.sizeScale = 250;
    ship.drillAttackRate = SimulationClock::hz;
    ship.drillRecoil = 0;
    ship.SetVfxStyle(Ship::VfxStyle::Fracture);
    ship.Spawn(world);
    Check(ship.PhysLod() == 1, "expected 2x2 drill tiles");

    // Center the tip on a chunk corner. Both cutters overlap two isolated pixels.
    // The tip reaches the wall at +14, but not the next tile at +16.
    int64_t x = int64_t(world.homeX) & ~(Terrain::ChunkSize - 1);
    int64_t y = int64_t(world.homeY) + 2 * Terrain::ChunkSize;
    ship.pose.heading = 0;
    ship.pose.position = Vec2d{double(x), double(y)} - ship.pose.BaseRig().Cutters().back().center * ship.sizeScale;
    std::vector<std::pair<int64_t, int64_t>> air;
    for (int dy = -32; dy < 32; ++dy) {
        for (int dx = -80; dx < 14; ++dx) {
            if ((dx == -1 && dy == -1) || (dx == 0 && dy == 0)) continue;
            air.emplace_back(x + dx, y + dy);
        }
    }
    world.ClearCells(air);
    Check(world.IsSolidAt(0, x - 1, y - 1) && world.IsSolidAt(0, x, y), "missing fine rock fixture");
    Check(!world.IsSolidAt(1, x / 2 - 1, y / 2 - 1) && !world.IsSolidAt(1, x / 2, y / 2), "expected coarse air");

    ship.Tick(world, {.drill = true});
    Check(ship.mined == 2 && !world.IsSolidAt(0, x - 1, y - 1) && !world.IsSolidAt(0, x, y), "count each remnant once");
    Check(ship.tileFractures.empty(), "remnants must not spawn full-tile shards");
    Check(!ship.damagedTiles.empty() && world.IsSolidAt(0, x + 14, y), "first hit must respect wall HP");
    Check(ship.pendingShake > 0.f, "a drill hit must emit camera shake");
    ship.pendingShake = 0.f;
    ship.drillStrength = Ship::MaxDrillStrength;
    ship.Tick(world, {.drill = true});
    Check(!world.IsSolidAt(0, x + 14, y) && !ship.tileFractures.empty(), "normal wall must break and emit shards");
    Check(ship.pendingShake >= 1.0f, "a tile shatter must emit full camera shake");
    Check(world.IsSolidAt(0, x + 16, y), "cut must not spill beyond the tip");
}

} // namespace

int main() {
    CheckScaleRebase();
    CheckCameraShake();
    CheckShakeRadius();
    Terrain world;
    for (double factor : {1., 10., 100., 250., 500., 1000., 2000.}) {
        world.Reset();
        Ship ship;
        ship.sizeScale = Ship::MinSizeScale * factor;
        ship.Spawn(world);
        for (int i = 0; i < 144; ++i) {
            ship.Tick(world, {.thrust = i < 108 ? 1.f : -1.f, .turn = i < 60 ? 1.f : 0.f, .drill = true, .boost = i >= 60 && i < 80});
            if (i != 59 && i != 143) continue;
            auto const& p = ship.pendingGpuSolid.back();
            std::printf("%4.0f %d: %.8f %.8f %.8f spd %.8f recoil %.8f mined %llu particle %.8f %.8f\n", factor, i,
                ship.pose.position.x - world.homeX, ship.pose.position.y - world.homeY, ship.pose.heading, ship.speed,
                ship.recoilVel.x, ship.mined, p.size, p.sizeScale);
        }
    }
    for (double scale : {2000., 1000., 500., 250., 100.}) DrillFromRoundCavity(world, scale);
    DrillAcrossChunkBoundary(world);
}
