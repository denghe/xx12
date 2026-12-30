#pragma once
#include "camera_shake.h"
#include "ship.h"
#include <array>
#include <filesystem>
#include <iosfwd>
#include <string_view>

namespace terraex2 {

struct VfxParamDesc {
    std::string_view key;
    std::string_view label;
    float minVal;
    float maxVal;
    float step;
    bool isPercent; // true -> format as "0.84 (84%)", false -> format as "1.00x"
    float& (*accessor)(Ship::VfxParams&);
    float (*constAccessor)(Ship::VfxParams const&);

    double ToSlider(float value) const;
    float FromSlider(double sliderValue) const;
};

inline constexpr std::array<VfxParamDesc, 10> kVfxParamDescs{{
    {"density",         "碎石密度",     0.10f, 3.00f, 0.05f, false,
        [](Ship::VfxParams& p) -> float& { return p.density; },
        [](Ship::VfxParams const& p) { return p.density; }},
    {"debris_scale",    "碎石尺寸",     0.30f, 2.50f, 0.05f, false,
        [](Ship::VfxParams& p) -> float& { return p.debrisScale; },
        [](Ship::VfxParams const& p) { return p.debrisScale; }},
    {"burst_speed",     "飞溅速度",     0.25f, 2.50f, 0.05f, false,
        [](Ship::VfxParams& p) -> float& { return p.burstSpeed; },
        [](Ship::VfxParams const& p) { return p.burstSpeed; }},
    {"life_scale",      "持续时间",     0.25f, 2.50f, 0.05f, false,
        [](Ship::VfxParams& p) -> float& { return p.lifeScale; },
        [](Ship::VfxParams const& p) { return p.lifeScale; }},
    {"fog_density",     "浓雾密度",     0.00f, 3.00f, 0.05f, false,
        [](Ship::VfxParams& p) -> float& { return p.fogDensity; },
        [](Ship::VfxParams const& p) { return p.fogDensity; }},
    {"fog_scale",       "浓雾范围",     0.30f, 2.50f, 0.05f, false,
        [](Ship::VfxParams& p) -> float& { return p.fogScale; },
        [](Ship::VfxParams const& p) { return p.fogScale; }},
    {"fog_alpha",       "浓雾透明度",   0.00f, 1.00f, 0.02f, true,
        [](Ship::VfxParams& p) -> float& { return p.fogAlpha; },
        [](Ship::VfxParams const& p) { return p.fogAlpha; }},
    {"fog_front_alpha", "前景雾透明度", 0.00f, 1.00f, 0.02f, true,
        [](Ship::VfxParams& p) -> float& { return p.fogFrontAlpha; },
        [](Ship::VfxParams const& p) { return p.fogFrontAlpha; }},
    {"spark_intensity", "火花强度",     0.00f, 3.00f, 0.05f, false,
        [](Ship::VfxParams& p) -> float& { return p.sparkIntensity; },
        [](Ship::VfxParams const& p) { return p.sparkIntensity; }},
    {"shake_scale",     "震屏冲击",     0.00f, 2.50f, 0.05f, false,
        [](Ship::VfxParams& p) -> float& { return p.shakeScale; },
        [](Ship::VfxParams const& p) { return p.shakeScale; }},
}};

struct AppSettings {
    bool lighting{true};
    int lightRange{20};
    bool weathering{true};
    bool skyNebula{true};
    bool skyFar{true};
    bool skyNear{true};
    bool skyLegacy{false};
    bool showOverlay{false};
    bool cameraStabilize{true};
    bool screenShake{true};
    double screenShakeSpeed{CameraShake::DefaultSpeedPxPerSecond};
    double screenShakeDuration{0.25}; // shake duration in seconds (0.10 .. 1.50, unrestricted step)
    int screenShakeMaxRadius{CameraShake::DefaultRadiusPx}; // maximum distance from the unshaken camera in pixels
    double shipScale{Ship::DefaultSizeScale};
    double shipSpeed{Ship::DefaultSpeedScale};
    double shipTurnSpeedMin{Ship::DefaultTurnSpeedScale};
    double shipTurnSpeedMax{Ship::DefaultTurnSpeedScale};
    double drillAttackRate{Ship::DefaultDrillRate};
    int drillStrength{Ship::DefaultDrillStrength};
    double drillRecoil{Ship::DefaultDrillRecoil};
    int tileHp{Ship::DefaultTileHp};
    double crackFadeSeconds{Ship::DefaultCrackFadeSeconds}; // hold + smooth fade-out max duration (1.0 .. 300.0 s)
    double fracturePlaySpeed{Ship::DefaultFracturePlaySpeed}; // tile fracture & particle playback speed (0.01 .. 2.00x)
    int fractureShardCount{Ship::DefaultFractureShards}; // exact Voronoi polygons per shattered tile (10 .. 500)
    int fractureMaxTiles{Ship::DefaultFractureTiles}; // max live shattered tiles with polygon shards (100 .. 20000)
    double fractureShardLifeSeconds{Ship::DefaultFractureShardLifeSeconds}; // polygon shard lifetime in seconds (0.5 .. 60.0)
    double fractureShardOpacity{Ship::DefaultFractureShardOpacity}; // polygon shard opacity (0.0 .. 1.0)
    double fractureShardDrag{Ship::DefaultFractureShardDrag}; // polygon shard linear flight damping (1/s, 0 .. 20)
    double fractureFrontRatio{Ship::DefaultFractureFrontRatio}; // fraction of fracture shards drawn in front of ship (0.0 .. 1.0)
    bool shockRings{false}; // expanding shatter shockwave rings (光圈爆开)
    Ship::VfxStyle vfxStyle{Ship::VfxStyle::Fracture};
    Ship::ParticleMode particleMode{Ship::ParticleMode::GpuQuarterRt};
    bool vfxPanelOpen{false};
    std::array<Ship::VfxParams, size_t(Ship::VfxStyle::Count)> vfxParams{
        Ship::DefaultVfxParams(Ship::VfxStyle::Sandstorm),
        Ship::DefaultVfxParams(Ship::VfxStyle::Molten),
        Ship::DefaultVfxParams(Ship::VfxStyle::Crystal),
        Ship::DefaultVfxParams(Ship::VfxStyle::Classic),
        Ship::DefaultVfxParams(Ship::VfxStyle::Minimal),
        Ship::DefaultVfxParams(Ship::VfxStyle::Fracture)
    };

    void Clamp();
    static AppSettings Read(std::istream& in);
    void Write(std::ostream& out) const;
    static bool Load(std::filesystem::path const& path, AppSettings& out);
    bool Save(std::filesystem::path const& path) const;
};

std::filesystem::path DefaultSettingsPath();

} // namespace terraex2
