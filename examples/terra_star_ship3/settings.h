#pragma once
#include "xx_lmdb.h"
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
};

struct FractureSettings {
    float crackCells = 6.f;
    float crackBranches = 5.f;
    float crackJaggedness = 1.f;
    float crackWidth = 1.f;
    float crackHighlight = 1.f;
    float debrisSpeed = 1.f;
    float debrisSpin = 1.f;
    float debrisPlayback = 1.f;
    float debrisShrink = .8f;
    float debrisLife = .45f;
    float debrisFlashTime = .12f;
    float debrisFlash = 1.f;
    float debrisShadow = 1.f;

    static FractureSettings Read(std::istream& in);
    void Write(std::ostream& out) const;
};

// LMDB store for the single settings.mdb file (ship tuning + fracture effects).
struct SettingsStore {
    xx::LMDB lmdb;

    void Open(std::filesystem::path const& path);
    bool Ready() const { return lmdb.Ready(); }
    ShipSettings LoadShip() const;
    void SaveShip(ShipSettings const& value) const;
    FractureSettings LoadFracture() const;
    void SaveFracture(FractureSettings const& value) const;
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

struct FractureSetting {
    std::string_view group, caption, key;
    SliderRange range;
    float& (*get)(FractureSettings&);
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

inline constexpr FractureSetting fractureSettings[] = {
    {"裂痕", "分块数量", "crack_cells", {3,10,1}, [](FractureSettings& s) -> float& { return s.crackCells; }},
    {"裂痕", "分支数量", "crack_branches", {0,12,1}, [](FractureSettings& s) -> float& { return s.crackBranches; }},
    {"裂痕", "曲折程度", "crack_jagged", {0,2,.05f}, [](FractureSettings& s) -> float& { return s.crackJaggedness; }},
    {"裂痕", "裂痕粗细", "crack_width", {.4f,2,.05f}, [](FractureSettings& s) -> float& { return s.crackWidth; }},
    {"裂痕", "高光强度", "crack_highlight", {0,2,.05f}, [](FractureSettings& s) -> float& { return s.crackHighlight; }},
    {"碎片", "播放速度", "debris_playback", {.01f,3,.01f}, [](FractureSettings& s) -> float& { return s.debrisPlayback; }},
    {"碎片", "飞散速度", "debris_speed", {.2f,2.5f,.05f}, [](FractureSettings& s) -> float& { return s.debrisSpeed; }},
    {"碎片", "旋转速度", "debris_spin", {0,2.5f,.05f}, [](FractureSettings& s) -> float& { return s.debrisSpin; }},
    {"碎片", "收缩幅度", "debris_shrink", {0,1,.05f}, [](FractureSettings& s) -> float& { return s.debrisShrink; }},
    {"碎片", "存活时间", "debris_life", {.15f,1.2f,.05f}, [](FractureSettings& s) -> float& { return s.debrisLife; }},
    {"碎片", "闪光时间", "debris_flash_time", {.02f,.35f,.01f}, [](FractureSettings& s) -> float& { return s.debrisFlashTime; }},
    {"碎片", "闪光强度", "debris_flash", {0,2,.05f}, [](FractureSettings& s) -> float& { return s.debrisFlash; }},
    {"碎片", "阴影浓度", "debris_shadow", {0,2,.05f}, [](FractureSettings& s) -> float& { return s.debrisShadow; }},
};

} // namespace terra_star
