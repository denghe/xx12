#pragma once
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
    bool showOverlay{false};
    bool cameraStabilize{false};
    bool screenShake{true};
    double screenShakeStrength{6.0}; // max amplitude in pixels (0.0 .. 48.0)
    double screenShakeDuration{0.30}; // trauma decay time in seconds (0.05 .. 1.50)
    double shipScale{1.0};
    double shipSpeed{1.0};
    double drillAttackRate{Ship::DefaultDrillRate};
    int drillStrength{Ship::DefaultDrillStrength};
    double drillRecoil{Ship::DefaultDrillRecoil};
    int tileHp{Ship::DefaultTileHp};
    double crackFadeSeconds{Ship::DefaultCrackFadeSeconds}; // hold + smooth fade-out max duration (1.0 .. 300.0 s)
    Ship::VfxStyle vfxStyle{Ship::VfxStyle::Sandstorm};
    Ship::ParticleMode particleMode{Ship::ParticleMode::GpuQuarterRt};
    bool vfxPanelOpen{false};
    std::array<Ship::VfxParams, size_t(Ship::VfxStyle::Count)> vfxParams{
        Ship::DefaultVfxParams(Ship::VfxStyle::Sandstorm),
        Ship::DefaultVfxParams(Ship::VfxStyle::Molten),
        Ship::DefaultVfxParams(Ship::VfxStyle::Crystal),
        Ship::DefaultVfxParams(Ship::VfxStyle::Classic),
        Ship::DefaultVfxParams(Ship::VfxStyle::Minimal)
    };

    void Clamp();
    static AppSettings Read(std::istream& in);
    void Write(std::ostream& out) const;
    static bool Load(std::filesystem::path const& path, AppSettings& out);
    bool Save(std::filesystem::path const& path) const;
};

std::filesystem::path DefaultSettingsPath();

} // namespace terraex2
