#pragma once
#include <filesystem>
#include <iosfwd>
#include <string_view>

namespace terra_star {

// Matches the exhaust shader's constant buffer.
struct ExhaustTuning {
    float length = 1.f;
    float width = 1.f;
    float flare = 1.f;
    float tailFadeStart = .86f;
    float tailFadeEnd = 1.f;
    float noiseScale = 1.f;
    float noiseDrift = .10f;
    float fireSharpness = .72f;
    float glow = .30f;
    float tipRound = .64f;
    float opacity = 1.f;
    float reserved{};
};
static_assert(sizeof(ExhaustTuning) == 48);

struct DrillTuning {
    float rotationFramesPerSecond = 50.f; // 24 frames per quarter-turn on Miner 07
    float damage = 1.f;
    float hitsPerSecond = 10.f;

    // Continuous contact starting with an empty hit phase.
    int TicksToBreak(int health) const;
};

struct ShipSettings {
    ExhaustTuning exhaust;
    DrillTuning drill;

    void FixFadeRange(bool movedEnd = false);
    static ShipSettings Read(std::istream& in);
    void Write(std::ostream& out) const;
    static ShipSettings Load(std::filesystem::path const& path);
    void Save(std::filesystem::path const& path) const;
};

struct SliderRange {
    float min, max, step;
    int decimals = step < 1 ? 2 : 0;
    double Normalize(float value) const;
    float FromSlider(double value) const;
};

struct Setting {
    std::string_view group, caption, key;
    SliderRange range;
    float& (*get)(ShipSettings&);
};

// A single list determines the controls, their order, and the on-disk keys.
inline constexpr Setting settings[] = {
    {"钻头", "转速 (帧/秒)", "drill_speed", {5,180,1}, [](ShipSettings& s) -> float& { return s.drill.rotationFramesPerSecond; }},
    {"钻头", "单次破坏力", "drill_damage", {1,10,1}, [](ShipSettings& s) -> float& { return s.drill.damage; }},
    {"钻头", "每秒破坏次数", "drill_hps", {1,30,1}, [](ShipSettings& s) -> float& { return s.drill.hitsPerSecond; }},
    {"尾焰形状", "长度", "length", {.55f,2,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.length; }},
    {"尾焰形状", "宽度", "width", {.45f,2.2f,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.width; }},
    {"尾焰形状", "扩散", "flare", {.25f,2.5f,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.flare; }},
    {"尾焰形状", "渐隐起点", "fade_start", {.35f,.98f,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.tailFadeStart; }},
    {"尾焰形状", "渐隐终点", "fade_end", {.45f,1,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.tailFadeEnd; }},
    {"尾焰形状", "末端圆度", "tip_round", {.2f,1.2f,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.tipRound; }},
    {"尾焰细节", "噪声比例", "noise_scale", {.35f,2.5f,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.noiseScale; }},
    {"尾焰细节", "噪声流速", "noise_drift", {0,.35f,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.noiseDrift; }},
    {"尾焰细节", "锐度", "sharpness", {0,1,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.fireSharpness; }},
    {"尾焰细节", "辉光", "glow", {0,1,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.glow; }},
    {"尾焰细节", "不透明度", "opacity", {.1f,1,.01f}, [](ShipSettings& s) -> float& { return s.exhaust.opacity; }},
};

} // namespace terra_star
