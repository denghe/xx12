#include "ship.h"
#include "camera_shake.h"
#include "fracture_plans.h"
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
            double r = (cutter.radius + Ship::DrillReachMargin) * scale;
            worst = std::max(worst, world.CountSolidInCircle(c.x, c.y, r, 0));
        }
    }
    std::printf("scale=%.1f lod=%d mined=%llu max residual cells=%llu\n", scale, ship.PhysLod(), ship.mined, worst);
    Check(ship.mined > 0, "test path must reach rock");
    Check(worst == 0, "a successful cut left rock inside the drill");
}

void CheckScaleRebase() {
    for (double scale : {1., 10., 100., 140.}) {
        Ship ship;
        ship.sizeScale = scale;
        double legacyScale = scale * 0.1;
        Check(std::abs(ship.WidthCells() - 2.0 * legacyScale) < 1e-12, "width changed during scale rebase");
        Check(std::abs(ship.LengthCells() - 4.0 * legacyScale) < 1e-12, "length changed during scale rebase");
        Check(std::abs(ship.HalfWidthCells() - 0.1 * scale) < 1e-12, "particle reference changed during scale rebase");
    }
    std::istringstream highScaleConfig("[general]\nship_scale_version = 2\nship_scale = 2000\n");
    Check(AppSettings::Read(highScaleConfig).shipScale == Ship::MaxSizeScale, "ship scale max clamp failed");

    std::istringstream oldConfig("[general]\nship_scale = 0.1\n");
    AppSettings old = AppSettings::Read(oldConfig);
    Check(old.shipScale == 1.0, "unversioned config was not migrated");

    std::istringstream newConfig("[general]\nship_scale_version = 2\nship_scale = 125\n");
    AppSettings current = AppSettings::Read(newConfig);
    Check(current.shipScale == 125.0, "versioned config was scaled twice");
}

void CheckTurnSpeedSettings() {
    AppSettings defaults{};
    Check(defaults.shipTurnSpeedMin == Ship::DefaultTurnSpeedScale &&
          defaults.shipTurnSpeedMax == Ship::DefaultTurnSpeedScale,
          "default turn speed scales changed");
    std::istringstream config("[general]\nship_turn_speed_min = 0.50\nship_turn_speed_max = 2.50\n");
    auto settings = AppSettings::Read(config);
    Check(settings.shipTurnSpeedMin == 0.5 && settings.shipTurnSpeedMax == 2.5,
          "ship turn speed scales were not loaded");
    std::stringstream saved;
    settings.Write(saved);
    auto restored = AppSettings::Read(saved);
    Check(restored.shipTurnSpeedMin == 0.5 && restored.shipTurnSpeedMax == 2.5,
          "ship turn speed scales did not round-trip");
    std::istringstream legacyIn("[general]\nship_turn_speed = 1.75\n");
    auto legacy = AppSettings::Read(legacyIn);
    Check(legacy.shipTurnSpeedMin == 1.75 && legacy.shipTurnSpeedMax == 1.75,
          "legacy single turn speed did not apply to both ends");
    std::istringstream lowIn("ship_turn_speed_min = 0.01\nship_turn_speed_max = 10\n");
    auto clamped = AppSettings::Read(lowIn);
    Check(clamped.shipTurnSpeedMin == Ship::MinTurnSpeedScale &&
          clamped.shipTurnSpeedMax == Ship::MaxTurnSpeedScale,
          "ship turn speed limits were not applied");

    Ship probe;
    probe.SetTurnSpeedScales(0.5, 2.5);
    probe.sizeScale = Ship::MinSizeScale;
    Check(std::abs(probe.TurnSpeedScaleForSize(probe.sizeScale) - 0.5) < 1e-12, "turn speed at min size");
    probe.sizeScale = Ship::MaxSizeScale;
    Check(std::abs(probe.TurnSpeedScaleForSize(probe.sizeScale) - 2.5) < 1e-12, "turn speed at max size");
    double midSize = std::sqrt(Ship::MinSizeScale * Ship::MaxSizeScale);
    Check(std::abs(probe.TurnSpeedScaleForSize(midSize) - 1.5) < 1e-9, "logarithmic mid-size turn interpolation");
}

void CheckCameraShake() {
    std::istringstream shakeConfig("[general]\nscreen_shake_speed = 3000\nscreen_shake_duration = 0.26\n");
    AppSettings shake = AppSettings::Read(shakeConfig);
    Check(std::abs(shake.screenShakeSpeed - 3000.0) < 1e-12, "shake speed was not loaded");
    Check(std::abs(shake.screenShakeDuration - 0.26) < 1e-12, "shake duration should not be quantized");
    Check(shake.screenShakeMaxRadius == CameraShake::DefaultRadiusPx && CameraShake{}.RadiusPx() == CameraShake::DefaultRadiusPx,
          "default shake radius changed");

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

void CheckShakeDisplayScale() {
    // 1x ship at Home framing in the design window (1600x960): 80 px ship.
    CameraShakeView design{200.0, 960.0, 80.0, 1.0, 1.0, 1.0};
    Check(std::abs(design.WorldPerDesignPixel() * design.worldScale - 1.0) < 1e-12,
          "design-window shake scale changed");

    // Enlarging the window 2.25x scales the scene and displayScale together;
    // the shake must scale with them instead of weakening.
    CameraShakeView enlarged{450.0, 2160.0, 180.0, 2.25, 1.0, 1.0};
    Check(std::abs(enlarged.WorldPerDesignPixel() * enlarged.worldScale - 2.25) < 1e-12,
          "enlarging the window weakened the camera shake");

    // Zooming out (smaller ship on screen) still attenuates, and zooming in
    // caps at the full design-pixel strength.
    CameraShakeView zoomedOut{100.0, 960.0, 40.0, 1.0, 1.0, 1.0};
    Check(std::abs(zoomedOut.WorldPerDesignPixel() * zoomedOut.worldScale - 0.5) < 1e-12,
          "zooming out did not weaken the camera shake");
    CameraShakeView zoomedIn{800.0, 960.0, 320.0, 1.0, 1.0, 1.0};
    Check(std::abs(zoomedIn.WorldPerDesignPixel() * zoomedIn.worldScale - 1.0) < 1e-12,
          "zooming in exceeded full camera shake strength");
}

void CheckFractureShardLifeSettings() {
    AppSettings defaults{};
    Check(defaults.fractureShardLifeSeconds == Ship::DefaultFractureShardLifeSeconds,
          "default fracture shard lifetime changed");
    std::istringstream config("[general]\nfracture_shard_life_seconds = 12.5\n");
    auto settings = AppSettings::Read(config);
    Check(std::abs(settings.fractureShardLifeSeconds - 12.5) < 1e-9, "fracture shard lifetime was not loaded");
    std::stringstream saved;
    settings.Write(saved);
    auto restored = AppSettings::Read(saved);
    Check(std::abs(restored.fractureShardLifeSeconds - 12.5) < 1e-9, "fracture shard lifetime did not round-trip");
    std::istringstream lowIn("fracture_shard_life_seconds = 0.1\n");
    std::istringstream highIn("fracture_shard_life_seconds = 120\n");
    Check(AppSettings::Read(lowIn).fractureShardLifeSeconds == Ship::MinFractureShardLifeSeconds &&
          AppSettings::Read(highIn).fractureShardLifeSeconds == Ship::MaxFractureShardLifeSeconds,
          "fracture shard lifetime limits were not applied");

    Check(defaults.fractureShardOpacity == Ship::DefaultFractureShardOpacity,
          "default fracture shard opacity changed");
    std::istringstream opacityIn("[general]\nfracture_shard_opacity = 0.35\n");
    auto opacitySettings = AppSettings::Read(opacityIn);
    Check(std::abs(opacitySettings.fractureShardOpacity - 0.35) < 1e-9,
          "fracture shard opacity was not loaded");
    std::stringstream opacitySaved;
    opacitySettings.Write(opacitySaved);
    auto opacityRestored = AppSettings::Read(opacitySaved);
    Check(std::abs(opacityRestored.fractureShardOpacity - 0.35) < 1e-9,
          "fracture shard opacity did not round-trip");
    std::istringstream opacityLowIn("fracture_shard_opacity = -1\n");
    std::istringstream opacityHighIn("fracture_shard_opacity = 2\n");
    Check(AppSettings::Read(opacityLowIn).fractureShardOpacity == Ship::MinFractureShardOpacity &&
          AppSettings::Read(opacityHighIn).fractureShardOpacity == Ship::MaxFractureShardOpacity,
          "fracture shard opacity limits were not applied");

    Check(defaults.fractureShardDrag == Ship::DefaultFractureShardDrag,
          "default fracture shard damping changed");
    std::istringstream dragIn("[general]\nfracture_shard_drag = 7.25\n");
    auto dragSettings = AppSettings::Read(dragIn);
    Check(std::abs(dragSettings.fractureShardDrag - 7.25) < 1e-9,
          "fracture shard damping was not loaded");
    std::stringstream dragSaved;
    dragSettings.Write(dragSaved);
    auto dragRestored = AppSettings::Read(dragSaved);
    Check(std::abs(dragRestored.fractureShardDrag - 7.25) < 1e-9,
          "fracture shard damping did not round-trip");
    std::istringstream dragLowIn("fracture_shard_drag = -1\n");
    std::istringstream dragHighIn("fracture_shard_drag = 50\n");
    Check(AppSettings::Read(dragLowIn).fractureShardDrag == Ship::MinFractureShardDrag &&
          AppSettings::Read(dragHighIn).fractureShardDrag == Ship::MaxFractureShardDrag,
          "fracture shard damping limits were not applied");

    Check(defaults.fractureMaxTiles == Ship::DefaultFractureTiles,
          "default fracture tile limit changed");
    std::istringstream tilesIn("[general]\nfracture_max_tiles = 5000\n");
    auto tilesSettings = AppSettings::Read(tilesIn);
    Check(tilesSettings.fractureMaxTiles == 5000, "fracture tile limit was not loaded");
    std::stringstream tilesSaved;
    tilesSettings.Write(tilesSaved);
    auto tilesRestored = AppSettings::Read(tilesSaved);
    Check(tilesRestored.fractureMaxTiles == 5000, "fracture tile limit did not round-trip");
    std::istringstream tilesLowIn("fracture_max_tiles = 50\n");
    std::istringstream tilesHighIn("fracture_max_tiles = 50000\n");
    Check(AppSettings::Read(tilesLowIn).fractureMaxTiles == Ship::MinFractureTiles &&
          AppSettings::Read(tilesHighIn).fractureMaxTiles == Ship::MaxFractureTiles,
          "fracture tile limit clamping was not applied");
}

void CheckFracturePlanAreas() {
    for (int count : {10, 15, 36, 120, 500}) {
        auto plans = BuildFracturePlans(count);
        double worstAreaErr = 0.0;
        double minRatio = 1e30;
        double overallMin = 1e30, overallMax = 0.0;
        for (int p = 0; p < Ship::FracturePlanCount; ++p) {
            auto const& range = plans.plans[size_t(p)];
            worstAreaErr = std::max(worstAreaErr, std::abs(double(range.areaSum) - 1.0));
            Check(range.shardCount >= 2, "fracture plan has too few shards");
            std::vector<double> areas(size_t(range.shardCount), 0.0);
            for (uint32_t v = 0; v + 2 < range.vertCount; v += 3) {
                auto const& a = plans.verts[size_t(range.firstVert + v)];
                auto const& b = plans.verts[size_t(range.firstVert + v + 1)];
                auto const& c = plans.verts[size_t(range.firstVert + v + 2)];
                double tri = 0.5 * std::abs(double(b.lx) * double(c.ly) - double(c.lx) * double(b.ly));
                uint32_t idx = a.shardIdx - range.firstShard;
                if (idx < areas.size()) areas[size_t(idx)] += tri;
            }
            double mn = 1e30, mx = 0.0;
            for (double a : areas) {
                if (a <= 0.0) continue;
                mn = std::min(mn, a);
                mx = std::max(mx, a);
            }
            Check(mx > 0.0 && mn < 1e29, "fracture plan produced no area");
            minRatio = std::min(minRatio, mx / mn);
            overallMin = std::min(overallMin, mn);
            overallMax = std::max(overallMax, mx);
        }
        std::printf("fracture plans n=%d areaErr=%.2e minArea=%.6f maxArea=%.6f minRatio=%.1f\n",
                    count, worstAreaErr, overallMin, overallMax, minRatio);
        Check(worstAreaErr < 2e-3, "fracture plan lost exact area");
        Check(minRatio > 100.0, "fracture shard sizes are not disparate enough");
    }
}

void CheckSkyLayerSettings() {
    AppSettings defaults{};
    Check(defaults.skyNebula && defaults.skyFar && defaults.skyNear && !defaults.skyLegacy,
          "starfield layer defaults changed");
    std::istringstream config("[general]\nsky_nebula = 0\nsky_far = 0\nsky_near = 1\nsky_legacy = 1\n");
    auto settings = AppSettings::Read(config);
    Check(!settings.skyNebula && !settings.skyFar && settings.skyNear && settings.skyLegacy,
          "starfield layer toggles were not loaded");
    std::stringstream saved;
    settings.Write(saved);
    auto restored = AppSettings::Read(saved);
    Check(!restored.skyNebula && !restored.skyFar && restored.skyNear && restored.skyLegacy,
          "starfield layer toggles did not round-trip");
}

void DrillAcrossChunkBoundary(Terrain& world) {
    world.Reset();
    Ship ship;
    ship.sizeScale = 250;
    ship.drillAttackRate = SimulationClock::hz;
    ship.drillStrength = 1;
    ship.drillRecoil = 0;
    ship.SetVfxStyle(Ship::VfxStyle::Fracture);
    ship.Spawn(world);
    // Test-only fixture beyond the 140x player max: keep LOD1 cross-chunk drill coverage.
    ship.sizeScale = 250;
    Check(ship.PhysLod() == 1, "expected 2x2 drill tiles");

    // Center the tip on a chunk corner. Both cutters overlap two isolated pixels.
    // The shared drill reach margin reaches wall tiles at +14/+16, but not the next tile at +18.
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
    ship.fractureShardLifeSeconds = 2.5;
    ship.Tick(world, {.drill = true});
    Check(!world.IsSolidAt(0, x + 14, y) && !ship.tileFractures.empty(), "normal wall must break and emit shards");
    Check(ship.tileFractures.back().maxLife == 300, "fracture shard lifetime did not follow the configured seconds");
    Check(ship.pendingShake >= 1.0f, "a tile shatter must emit full camera shake");
    Check(world.IsSolidAt(0, x + 18, y), "cut must not spill beyond the drill reach");
}

} // namespace

int main() {
    CheckScaleRebase();
    CheckTurnSpeedSettings();
    CheckCameraShake();
    CheckShakeRadius();
    CheckShakeDisplayScale();
    CheckFractureShardLifeSettings();
    CheckFracturePlanAreas();
    CheckSkyLayerSettings();
    Terrain world;
    for (double factor : {1., 10., 100., 140.}) {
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
    for (double scale : {140., 100., 50.}) DrillFromRoundCavity(world, scale);
    DrillAcrossChunkBoundary(world);
}
