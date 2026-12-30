#include "settings.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <optional>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace terraex2 {

namespace {

constexpr int kMinLightRange = 1;
constexpr int kMaxLightRange = 64;

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
        s.remove_suffix(1);
    return s;
}

bool ParseDouble(std::string_view s, double& out) {
    if (s.empty()) return false;
    std::string tmp(s);
    char* end{};
    double v = std::strtod(tmp.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v)) return false;
    out = v;
    return true;
}

bool ParseBool(std::string_view s, bool& out) {
    if (s == "1" || s == "true" || s == "TRUE" || s == "on") { out = true; return true; }
    if (s == "0" || s == "false" || s == "FALSE" || s == "off") { out = false; return true; }
    return false;
}

} // namespace

double VfxParamDesc::ToSlider(float value) const {
    if (maxVal <= minVal) return 0.0;
    return std::clamp(double(value - minVal) / double(maxVal - minVal), 0.0, 1.0);
}

float VfxParamDesc::FromSlider(double sliderValue) const {
    double t = std::clamp(sliderValue, 0.0, 1.0);
    double raw = double(minVal) + t * double(maxVal - minVal);
    if (step > 0.f) {
        double steps = std::round((raw - double(minVal)) / double(step));
        raw = double(minVal) + steps * double(step);
    }
    return std::clamp(float(raw), minVal, maxVal);
}

void AppSettings::Clamp() {
    lightRange = std::clamp(lightRange, kMinLightRange, kMaxLightRange);
    screenShakeSpeed = std::clamp(screenShakeSpeed, CameraShake::MinSpeedPxPerSecond, CameraShake::MaxSpeedPxPerSecond);
    screenShakeDuration = std::clamp(screenShakeDuration, 0.10, 1.50);
    screenShakeMaxRadius = std::clamp(screenShakeMaxRadius, CameraShake::MinRadiusPx, CameraShake::MaxRadiusPx);
    shipScale = std::clamp(shipScale, Ship::MinSizeScale, Ship::MaxSizeScale);
    shipSpeed = std::clamp(shipSpeed, Ship::MinSpeedScale, Ship::MaxSpeedScale);
    shipTurnSpeedMin = std::clamp(shipTurnSpeedMin, Ship::MinTurnSpeedScale, Ship::MaxTurnSpeedScale);
    shipTurnSpeedMax = std::clamp(shipTurnSpeedMax, Ship::MinTurnSpeedScale, Ship::MaxTurnSpeedScale);
    drillAttackRate = std::clamp(drillAttackRate, Ship::MinDrillRate, Ship::MaxDrillRate);
    drillStrength = std::clamp(drillStrength, Ship::MinDrillStrength, Ship::MaxDrillStrength);
    drillRecoil = std::clamp(drillRecoil, Ship::MinDrillRecoil, Ship::MaxDrillRecoil);
    tileHp = std::clamp(tileHp, Ship::MinTileHp, Ship::MaxTileHp);
    crackFadeSeconds = std::clamp(crackFadeSeconds, Ship::MinCrackFadeSeconds, Ship::MaxCrackFadeSeconds);
    fracturePlaySpeed = std::clamp(fracturePlaySpeed, Ship::MinFracturePlaySpeed, Ship::MaxFracturePlaySpeed);
    fractureShardCount = std::clamp(fractureShardCount, Ship::MinFractureShards, Ship::MaxFractureShards);
    fractureMaxTiles = std::clamp(fractureMaxTiles, Ship::MinFractureTiles, Ship::MaxFractureTiles);
    fractureShardLifeSeconds = std::clamp(fractureShardLifeSeconds, Ship::MinFractureShardLifeSeconds, Ship::MaxFractureShardLifeSeconds);
    fractureShardOpacity = std::clamp(fractureShardOpacity, Ship::MinFractureShardOpacity, Ship::MaxFractureShardOpacity);
    fractureShardDrag = std::clamp(fractureShardDrag, Ship::MinFractureShardDrag, Ship::MaxFractureShardDrag);
    fractureFrontRatio = std::clamp(fractureFrontRatio, Ship::MinFractureFrontRatio, Ship::MaxFractureFrontRatio);
    if (uint8_t(vfxStyle) >= uint8_t(Ship::VfxStyle::Count))
        vfxStyle = Ship::VfxStyle::Fracture;
    if (uint8_t(particleMode) >= uint8_t(Ship::ParticleMode::Count))
        particleMode = Ship::ParticleMode::GpuQuarterRt;
    for (auto& vp : vfxParams) vp.Clamp();
}

AppSettings AppSettings::Read(std::istream& in) {
    AppSettings result{};
    std::optional<double> savedShipScale;
    std::optional<double> legacyShipTurnSpeed, savedShipTurnMin, savedShipTurnMax;
    bool legacyShipScale = true;
    std::string line;
    std::string section = "general";
    while (std::getline(in, line)) {
        std::string_view sv = Trim(line);
        if (sv.empty() || sv.front() == '#' || sv.front() == ';') continue;
        if (sv.front() == '[' && sv.back() == ']') {
            section = std::string(Trim(sv.substr(1, sv.size() - 2)));
            continue;
        }
        auto eq = sv.find('=');
        if (eq == std::string_view::npos) continue;
        std::string_view key = Trim(sv.substr(0, eq));
        std::string_view val = Trim(sv.substr(eq + 1));
        if (auto hash = val.find('#'); hash != std::string_view::npos)
            val = Trim(val.substr(0, hash));
        if (key.empty() || val.empty()) continue;

        if (section == "general") {
            bool bv{};
            double dv{};
            Ship::VfxStyle st{};
            Ship::ParticleMode pm{};
            if (key == "lighting" && ParseBool(val, bv)) result.lighting = bv;
            else if (key == "light_range" && ParseDouble(val, dv)) result.lightRange = int(std::lround(dv));
            else if (key == "weathering" && ParseBool(val, bv)) result.weathering = bv;
            else if (key == "sky_nebula" && ParseBool(val, bv)) result.skyNebula = bv;
            else if (key == "sky_far" && ParseBool(val, bv)) result.skyFar = bv;
            else if (key == "sky_near" && ParseBool(val, bv)) result.skyNear = bv;
            else if (key == "sky_legacy" && ParseBool(val, bv)) result.skyLegacy = bv;
            else if (key == "show_overlay" && ParseBool(val, bv)) result.showOverlay = bv;
            else if (key == "camera_stabilize" && ParseBool(val, bv)) result.cameraStabilize = bv;
            else if (key == "screen_shake" && ParseBool(val, bv)) result.screenShake = bv;
            else if (key == "screen_shake_speed" && ParseDouble(val, dv)) result.screenShakeSpeed = dv;
            // Accept the old key as a migration alias; new files use speed.
            else if (key == "screen_shake_strength" && ParseDouble(val, dv)) result.screenShakeSpeed = dv;
            else if (key == "screen_shake_duration" && ParseDouble(val, dv)) result.screenShakeDuration = dv;
            else if (key == "screen_shake_max_radius" && ParseDouble(val, dv)) {
                double radius = std::clamp(dv, double(CameraShake::MinRadiusPx), double(CameraShake::MaxRadiusPx));
                result.screenShakeMaxRadius = int(std::lround(radius));
            }
            else if (key == "ship_scale_version" && ParseDouble(val, dv)) legacyShipScale = dv < 2;
            else if (key == "ship_scale" && ParseDouble(val, dv)) savedShipScale = dv;
            else if (key == "ship_speed" && ParseDouble(val, dv)) result.shipSpeed = dv;
            // Single-slider legacy key applies to both ends unless explicit min/max keys exist.
            else if (key == "ship_turn_speed" && ParseDouble(val, dv)) legacyShipTurnSpeed = dv;
            else if (key == "ship_turn_speed_min" && ParseDouble(val, dv)) savedShipTurnMin = dv;
            else if (key == "ship_turn_speed_max" && ParseDouble(val, dv)) savedShipTurnMax = dv;
            else if (key == "drill_attack_rate" && ParseDouble(val, dv)) result.drillAttackRate = dv;
            else if (key == "drill_strength" && ParseDouble(val, dv)) result.drillStrength = int(std::lround(dv));
            else if (key == "drill_recoil" && ParseDouble(val, dv)) result.drillRecoil = dv;
            else if (key == "tile_hp" && ParseDouble(val, dv)) result.tileHp = int(std::lround(dv));
            else if (key == "crack_fade_seconds" && ParseDouble(val, dv)) result.crackFadeSeconds = dv;
            else if (key == "fracture_play_speed" && ParseDouble(val, dv)) result.fracturePlaySpeed = dv;
            else if (key == "fracture_shard_count" && ParseDouble(val, dv)) result.fractureShardCount = int(std::lround(dv));
            else if (key == "fracture_max_tiles" && ParseDouble(val, dv)) result.fractureMaxTiles = int(std::lround(dv));
            else if (key == "fracture_shard_life_seconds" && ParseDouble(val, dv)) result.fractureShardLifeSeconds = dv;
            else if (key == "fracture_shard_opacity" && ParseDouble(val, dv)) result.fractureShardOpacity = dv;
            else if (key == "fracture_shard_drag" && ParseDouble(val, dv)) result.fractureShardDrag = dv;
            else if (key == "fracture_front_ratio" && ParseDouble(val, dv)) result.fractureFrontRatio = dv;
            else if (key == "shock_rings" && ParseBool(val, bv)) result.shockRings = bv;
            else if (key == "vfx_style" && Ship::ParseVfxStyle(val, st)) result.vfxStyle = st;
            else if (key == "particle_mode" && Ship::ParseParticleMode(val, pm)) result.particleMode = pm;
            else if (key == "vfx_panel_open" && ParseBool(val, bv)) result.vfxPanelOpen = bv;
        } else if (section.starts_with("vfx.")) {
            Ship::VfxStyle st{};
            if (!Ship::ParseVfxStyle(std::string_view(section).substr(4), st)) continue;
            double dv{};
            if (!ParseDouble(val, dv)) continue;
            auto& target = result.vfxParams[size_t(st)];
            for (auto const& d : kVfxParamDescs) {
                if (d.key == key) {
                    d.accessor(target) = float(dv);
                    break;
                }
            }
        }
    }
    // Unversioned files used a 4-cell base length. Convert only explicit values, after reading both keys.
    if (savedShipScale) result.shipScale = *savedShipScale * (legacyShipScale ? 10.0 : 1.0);
    if (legacyShipTurnSpeed) {
        if (!savedShipTurnMin) result.shipTurnSpeedMin = *legacyShipTurnSpeed;
        if (!savedShipTurnMax) result.shipTurnSpeedMax = *legacyShipTurnSpeed;
    }
    if (savedShipTurnMin) result.shipTurnSpeedMin = *savedShipTurnMin;
    if (savedShipTurnMax) result.shipTurnSpeedMax = *savedShipTurnMax;
    result.Clamp();
    return result;
}

void AppSettings::Write(std::ostream& out) const {
    AppSettings clean = *this;
    clean.Clamp();

    out << "# TerraEx2 参数存档 (自动恢复 / 便于读档写回 Ship::DefaultVfxParams)\n"
        << "[general]\n"
        << "lighting = " << (clean.lighting ? 1 : 0) << "\n"
        << "light_range = " << clean.lightRange << "\n"
        << "weathering = " << (clean.weathering ? 1 : 0) << "\n"
        << "sky_nebula = " << (clean.skyNebula ? 1 : 0) << "\n"
        << "sky_far = " << (clean.skyFar ? 1 : 0) << "\n"
        << "sky_near = " << (clean.skyNear ? 1 : 0) << "\n"
        << "sky_legacy = " << (clean.skyLegacy ? 1 : 0) << "\n"
        << "show_overlay = " << (clean.showOverlay ? 1 : 0) << "\n"
        << "camera_stabilize = " << (clean.cameraStabilize ? 1 : 0) << "\n"
        << "screen_shake = " << (clean.screenShake ? 1 : 0) << "\n"
        << std::fixed << std::setprecision(2)
        << "screen_shake_speed = " << clean.screenShakeSpeed << "\n"
        << "screen_shake_duration = " << clean.screenShakeDuration << "\n"
        << "screen_shake_max_radius = " << clean.screenShakeMaxRadius << "\n"
        << "ship_scale_version = 2\n"
        << "ship_scale = " << clean.shipScale << "\n"
        << "ship_speed = " << clean.shipSpeed << "\n"
        << "ship_turn_speed_min = " << clean.shipTurnSpeedMin << "\n"
        << "ship_turn_speed_max = " << clean.shipTurnSpeedMax << "\n"
        << "drill_attack_rate = " << clean.drillAttackRate << "\n"
        << "drill_strength = " << clean.drillStrength << "\n"
        << "drill_recoil = " << clean.drillRecoil << "\n"
        << "tile_hp = " << clean.tileHp << "\n"
        << "crack_fade_seconds = " << clean.crackFadeSeconds << "\n"
        << "fracture_play_speed = " << clean.fracturePlaySpeed << "\n"
        << "fracture_shard_count = " << clean.fractureShardCount << "\n"
        << "fracture_max_tiles = " << clean.fractureMaxTiles << "\n"
        << "fracture_shard_life_seconds = " << std::fixed << std::setprecision(2) << clean.fractureShardLifeSeconds << "\n"
        << "fracture_shard_opacity = " << std::fixed << std::setprecision(2) << clean.fractureShardOpacity << "\n"
        << "fracture_shard_drag = " << std::fixed << std::setprecision(2) << clean.fractureShardDrag << "\n"
        << "fracture_front_ratio = " << clean.fractureFrontRatio << "\n"
        << "shock_rings = " << (clean.shockRings ? 1 : 0) << "\n"
        << "vfx_style = " << Ship::VfxStyleKey(clean.vfxStyle) << "\n"
        << "particle_mode = " << Ship::ParticleModeKey(clean.particleMode) << "\n"
        << "vfx_panel_open = " << (clean.vfxPanelOpen ? 1 : 0) << "\n";

    for (size_t i = 0; i < size_t(Ship::VfxStyle::Count); ++i) {
        auto st = Ship::VfxStyle(i);
        auto const& vp = clean.vfxParams[i];
        out << "\n[vfx." << Ship::VfxStyleKey(st) << "]\n";
        for (auto const& d : kVfxParamDescs) {
            out << d.key << " = " << std::fixed << std::setprecision(2) << d.constAccessor(vp) << "\n";
        }
    }
}

bool AppSettings::Load(std::filesystem::path const& path, AppSettings& out) {
    std::ifstream in(path);
    if (!in) return false;
    out = Read(in);
    return true;
}

bool AppSettings::Save(std::filesystem::path const& path) const {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    auto tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        Write(out);
        out.flush();
        if (!out) return false;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        ec.clear();
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tmp, path, ec);
    }
    if (ec) {
        // Fallback: direct overwrite and clean up tmp.
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        Write(out);
        out.flush();
        std::error_code rmEc;
        std::filesystem::remove(tmp, rmEc);
        return bool(out);
    }
    return true;
}

std::filesystem::path DefaultSettingsPath() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buf).parent_path() / "terraex2_settings.ini";
    }
#endif
    return std::filesystem::current_path() / "terraex2_settings.ini";
}

} // namespace terraex2
