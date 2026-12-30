#include "game.h"
#include "xx_capture.h"
#include "xx_console.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <format>
#include <string_view>
#include <vector>

namespace terraex2 {
using namespace xx::literals;

namespace {

struct LightPanel final : xx::MouseEventHandlerNode {
    static constexpr uint32_t cTypeId{0x00009011};
    xx::S9 bg;

    LightPanel& Init(int64_t z_, xx::XY pos_, xx::XY anchor_, xx::XY size_, xx::S9Cfg const& cfg) {
        typeId = cTypeId;
        z = z_;
        position = pos_;
        anchor = anchor_;
        size = size_;
        bg.Set(cfg.frame, cfg.center, cfg.textureScale, cfg.color, 1.f);
        bg.anchor = 0;
        FillTrans();
        return *this;
    }

    int32_t OnMouseDown(int32_t) override { return 1; }
    int32_t OnMouseUp(int32_t) override { return 1; }

    void TransUpdate() override {
        MouseEventHandlerNode::TransUpdate();
        bg.SyncNode(worldMinXY, size, worldScale, alpha);
    }

    void Draw() override {
        bg.Draw();
    }
};

xx::Frame MakeCheckBoxIcon(bool checked) {
    constexpr int sz = 24;
    constexpr float radius = 5.f;
    constexpr float border = 1.5f;
    std::vector<xx::RGBA8> px(size_t(sz) * sz);
    float half = sz * 0.5f;
    float innerHalf = half - radius;
    xx::RGBA8 fill = checked ? xx::RGBA8{64, 138, 232, 255} : xx::RGBA8{20, 28, 42, 240};
    xx::RGBA8 stroke = checked ? xx::RGBA8{146, 202, 255, 255} : xx::RGBA8{96, 122, 158, 255};

    auto lerpU8 = [](uint8_t a, uint8_t b, float t) -> uint8_t {
        return uint8_t(std::clamp(a + (b - a) * t + 0.5f, 0.f, 255.f));
    };
    auto distSeg = [](float x, float y, float ax, float ay, float bx, float by) {
        float abx = bx - ax, aby = by - ay;
        float t = std::clamp(((x - ax) * abx + (y - ay) * aby) / (abx * abx + aby * aby), 0.f, 1.f);
        float dx = x - (ax + abx * t), dy = y - (ay + aby * t);
        return std::sqrt(dx * dx + dy * dy);
    };

    for (int y = 0; y < sz; ++y) {
        for (int x = 0; x < sz; ++x) {
            float fx = x + 0.5f, fy = y + 0.5f;
            float qx = std::abs(fx - half) - innerHalf;
            float qy = std::abs(fy - half) - innerHalf;
            float d = std::sqrt(std::max(qx, 0.f) * std::max(qx, 0.f) + std::max(qy, 0.f) * std::max(qy, 0.f))
                + std::min(std::max(qx, qy), 0.f) - radius;
            float outerA = std::clamp(0.5f - d, 0.f, 1.f);
            float borderT = std::clamp(d + border + 0.5f, 0.f, 1.f);
            float r = lerpU8(fill.r, stroke.r, borderT);
            float g = lerpU8(fill.g, stroke.g, borderT);
            float b = lerpU8(fill.b, stroke.b, borderT);
            float a = lerpU8(fill.a, stroke.a, borderT) * outerA;

            if (checked) {
                float d1 = distSeg(fx, fy, 5.8f, 12.2f, 10.2f, 16.8f);
                float d2 = distSeg(fx, fy, 10.2f, 16.8f, 18.4f, 7.6f);
                float mark = std::clamp(1.75f - std::min(d1, d2), 0.f, 1.f);
                r = r + (255.f - r) * mark;
                g = g + (255.f - g) * mark;
                b = b + (255.f - b) * mark;
            }
            float af = a / 255.f;
            px[size_t(y) * sz + x] = {
                uint8_t(std::clamp(r * af + 0.5f, 0.f, 255.f)),
                uint8_t(std::clamp(g * af + 0.5f, 0.f, 255.f)),
                uint8_t(std::clamp(b * af + 0.5f, 0.f, 255.f)),
                uint8_t(std::clamp(a + 0.5f, 0.f, 255.f))
            };
        }
    }
    xx::Frame f;
    f = xx::MakeShared<xx::Texture>(xx::LoadTexture(px.data(), sz, sz, xx::TextureFormat::RGBA8));
    f.tex->SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
    return f;
}

double LightRangeToSlider(int range) {
    return double(range - View::MinLightRange) / double(View::MaxLightRange - View::MinLightRange);
}

int SliderToLightRange(double v) {
    double r = double(View::MinLightRange) + std::clamp(v, 0.0, 1.0) * double(View::MaxLightRange - View::MinLightRange);
    return std::clamp(int(std::lround(r)), View::MinLightRange, View::MaxLightRange);
}

double ShipScaleToSlider(double s) {
    double clamped = std::clamp(s, Ship::MinSizeScale, Ship::MaxSizeScale);
    return std::log(clamped / Ship::MinSizeScale) / std::log(Ship::MaxSizeScale / Ship::MinSizeScale);
}

double SliderToShipScale(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = Ship::MinSizeScale * std::pow(Ship::MaxSizeScale / Ship::MinSizeScale, t);
    double step = s < 100.0 ? 1.0 : 10.0;
    return std::clamp(std::round(s / step) * step, Ship::MinSizeScale, Ship::MaxSizeScale);
}

double ShipSpeedToSlider(double s) {
    double clamped = std::clamp(s, Ship::MinSpeedScale, Ship::MaxSpeedScale);
    return std::log(clamped / Ship::MinSpeedScale) / std::log(Ship::MaxSpeedScale / Ship::MinSpeedScale);
}

double SliderToShipSpeed(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = Ship::MinSpeedScale * std::pow(Ship::MaxSpeedScale / Ship::MinSpeedScale, t);
    if (s < 2.0) s = std::round(s * 20.0) * 0.05;
    else s = std::round(s * 10.0) * 0.1;
    return std::clamp(s, Ship::MinSpeedScale, Ship::MaxSpeedScale);
}

double ShipTurnSpeedToSlider(double s) {
    double clamped = std::clamp(s, Ship::MinTurnSpeedScale, Ship::MaxTurnSpeedScale);
    return std::log(clamped / Ship::MinTurnSpeedScale) /
           std::log(Ship::MaxTurnSpeedScale / Ship::MinTurnSpeedScale);
}

double SliderToShipTurnSpeed(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = Ship::MinTurnSpeedScale *
               std::pow(Ship::MaxTurnSpeedScale / Ship::MinTurnSpeedScale, t);
    if (s < 2.0) s = std::round(s * 20.0) * 0.05;
    else s = std::round(s * 10.0) * 0.1;
    return std::clamp(s, Ship::MinTurnSpeedScale, Ship::MaxTurnSpeedScale);
}

constexpr double kMinShakeSpeed = CameraShake::MinSpeedPxPerSecond;
constexpr double kMaxShakeSpeed = CameraShake::MaxSpeedPxPerSecond;
constexpr double kMinShakeDuration = 0.10;
constexpr double kMaxShakeDuration = 1.50;

double ShakeSpeedToSlider(double s) {
    return std::clamp((s - kMinShakeSpeed) / (kMaxShakeSpeed - kMinShakeSpeed), 0.0, 1.0);
}

double SliderToShakeSpeed(double v) {
    double raw = kMinShakeSpeed + std::clamp(v, 0.0, 1.0) * (kMaxShakeSpeed - kMinShakeSpeed);
    return std::clamp(std::round(raw), kMinShakeSpeed, kMaxShakeSpeed);
}

double ShakeDurationToSlider(double d) {
    return std::clamp((d - kMinShakeDuration) / (kMaxShakeDuration - kMinShakeDuration), 0.0, 1.0);
}

double SliderToShakeDuration(double v) {
    double raw = kMinShakeDuration + std::clamp(v, 0.0, 1.0) * (kMaxShakeDuration - kMinShakeDuration);
    return std::clamp(raw, kMinShakeDuration, kMaxShakeDuration);
}

double ShakeRadiusToSlider(int radius) {
    return double(radius - CameraShake::MinRadiusPx) / (CameraShake::MaxRadiusPx - CameraShake::MinRadiusPx);
}

int SliderToShakeRadius(double v) {
    double range = CameraShake::MaxRadiusPx - CameraShake::MinRadiusPx;
    return CameraShake::MinRadiusPx + int(std::lround(std::clamp(v, 0.0, 1.0) * range));
}

double DrillRateToSlider(double rate) {
    double clamped = std::clamp(rate, Ship::MinDrillRate, Ship::MaxDrillRate);
    return std::log(clamped / Ship::MinDrillRate) / std::log(Ship::MaxDrillRate / Ship::MinDrillRate);
}

double SliderToDrillRate(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double r = Ship::MinDrillRate * std::pow(Ship::MaxDrillRate / Ship::MinDrillRate, t);
    return std::clamp(std::round(r), Ship::MinDrillRate, Ship::MaxDrillRate);
}

double DrillStrengthToSlider(int strength) {
    double clamped = std::clamp(double(strength), double(Ship::MinDrillStrength), double(Ship::MaxDrillStrength));
    return std::log(clamped / double(Ship::MinDrillStrength)) /
           std::log(double(Ship::MaxDrillStrength) / double(Ship::MinDrillStrength));
}

int SliderToDrillStrength(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = double(Ship::MinDrillStrength) *
               std::pow(double(Ship::MaxDrillStrength) / double(Ship::MinDrillStrength), t);
    return std::clamp(int(std::lround(s)), Ship::MinDrillStrength, Ship::MaxDrillStrength);
}

double DrillRecoilToSlider(double recoil) {
    return std::clamp((recoil - Ship::MinDrillRecoil) / (Ship::MaxDrillRecoil - Ship::MinDrillRecoil), 0.0, 1.0);
}

double SliderToDrillRecoil(double v) {
    double raw = Ship::MinDrillRecoil + std::clamp(v, 0.0, 1.0) * (Ship::MaxDrillRecoil - Ship::MinDrillRecoil);
    return std::clamp(std::round(raw * 2.0) * 0.5, Ship::MinDrillRecoil, Ship::MaxDrillRecoil);
}

double TileHpToSlider(int hp) {
    double clamped = std::clamp(double(hp), double(Ship::MinTileHp), double(Ship::MaxTileHp));
    return std::log(clamped / double(Ship::MinTileHp)) /
           std::log(double(Ship::MaxTileHp) / double(Ship::MinTileHp));
}

int SliderToTileHp(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double h = double(Ship::MinTileHp) *
               std::pow(double(Ship::MaxTileHp) / double(Ship::MinTileHp), t);
    return std::clamp(int(std::lround(h)), Ship::MinTileHp, Ship::MaxTileHp);
}

double CrackFadeToSlider(double seconds) {
    double clamped = std::clamp(seconds, Ship::MinCrackFadeSeconds, Ship::MaxCrackFadeSeconds);
    return std::log(clamped / Ship::MinCrackFadeSeconds) /
           std::log(Ship::MaxCrackFadeSeconds / Ship::MinCrackFadeSeconds);
}

double SliderToCrackFade(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = Ship::MinCrackFadeSeconds * std::pow(Ship::MaxCrackFadeSeconds / Ship::MinCrackFadeSeconds, t);
    if (s < 10.0) s = std::round(s * 2.0) * 0.5;
    else if (s < 60.0) s = std::round(s);
    else s = std::round(s / 5.0) * 5.0;
    return std::clamp(s, Ship::MinCrackFadeSeconds, Ship::MaxCrackFadeSeconds);
}

std::string FormatCrackFadeLabel(double seconds) {
    double s = std::clamp(seconds, Ship::MinCrackFadeSeconds, Ship::MaxCrackFadeSeconds);
    if (s < 10.0) return std::format("裂纹消融: {:.1f} 秒", s);
    if (s < 60.0) return std::format("裂纹消融: {:.0f} 秒", s);
    int total = int(std::lround(s));
    int mins = total / 60;
    int secs = total % 60;
    return std::format("裂纹消融: {}分{:02d}秒", mins, secs);
}

double FractureSpeedToSlider(double speed) {
    double clamped = std::clamp(speed, Ship::MinFracturePlaySpeed, Ship::MaxFracturePlaySpeed);
    return std::log(clamped / Ship::MinFracturePlaySpeed) /
           std::log(Ship::MaxFracturePlaySpeed / Ship::MinFracturePlaySpeed);
}

double SliderToFractureSpeed(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = Ship::MinFracturePlaySpeed *
               std::pow(Ship::MaxFracturePlaySpeed / Ship::MinFracturePlaySpeed, t);
    if (s < 0.2) s = std::round(s * 100.0) * 0.01;
    else if (s < 1.0) s = std::round(s * 20.0) * 0.05;
    else s = std::round(s * 10.0) * 0.1;
    return std::clamp(s, Ship::MinFracturePlaySpeed, Ship::MaxFracturePlaySpeed);
}

double FractureShardsToSlider(int count) {
    double clamped = std::clamp(double(count), double(Ship::MinFractureShards), double(Ship::MaxFractureShards));
    return std::log(clamped / double(Ship::MinFractureShards)) /
           std::log(double(Ship::MaxFractureShards) / double(Ship::MinFractureShards));
}

int SliderToFractureShards(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double raw = double(Ship::MinFractureShards) *
                 std::pow(double(Ship::MaxFractureShards) / double(Ship::MinFractureShards), t);
    if (raw < 50.0) raw = std::round(raw);
    else if (raw < 150.0) raw = std::round(raw * 0.2) * 5.0;
    else raw = std::round(raw * 0.1) * 10.0;
    return std::clamp(int(std::lround(raw)), Ship::MinFractureShards, Ship::MaxFractureShards);
}

double FractureTilesToSlider(int count) {
    double clamped = std::clamp(double(count), double(Ship::MinFractureTiles), double(Ship::MaxFractureTiles));
    return std::log(clamped / double(Ship::MinFractureTiles)) /
           std::log(double(Ship::MaxFractureTiles) / double(Ship::MinFractureTiles));
}

int SliderToFractureTiles(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double raw = double(Ship::MinFractureTiles) *
                 std::pow(double(Ship::MaxFractureTiles) / double(Ship::MinFractureTiles), t);
    if (raw < 500.0) raw = std::round(raw / 10.0) * 10.0;
    else if (raw < 2000.0) raw = std::round(raw / 50.0) * 50.0;
    else raw = std::round(raw / 100.0) * 100.0;
    return std::clamp(int(std::lround(raw)), Ship::MinFractureTiles, Ship::MaxFractureTiles);
}

double FractureShardLifeToSlider(double seconds) {
    double clamped = std::clamp(seconds, Ship::MinFractureShardLifeSeconds, Ship::MaxFractureShardLifeSeconds);
    return std::log(clamped / Ship::MinFractureShardLifeSeconds) /
           std::log(Ship::MaxFractureShardLifeSeconds / Ship::MinFractureShardLifeSeconds);
}

double SliderToFractureShardLife(double v) {
    double t = std::clamp(v, 0.0, 1.0);
    double s = Ship::MinFractureShardLifeSeconds *
               std::pow(Ship::MaxFractureShardLifeSeconds / Ship::MinFractureShardLifeSeconds, t);
    if (s < 10.0) s = std::round(s * 2.0) * 0.5;
    else s = std::round(s);
    return std::clamp(s, Ship::MinFractureShardLifeSeconds, Ship::MaxFractureShardLifeSeconds);
}

double SliderToFractureShardOpacity(double v) {
    double raw = std::round(std::clamp(v, 0.0, 1.0) * 100.0) * 0.01;
    return std::clamp(raw, Ship::MinFractureShardOpacity, Ship::MaxFractureShardOpacity);
}

double FractureShardDragToSlider(double drag) {
    double span = Ship::MaxFractureShardDrag - Ship::MinFractureShardDrag;
    return std::clamp((drag - Ship::MinFractureShardDrag) / span, 0.0, 1.0);
}

double SliderToFractureShardDrag(double v) {
    double raw = Ship::MinFractureShardDrag + std::clamp(v, 0.0, 1.0) * (Ship::MaxFractureShardDrag - Ship::MinFractureShardDrag);
    return std::clamp(std::round(raw * 100.0) * 0.01, Ship::MinFractureShardDrag, Ship::MaxFractureShardDrag);
}

std::string_view VfxStyleShortName(Ship::VfxStyle style) {
    switch (style) {
    case Ship::VfxStyle::Sandstorm: return "沙暴漫天";
    case Ship::VfxStyle::Molten:    return "熔岩爆裂";
    case Ship::VfxStyle::Crystal:   return "晶石迸溅";
    case Ship::VfxStyle::Classic:   return "经典碎石";
    case Ship::VfxStyle::Minimal:   return "极简轻量";
    case Ship::VfxStyle::Fracture:  return "裂纹崩解";
    default:                        return "沙暴漫天";
    }
}

std::string FormatParamLabel(VfxParamDesc const& d, float value) {
    if (d.isPercent) {
        return std::format("{}: {:.2f} ({:.0f}%)", d.label, value, value * 100.f);
    }
    return std::format("{}: {:.2f}x", d.label, value);
}

std::string FileNameUtf8(std::filesystem::path const& p) {
    auto u8 = p.filename().u8string();
    return std::string(u8.begin(), u8.end());
}

void ApplyRockPreviewCarves(Terrain& world) {
    struct Stroke { double ax, ay, bx, by, radius; };
    // Keep the original connected passages, then apply a deterministic
    // low-resolution clearing mask around the preview camera. The mask only
    // chooses where terrain is removed; bevels, stars and material remain on
    // the normal Terrain/View paths.
    constexpr double centerX = 580.0;
    constexpr double centerY = 0.0;
    constexpr int firstX = -57;
    constexpr int firstY = -32;
    constexpr std::string_view layout[]{
        ".......###################################............................................",
        ".......######################################.........................................",
        ".......######################################.#.......................................",
        ".......###################...##################...#...................................",
        "......###################....###################..#...................................",
        "......################.........###################....................................",
        "......###############............###################....#.............................",
        "......##############.....###.......####################.#...#.........................",
        ".....##############......######......####################...#.........................",
        ".....#############......#########......#####################..........................",
        ".....############.....############.......######################.......................",
        "....############.....###############......#####################...#...................",
        "....###########.....##################......####################..#...................",
        "...###########.....####################.......###################.....................",
        "...##########.....#####################..........#.##############.....................",
        "...#########.....###########################.........############.....................",
        "...########.....##############################........###########.....................",
        "..#######......#################################.......##########.....................",
        "..######......#################....################......########.....................",
        "..#####......#################.......##############......########.#...................",
        ".######.....################...........#############.#....#######.#...................",
        "#####......################.....##.....#############.#....#######.....................",
        "#.##.....#################.....###......###########......########.....................",
        "........#################.....######....##########.......########...#.................",
        "......##################.....########...########.......##########...#.................",
        "....###################.....#########.....##.#.......############....................",
        "######################.....###########.............###############....................",
        "#####################.....#############.........###################...................",
        "###################......##############......######################...................",
        "##################......#################...###########...#########...................",
        "#################......################################...#########...................",
        "#################.....#############################.....###########.#.................",
        "################.....##########################.........#.#########.#.................",
        "###############.....###################..##.............###########...................",
        "#...##########.....####################.............##############....................",
        "#.#.#########.....############..................###################...................",
        "..##########.....############...............#####################.#...................",
        "...########.....############............#########################.....................",
        "#..########....###########.....####..##########################.#.....................",
        "#..######.....###########.....################################..#.....................",
        "...#######....##########.....################################.........................",
        "#.########....#########.....##############################............................",
        "##########.................##############################.............................",
        "############.............##########################..##...#...........................",
        "#############...........######################....#.......#...........................",
        "#############....#..#####################..#..........................................",
        "#######################################.#.......#...#................................",
        "##################################.###..#...#...#.....................................",
        "#################################...#.......#.........................................",
        "#################################.....................................................",
        "#################################.....................................................",
        "###############################...#...................................................",
        ".########################.#.......#...................................................",
        "....#################.................................................................",
        "....##################..#.............................................................",
        "......#################.#...#.........................................................",
        "........################....#.........................................................",
        ".........#.###############............................................................",
        "............###############...#.......................................................",
    };
    std::vector<Stroke> clearing;
    for (int row = 0; row < int(sizeof(layout) / sizeof(layout[0])); ++row) {
        auto line = layout[row];
        int x = 0;
        while (x < int(line.size())) {
            while (x < int(line.size()) && line[size_t(x)] == '#') ++x;
            if (x >= int(line.size())) break;
            int begin = x++;
            while (x < int(line.size()) && line[size_t(x)] == '.') ++x;
            int end = x - 1;
            clearing.push_back({
                double(firstX + begin) + 0.5 + centerX,
                double(firstY + row) + 0.5 + centerY,
                double(firstX + end) + 0.5 + centerX,
                double(firstY + row) + 0.5 + centerY,
                0.85
            });
        }
    }
    for (auto const& s : clearing) {
        world.EraseStroke(world.homeX + s.ax, world.homeY + s.ay,
                          world.homeX + s.bx, world.homeY + s.by, s.radius);
    }
}

} // namespace

void Game::Init() {
    title = rockPreview
        ? "TerraEx2 Rock Preview"
        : "TerraEx2 (1073741824x1073741824 星空)  |  WASD/方向键/左键驾驶  按住空格20x加速/钻进  Shift+左键笔刷  右键拖动  滚轮缩放  1/Home 聚焦  2-5 档位  V 切特效  P 参数面板  L 光照  E 风化  C 轮廓  R 重置  F 全图  `/H 界面";
    auto monitor = xx::SystemWindow::PrimaryMonitorSize();
    int w = std::min(1600, std::max(960, monitor.width - 128));
    int h = std::min(960, std::max(600, monitor.height - 160));
    designSize = {float(w), float(h)};
    windowSize = capturePath.empty() ? designSize : xx::XY{1920.f, 1080.f};
    minSize = {720, 480};
    clearColor = 0x040710_rgb;
    outputConfig.vsync = false;
    outputConfig.mode = capturePath.empty() ? xx::DX12OutputMode::Auto : xx::DX12OutputMode::SDR;
    autoLoadSysFont = false;
}

double Game::MinZoom() const {
    return minScale * std::min(1.0, std::max(1e-6, double(xx::GameBase::scale)));
}

double Game::MaxZoom() const {
    return maxScale * std::max(1.0, double(xx::GameBase::scale));
}

void Game::ClampCamera() {
    scale = std::clamp(scale, MinZoom(), MaxZoom());
    camX = std::clamp(camX, 0.0, double(Terrain::MapSize));
    camY = std::clamp(camY, 0.0, double(Terrain::MapSize));
}

void Game::ResetCameraStabilizer() {
    camStableInit = false;
    prevTargetX = camX;
    prevTargetY = camY;
    camVelX = camVelY = 0.0;
    camStableVelX = camStableVelY = 0.0;
}

void Game::ZoomTo(double targetScale, xx::XY anchor) {
    auto [wx, wy] = ScreenToWorld(anchor);
    scale = std::clamp(targetScale, MinZoom(), MaxZoom());
    camX = wx - (double(anchor.x) - double(windowSize.x) * 0.5) / scale;
    camY = wy - (double(anchor.y) - double(windowSize.y) * 0.5) / scale;
    lastDigPos.reset();
    ClampCamera();
    if (followShip) {
        camOffset = {camX - ship.pose.position.x, camY - ship.pose.position.y};
        prevTargetX = camX;
        prevTargetY = camY;
    }
}

void Game::Home() {
    followShip = true;
    camOffset = {};
    camX = ship.pose.position.x;
    camY = ship.pose.position.y;
    scale = std::clamp(double(windowSize.y) / (ship.LengthCells() * 12.0), MinZoom(), MaxZoom());
    lastDigPos.reset();
    ClampCamera();
    ResetCameraStabilizer();
}

double Game::FitScale() const {
    double margin = std::max(32.0, std::min(double(windowSize.x), double(windowSize.y)) * 0.06);
    return std::clamp((std::min(double(windowSize.x), double(windowSize.y)) - margin) / double(Terrain::MapSize), MinZoom(), MaxZoom());
}

void Game::FitWholeMap() {
    followShip = false;
    camX = double(Terrain::MapSize) * 0.5;
    camY = double(Terrain::MapSize) * 0.5;
    scale = FitScale();
    lastDigPos.reset();
    ClampCamera();
    ResetCameraStabilizer();
}

void Game::SetScalePreset(int slot) {
    double t = std::clamp(double(slot - 1) / 4.0, 0.0, 1.0);
    double fit = FitScale();
    double hi = MaxZoom();
    double targetScale = (slot <= 1) ? hi : (slot >= 5 ? fit : hi * std::pow(fit / hi, t));
    xx::XY anchor = mousePos.IsOutOfEdge(windowSize) ? windowSize * 0.5f : mousePos;
    ZoomTo(targetScale, anchor);
}

std::pair<double, double> Game::ScreenToWorld(xx::XY p) const {
    return {
        camX + (double(p.x) - double(windowSize.x) * 0.5) / scale,
        camY + (double(p.y) - double(windowSize.y) * 0.5) / scale
    };
}

double Game::BrushWorldRadius() const {
    if (brushLevel == 0) return std::max(0.5, 0.5 / std::min(scale, 1.0));
    double displayScale = std::max(0.1, double(xx::GameBase::scale));
    double px = 12.0 * std::pow(1.45, double(brushLevel - 1)) * displayScale;
    return std::max(0.5, px / scale);
}

bool Game::PointerOverUI() const {
    auto vfx = vfxStyleList.Lock();
    if (vfx && vfx->IsOpen()) return true;
    auto pm = particleModeList.Lock();
    if (pm && pm->IsOpen()) return true;
    auto panel = uiPanel.Lock();
    if (panel && panel->IsShown() && panel->PosInArea(mousePos)) return true;
    auto vp = vfxPanel.Lock();
    if (vp && vp->IsShown() && vp->PosInArea(mousePos)) return true;
    return false;
}

AppSettings Game::SnapshotSettings() const {
    AppSettings s{};
    s.lighting = view.lightingEnabled;
    s.lightRange = view.lightRange;
    s.weathering = view.weatheringEnabled;
    s.skyNebula = view.skyNebulaEnabled;
    s.skyFar = view.skyFarEnabled;
    s.skyNear = view.skyNearEnabled;
    s.skyLegacy = view.skyLegacy;
    s.showOverlay = showOverlay;
    s.cameraStabilize = cameraStabilize;
    s.screenShake = screenShake;
    s.screenShakeSpeed = screenShakeSpeed;
    s.screenShakeDuration = screenShakeDuration;
    s.screenShakeMaxRadius = cameraShake.RadiusPx();
    s.shipScale = ship.sizeScale;
    s.shipSpeed = ship.speedScale;
    s.shipTurnSpeedMin = ship.turnSpeedMinScale;
    s.shipTurnSpeedMax = ship.turnSpeedMaxScale;
    s.drillAttackRate = ship.drillAttackRate;
    s.drillStrength = ship.drillStrength;
    s.drillRecoil = ship.drillRecoil;
    s.tileHp = ship.tileHp;
    s.crackFadeSeconds = ship.crackFadeMaxSeconds;
    s.fracturePlaySpeed = ship.fracturePlaySpeed;
    s.fractureShardCount = ship.fractureShardCount;
    s.fractureMaxTiles = ship.fractureMaxTiles;
    s.fractureShardLifeSeconds = ship.fractureShardLifeSeconds;
    s.fractureShardOpacity = ship.fractureShardOpacity;
    s.fractureShardDrag = ship.fractureShardDrag;
    s.fractureFrontRatio = ship.fractureFrontRatio;
    s.shockRings = ship.shockRingsEnabled;
    s.vfxStyle = ship.vfxStyle;
    s.particleMode = particleMode;
    s.vfxPanelOpen = vfxPanelOpen;
    s.vfxParams = ship.vfxParams;
    s.Clamp();
    return s;
}

void Game::ApplySettings(AppSettings const& s, bool adjustCamera) {
    AppSettings clean = s;
    clean.Clamp();
    view.SetLighting(clean.lighting, clean.lightRange);
    view.SetWeathering(clean.weathering);
    view.SetSkyLayers(clean.skyNebula, clean.skyFar, clean.skyNear, clean.skyLegacy);
    showOverlay = clean.showOverlay;
    cameraStabilize = clean.cameraStabilize;
    screenShake = clean.screenShake;
    screenShakeSpeed = clean.screenShakeSpeed;
    screenShakeDuration = clean.screenShakeDuration;
    cameraShake.Reset();
    cameraShake.SetRadiusPx(clean.screenShakeMaxRadius);
    ResetCameraStabilizer();
    double oldScale = ship.sizeScale;
    if (adjustCamera) {
        ship.SetSizeScale(world, clean.shipScale);
        if (followShip && std::abs(ship.sizeScale - oldScale) > 1e-6) {
            scale = std::clamp(scale * (oldScale / ship.sizeScale), MinZoom(), MaxZoom());
            camOffset *= (ship.sizeScale / oldScale);
            ClampCamera();
        }
    } else {
        ship.sizeScale = clean.shipScale;
    }
    ship.SetSpeedScale(clean.shipSpeed);
    ship.SetTurnSpeedScales(clean.shipTurnSpeedMin, clean.shipTurnSpeedMax);
    ship.drillAttackRate = clean.drillAttackRate;
    ship.drillStrength = clean.drillStrength;
    ship.drillRecoil = clean.drillRecoil;
    ship.SetTileHp(clean.tileHp);
    ship.crackFadeMaxSeconds = clean.crackFadeSeconds;
    ship.fracturePlaySpeed = clean.fracturePlaySpeed;
    ship.fractureShardCount = clean.fractureShardCount;
    ship.fractureMaxTiles = clean.fractureMaxTiles;
    ship.fractureShardLifeSeconds = clean.fractureShardLifeSeconds;
    ship.fractureShardOpacity = clean.fractureShardOpacity;
    ship.fractureShardDrag = clean.fractureShardDrag;
    ship.fractureFrontRatio = clean.fractureFrontRatio;
    ship.SetShockRingsEnabled(clean.shockRings);
    ship.vfxParams = clean.vfxParams;
    if (adjustCamera) ship.SetVfxStyle(clean.vfxStyle);
    else ship.vfxStyle = clean.vfxStyle;
    particleMode = clean.particleMode;
    ship.SetUseGpuParticles(particleMode == Ship::ParticleMode::GpuQuarterRt);
    vfxPanelOpen = clean.vfxPanelOpen;
}

void Game::SetVfxStatus(std::string msg, xx::RGBA8 color) {
    vfxStatusStr = std::move(msg);
    if (auto l = vfxStatusLabel.Lock()) {
        l->SetText(vfxStatusStr);
        l->SetColor(color);
    }
}

void Game::SyncSaveButtonText() {
    if (auto btn = quickSaveBtn.Lock()) {
        btn->SetTextFTR(settingsDirty ? "存盘 *" : "存盘");
    }
}

void Game::MarkSettingsDirty() {
    if (syncingUi) return;
    settingsDirty = true;
    SyncSaveButtonText();
    SetVfxStatus("有未保存修改 (点击存盘保存)", {246, 214, 138, 255});
}

bool Game::SaveSettingsNow(bool updateStatus) {
    if (noSaveConfig || configPath.empty()) {
        settingsDirty = false;
        SyncSaveButtonText();
        return false;
    }
    bool ok = SnapshotSettings().Save(configPath);
    if (ok) {
        settingsDirty = false;
        SyncSaveButtonText();
        if (updateStatus) {
            SetVfxStatus(std::format("已存盘: {}", FileNameUtf8(configPath)), {146, 232, 186, 255});
        }
    } else if (updateStatus) {
        SetVfxStatus("存盘失败!", {255, 138, 132, 255});
    }
    return ok;
}

void Game::SetVfxPanelOpen(bool open, bool markDirty) {
    vfxPanelOpen = open;
    SyncVfxPanelLayout();
    if (auto btn = vfxPanelToggleBtn.Lock()) {
        btn->SetTextFTR(vfxPanelOpen ? "收起参数 <<" : "参数调节 >>");
    }
    if (markDirty) MarkSettingsDirty();
}

void Game::SyncVfxPanelLayout() {
    auto vp = vfxPanel.Lock();
    if (!vp) return;
    bool showSub = showHud && vfxPanelOpen;
    bool isFracture = (ship.vfxStyle == Ship::VfxStyle::Fracture);
    vp->SetVisibleRecursive(showSub);

    bool showFracture = showSub && isFracture;
    if (auto l = fractureShardLabel.Lock()) l->SetVisibleRecursive(showFracture);
    if (auto s = fractureShardSlider.Lock()) s->SetVisibleRecursive(showFracture);
    if (auto l = fractureMaxTilesLabel.Lock()) l->SetVisibleRecursive(showFracture);
    if (auto s = fractureMaxTilesSlider.Lock()) s->SetVisibleRecursive(showFracture);
    if (auto l = fractureFrontLabel.Lock()) l->SetVisibleRecursive(showFracture);
    if (auto s = fractureFrontSlider.Lock()) s->SetVisibleRecursive(showFracture);
    if (auto l = fractureShardLifeLabel.Lock()) l->SetVisibleRecursive(showFracture);
    if (auto s = fractureShardLifeSlider.Lock()) s->SetVisibleRecursive(showFracture);
    if (auto l = fractureShardOpacityLabel.Lock()) l->SetVisibleRecursive(showFracture);
    if (auto s = fractureShardOpacitySlider.Lock()) s->SetVisibleRecursive(showFracture);
    if (auto l = fractureShardDragLabel.Lock()) l->SetVisibleRecursive(showFracture);
    if (auto s = fractureShardDragSlider.Lock()) s->SetVisibleRecursive(showFracture);

    vp->FillTransRecursive();
}

void Game::SetParticleMode(Ship::ParticleMode mode, bool markDirty) {
    if (uint8_t(mode) >= uint8_t(Ship::ParticleMode::Count)) mode = Ship::ParticleMode::GpuQuarterRt;
    if (particleMode == mode) return;
    particleMode = mode;
    ship.SetUseGpuParticles(mode == Ship::ParticleMode::GpuQuarterRt);
    if (auto dd = particleModeList.Lock()) {
        if (dd->selectedIndex != int32_t(mode)) dd->SetSelectedIndex(int32_t(mode));
    }
    if (markDirty) MarkSettingsDirty();
}

void Game::SyncVfxParamControls() {
    bool prevSync = syncingUi;
    syncingUi = true;
    auto const& vp = ship.ActiveVfxParams();
    if (auto t = vfxPanelTitle.Lock()) {
        t->SetText(std::format("参数调节 - {}", VfxStyleShortName(ship.vfxStyle)));
    }
    for (size_t i = 0; i < kVfxParamDescs.size(); ++i) {
        auto const& d = kVfxParamDescs[i];
        float val = d.constAccessor(vp);
        if (auto lbl = vfxParamLabels[i].Lock()) {
            lbl->SetText(FormatParamLabel(d, val));
        }
        if (auto sl = vfxParamSliders[i].Lock()) {
            sl->SetValue(d.ToSlider(val));
            sl->FillTrans();
        }
    }
    SyncVfxPanelLayout();
    syncingUi = prevSync;
}

void Game::SyncAllControlsFromState() {
    bool prevSync = syncingUi;
    syncingUi = true;
    if (auto cb = lightCheck.Lock()) {
        cb->SetValue(view.lightingEnabled);
        cb->FillTransRecursive();
    }
    if (auto cb = weatherCheck.Lock()) {
        cb->SetValue(view.weatheringEnabled);
        cb->FillTransRecursive();
    }
    if (auto cb = skyNebulaCheck.Lock()) {
        cb->SetValue(view.skyNebulaEnabled);
        cb->FillTransRecursive();
    }
    if (auto cb = skyFarCheck.Lock()) {
        cb->SetValue(view.skyFarEnabled);
        cb->FillTransRecursive();
    }
    if (auto cb = skyNearCheck.Lock()) {
        cb->SetValue(view.skyNearEnabled);
        cb->FillTransRecursive();
    }
    if (auto cb = skyLegacyCheck.Lock()) {
        cb->SetValue(view.skyLegacy);
        cb->FillTransRecursive();
    }
    if (auto cb = overlayCheck.Lock()) {
        cb->SetValue(showOverlay);
        cb->FillTransRecursive();
    }
    if (auto cb = camStableCheck.Lock()) {
        cb->SetValue(cameraStabilize);
        cb->FillTransRecursive();
    }
    if (auto cb = camShakeCheck.Lock()) {
        cb->SetValue(screenShake);
        cb->FillTransRecursive();
    }
    if (auto sl = camShakeSpeedSlider.Lock()) {
        sl->SetValue(ShakeSpeedToSlider(screenShakeSpeed));
        sl->FillTrans();
    }
    if (auto sl = camShakeDurationSlider.Lock()) {
        sl->SetValue(ShakeDurationToSlider(screenShakeDuration));
        sl->FillTrans();
    }
    if (auto sl = camShakeRadiusSlider.Lock()) {
        sl->SetValue(ShakeRadiusToSlider(cameraShake.RadiusPx()));
        sl->FillTrans();
    }
    if (auto sl = lightRangeSlider.Lock()) {
        sl->SetValue(LightRangeToSlider(view.lightRange));
        sl->FillTrans();
    }
    if (auto sl = shipSizeSlider.Lock()) {
        sl->SetValue(ShipScaleToSlider(ship.sizeScale));
        sl->FillTrans();
    }
    if (auto sl = shipSpeedSlider.Lock()) {
        sl->SetValue(ShipSpeedToSlider(ship.speedScale));
        sl->FillTrans();
    }
    if (auto sl = shipTurnMinSlider.Lock()) {
        sl->SetValue(ShipTurnSpeedToSlider(ship.turnSpeedMinScale));
        sl->FillTrans();
    }
    if (auto sl = shipTurnMaxSlider.Lock()) {
        sl->SetValue(ShipTurnSpeedToSlider(ship.turnSpeedMaxScale));
        sl->FillTrans();
    }
    if (auto sl = drillRateSlider.Lock()) {
        sl->SetValue(DrillRateToSlider(ship.drillAttackRate));
        sl->FillTrans();
    }
    if (auto sl = drillStrengthSlider.Lock()) {
        sl->SetValue(DrillStrengthToSlider(ship.drillStrength));
        sl->FillTrans();
    }
    if (auto sl = drillRecoilSlider.Lock()) {
        sl->SetValue(DrillRecoilToSlider(ship.drillRecoil));
        sl->FillTrans();
    }
    if (auto sl = tileHpSlider.Lock()) {
        sl->SetValue(TileHpToSlider(ship.tileHp));
        sl->FillTrans();
    }
    if (auto sl = crackFadeSlider.Lock()) {
        sl->SetValue(CrackFadeToSlider(ship.crackFadeMaxSeconds));
        sl->FillTrans();
    }
    if (auto sl = fractureSpeedSlider.Lock()) {
        sl->SetValue(FractureSpeedToSlider(ship.fracturePlaySpeed));
        sl->FillTrans();
    }
    if (auto sl = fractureShardSlider.Lock()) {
        sl->SetValue(FractureShardsToSlider(ship.fractureShardCount));
        sl->FillTrans();
    }
    if (auto sl = fractureMaxTilesSlider.Lock()) {
        sl->SetValue(FractureTilesToSlider(ship.fractureMaxTiles));
        sl->FillTrans();
    }
    if (auto sl = fractureFrontSlider.Lock()) {
        sl->SetValue(std::clamp(ship.fractureFrontRatio, Ship::MinFractureFrontRatio, Ship::MaxFractureFrontRatio));
        sl->FillTrans();
    }
    if (auto sl = fractureShardLifeSlider.Lock()) {
        sl->SetValue(FractureShardLifeToSlider(ship.fractureShardLifeSeconds));
        sl->FillTrans();
    }
    if (auto sl = fractureShardOpacitySlider.Lock()) {
        sl->SetValue(std::clamp(ship.fractureShardOpacity, Ship::MinFractureShardOpacity, Ship::MaxFractureShardOpacity));
        sl->FillTrans();
    }
    if (auto sl = fractureShardDragSlider.Lock()) {
        sl->SetValue(FractureShardDragToSlider(ship.fractureShardDrag));
        sl->FillTrans();
    }
    if (auto cb = shockRingCheck.Lock()) {
        cb->SetValue(ship.shockRingsEnabled);
        cb->FillTransRecursive();
    }
    if (auto dd = vfxStyleList.Lock()) {
        dd->SetSelectedIndex(int32_t(ship.vfxStyle));
    }
    if (auto dd = particleModeList.Lock()) {
        dd->SetSelectedIndex(int32_t(particleMode));
    }
    SyncLightLabels();
    SyncVfxParamControls();
    SetVfxPanelOpen(vfxPanelOpen, false);
    syncingUi = prevSync;
}

void Game::SyncLightLabels() {
    if (auto l = lightStateLabel.Lock()) {
        l->SetText(view.lightingEnabled ? "光照效果: 开" : "光照效果: 关");
        l->SetColor(view.lightingEnabled ? xx::RGBA8{230, 240, 255, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = weatherStateLabel.Lock()) {
        l->SetText(view.weatheringEnabled ? "岩石风化: 开" : "岩石风化: 关");
        l->SetColor(view.weatheringEnabled ? xx::RGBA8{230, 240, 255, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    bool newSkyActive = !view.skyLegacy;
    auto syncSkyLayerUi = [&](xx::Weak<xx::CheckBox> const& cbWeak, xx::Weak<xx::Label> const& lblWeak,
                              bool enabled, char const* name) {
        if (auto l = lblWeak.Lock()) {
            l->SetText(enabled ? std::format("{}: 开", name) : std::format("{}: 关", name));
            l->SetColor((newSkyActive && enabled) ? xx::RGBA8{230, 240, 255, 255} : xx::RGBA8{145, 160, 184, 255});
        }
        if (auto cb = cbWeak.Lock()) {
            cb->enabled = newSkyActive;
            cb->FillTransRecursive();
        }
    };
    syncSkyLayerUi(skyFarCheck, skyFarStateLabel, view.skyFarEnabled, "远景星空");
    syncSkyLayerUi(skyNearCheck, skyNearStateLabel, view.skyNearEnabled, "近景星空");
    if (auto l = skyLegacyStateLabel.Lock()) {
        l->SetText(view.skyLegacy ? "旧版星空: 开" : "旧版星空: 关");
        l->SetColor(view.skyLegacy ? xx::RGBA8{255, 198, 134, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = overlayStateLabel.Lock()) {
        l->SetText(showOverlay ? "物理碰撞环: 开" : "物理碰撞环: 关");
        l->SetColor(showOverlay ? xx::RGBA8{230, 240, 255, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = camStableStateLabel.Lock()) {
        l->SetText(cameraStabilize ? "屏幕防抖: 开" : "屏幕防抖: 关");
        l->SetColor(cameraStabilize ? xx::RGBA8{158, 232, 204, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = camShakeStateLabel.Lock()) {
        l->SetText(screenShake ? "镜头震动: 开" : "镜头震动: 关");
        l->SetColor(screenShake ? xx::RGBA8{255, 198, 134, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = camShakeSpeedLabel.Lock()) {
        l->SetText(std::format("震动速度: {:.1f} px/s", screenShakeSpeed));
        l->SetColor(screenShake ? xx::RGBA8{248, 178, 128, 255} : xx::RGBA8{120, 134, 156, 255});
    }
    if (auto s = camShakeSpeedSlider.Lock()) {
        s->enabled = screenShake;
        s->FillTrans();
    }
    if (auto l = camShakeDurationLabel.Lock()) {
        l->SetText(std::format("震动时长: {:.2f} 秒", screenShakeDuration));
        l->SetColor(screenShake ? xx::RGBA8{248, 178, 128, 255} : xx::RGBA8{120, 134, 156, 255});
    }
    if (auto s = camShakeDurationSlider.Lock()) {
        s->enabled = screenShake;
        s->FillTrans();
    }
    if (auto l = camShakeRadiusLabel.Lock()) {
        l->SetText(std::format("震动最大半径: {} px", cameraShake.RadiusPx()));
        l->SetColor(screenShake ? xx::RGBA8{248, 178, 128, 255} : xx::RGBA8{120, 134, 156, 255});
    }
    if (auto s = camShakeRadiusSlider.Lock()) {
        s->enabled = screenShake;
        s->FillTrans();
    }
    if (auto l = lightRangeLabel.Lock()) {
        l->SetText(std::format("光照距离: {} 格", view.lightRange));
        l->SetColor(view.lightingEnabled ? xx::RGBA8{182, 206, 236, 255} : xx::RGBA8{120, 134, 156, 255});
    }
    if (auto s = lightRangeSlider.Lock()) {
        s->enabled = view.lightingEnabled;
        s->FillTrans();
    }
    if (auto l = shipSizeLabel.Lock()) {
        l->SetText(std::format("飞船尺寸: {:g}x{:g} 格 ({:g}x)", ship.WidthCells(), ship.LengthCells(), ship.sizeScale));
    }
    if (auto l = shipSpeedLabel.Lock()) {
        double maxCellsPerSec = Ship::BaseMaxForwardSpeed * ship.sizeScale * ship.speedScale;
        if (maxCellsPerSec < 10.0)
            l->SetText(std::format("飞船移速: {:.2f}x ({:.1f} 格/秒)", ship.speedScale, maxCellsPerSec));
        else
            l->SetText(std::format("飞船移速: {:.2f}x ({:.0f} 格/秒)", ship.speedScale, maxCellsPerSec));
    }
    if (auto l = shipTurnMinLabel.Lock()) {
        l->SetText(std::format("转弯角速度(最小船): {:.2f}x", ship.turnSpeedMinScale));
    }
    if (auto l = shipTurnMaxLabel.Lock()) {
        l->SetText(std::format("转弯角速度(最大船): {:.2f}x", ship.turnSpeedMaxScale));
    }
    if (auto l = drillRateLabel.Lock()) {
        l->SetText(std::format("钻头频率: {:.0f} 次/秒", ship.drillAttackRate));
    }
    if (auto l = drillStrengthLabel.Lock()) {
        l->SetText(std::format("钻头强度: {}", ship.drillStrength));
    }
    if (auto l = drillRecoilLabel.Lock()) {
        l->SetText(std::format("钻头反震: {:.1f}", ship.drillRecoil));
    }
    if (auto l = tileHpLabel.Lock()) {
        l->SetText(std::format("瓦片血量: {}", ship.tileHp));
    }
    if (auto l = crackFadeLabel.Lock()) {
        l->SetText(FormatCrackFadeLabel(ship.crackFadeMaxSeconds));
    }
    if (auto l = fractureSpeedLabel.Lock()) {
        l->SetText(std::format("粒子倍速: {:.2f}x", ship.fracturePlaySpeed));
    }
    if (auto l = fractureShardLabel.Lock()) {
        l->SetText(std::format("碎片数量: {} 片", ship.fractureShardCount));
    }
    if (auto l = fractureMaxTilesLabel.Lock()) {
        l->SetText(std::format("破裂瓦片上限: {} 块", ship.fractureMaxTiles));
    }
    if (auto l = fractureFrontLabel.Lock()) {
        l->SetText(std::format("碎片遮挡: {:.2f}", ship.fractureFrontRatio));
    }
    if (auto l = fractureShardLifeLabel.Lock()) {
        if (ship.fractureShardLifeSeconds < 10.0)
            l->SetText(std::format("碎片生存时长: {:.1f} 秒", ship.fractureShardLifeSeconds));
        else
            l->SetText(std::format("碎片生存时长: {:.0f} 秒", ship.fractureShardLifeSeconds));
    }
    if (auto l = fractureShardOpacityLabel.Lock()) {
        l->SetText(std::format("碎片透明度: {:.2f}", ship.fractureShardOpacity));
    }
    if (auto l = fractureShardDragLabel.Lock()) {
        l->SetText(std::format("碎片飞行阻尼: {:.2f}", ship.fractureShardDrag));
    }
    if (auto l = shockRingStateLabel.Lock()) {
        l->SetText(ship.shockRingsEnabled ? "光圈爆开: 开" : "光圈爆开: 关");
        l->SetColor(ship.shockRingsEnabled ? xx::RGBA8{255, 212, 140, 255} : xx::RGBA8{145, 160, 184, 255});
    }
    if (auto l = vfxStyleLabel.Lock()) {
        l->SetText("碎裂特效:");
    }
    if (auto l = particleModeLabel.Lock()) {
        l->SetText("粒子渲染 (G切换):");
    }
}

void Game::InitLightUI() {
#ifdef _WIN32
    constexpr std::u32string_view kUiChars =
        U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:.,()/-+=%_<>!* ，"
        U"光照效果距离开关格岩石风化飞船尺寸物理碰撞环移速秒碎裂特效沙暴漫天浓雾熔爆火花余烬晶迸溅青蓝屑经典均衡极简轻量低销"
        U"展开参数收起存盘已调节密度持续时间范围透明前景强震屏冲击保重置当前新读档默认载入修改自动中失败未找到文件并从恢复有点"
        U"粒子渲染模拟瓦片早退直画原版基准切换幕防抖镜头长纹消融分钻头频率次血量反崩解多边形倍遮挡圈最大半径远景近星空生存行阻尼破裂上限云旧转弯角小";
    xx::Shared<xx::BMFont> uiFont;
    uiFont.Emplace()->FillSystemFont(32, kUiChars, L"Microsoft YaHei");
#else
    auto uiFont = uiDefaults.font;
#endif
    auto trackBg = xx::MakeRoundedS9(24, 5.f, 1.f, {16, 22, 34, 245}, {68, 88, 118, 255});
    auto panelBg = xx::MakeRoundedS9(32, 8.f, 1.f, {10, 15, 26, 212}, {74, 98, 132, 224});
    auto subPanelBg = xx::MakeRoundedS9(32, 8.f, 1.f, {10, 15, 26, 224}, {96, 128, 172, 234});
    auto bar = xx::MakeRoundedS9(16, 3.f, 0.f, {92, 166, 255, 255}, {92, 166, 255, 255});
    auto fogBar = xx::MakeRoundedS9(16, 3.f, 0.f, {236, 184, 96, 255}, {236, 184, 96, 255});
    auto sparkBar = xx::MakeRoundedS9(16, 3.f, 0.f, {248, 132, 88, 255}, {248, 132, 88, 255});
    auto thumb = xx::MakeRoundedS9(24, 7.f, 1.f, {226, 238, 255, 255}, {114, 154, 204, 255});
    auto ddBg = xx::MakeRoundedS9(24, 5.f, 1.f, {15, 24, 38, 245}, {76, 102, 138, 255});
    auto ddPopupBg = xx::MakeRoundedS9(24, 6.f, 1.f, {11, 18, 30, 248}, {86, 116, 156, 255});
    auto btnBg = xx::MakeRoundedS9(24, 5.f, 1.f, {22, 34, 54, 242}, {88, 124, 172, 255});
    auto accentBtnBg = xx::MakeRoundedS9(24, 5.f, 1.f, {30, 62, 102, 246}, {118, 176, 244, 255});
    auto cb0 = MakeCheckBoxIcon(false);
    auto cb1 = MakeCheckBoxIcon(true);

    uiDefaults.font = uiFont;
    uiDefaults.checkBox.icon0 = cb0;
    uiDefaults.checkBox.icon1 = cb1;
    uiDefaults.checkBox.colorMult = 1.f;
    uiDefaults.checkBox.onStateChanged = [](xx::CheckBox& c, xx::UIState s) {
        c.SetColorMult(s == xx::UIState::Disabled ? 0.5f : s == xx::UIState::Highlight ? 1.2f : 1.f);
    };
    uiDefaults.slider.background = trackBg;
    uiDefaults.slider.bar = bar;
    uiDefaults.slider.block = thumb;
    uiDefaults.slider.paddings = xx::Paddings{3, 10, 3, 10};
    uiDefaults.slider.colorMult = 1.f;
    uiDefaults.slider.onStateChanged = [](xx::Slider& c, xx::UIState s) {
        c.SetColorMult(s == xx::UIState::Disabled ? 0.5f : s == xx::UIState::Highlight ? 1.2f : 1.f);
    };
    uiDefaults.dropDownList.background = ddBg;
    uiDefaults.dropDownList.popup = ddPopupBg;
    uiDefaults.dropDownList.paddings = xx::Paddings{5, 10, 5, 10};
    uiDefaults.dropDownList.font = uiFont;
    uiDefaults.dropDownList.textColor = {224, 240, 255, 255};
    uiDefaults.dropDownList.icon = xx::MakeChevronDownFrame();
    uiDefaults.dropDownList.colorMult = 1.f;
    uiDefaults.dropDownList.onStateChanged = [](xx::DropDownList& list, xx::UIState s) {
        list.SetColorMult(s == xx::UIState::Disabled ? 0.5f : s == xx::UIState::Highlight ? 1.25f : 1.f);
    };
    uiDefaults.dropDownListItem.paddings = xx::Paddings{6, 10, 6, 10};
    uiDefaults.dropDownListItem.font = uiFont;
    uiDefaults.dropDownListItem.icon = whiteTex;
    uiDefaults.dropDownListItem.textColor = {220, 236, 255, 255};
    uiDefaults.dropDownListItem.markerColor = {0, 0, 0, 0};
    uiDefaults.dropDownListItem.selectedMarkerColor = {255, 196, 98, 255};
    uiDefaults.dropDownListItem.colorMult = 1.f;
    uiDefaults.dropDownListItem.hoverBackgroundBrightness = 0.14f;
    uiDefaults.labelButton.background = btnBg;
    uiDefaults.labelButton.paddings = xx::Paddings{4, 10, 4, 10};
    uiDefaults.labelButton.font = uiFont;
    uiDefaults.labelButton.textColor = {226, 240, 255, 255};
    uiDefaults.labelButton.colorMult = 1.f;
    uiDefaults.labelButton.onStateChanged = [](xx::LabelButton& b, xx::UIState s) {
        b.SetColorMult(s == xx::UIState::Disabled ? 0.5f : s == xx::UIState::Highlight ? 1.25f : 1.f);
    };

    auto accentBtnCfg = uiDefaults.labelButton;
    accentBtnCfg.background = accentBtnBg;
    accentBtnCfg.textColor = {244, 250, 255, 255};

    ui.Emplace()->InitRoot();
    constexpr float panelWidth = 576.f;
    constexpr float panelHeight = 532.f;
    float panelScale = std::min({1.f, (designSize.x - 32.f) / panelWidth, (designSize.y - 32.f) / panelHeight});
    auto panel = ui->Make<LightPanel>();
    panel->screenAnchor = xx::ScreenAnchor::TopLeft;
    panel->scale = panelScale;
    panel->Init(10, {16.f, 16.f}, {0.f, 0.f}, {panelWidth, panelHeight}, panelBg);
    uiPanel = panel;

    auto cb = panel->Make<xx::CheckBox>();
    cb->Init(12, {14.f, 12.f}, {0.f, 0.f}, {24.f, 24.f}, view.lightingEnabled);
    cb->onValueChanged = [this](bool on) {
        view.SetLighting(on, view.lightRange);
        SyncLightLabels();
        MarkSettingsDirty();
    };
    lightCheck = cb;

    auto stateLbl = panel->Make<xx::Label>();
    stateLbl->Init(11, {48.f, 24.f}, {0.f, 0.5f}, 17.f, {230, 240, 255, 255});
    lightStateLabel = stateLbl;

    auto wcb = panel->Make<xx::CheckBox>();
    wcb->Init(12, {14.f, 43.f}, {0.f, 0.f}, {24.f, 24.f}, view.weatheringEnabled);
    wcb->onValueChanged = [this](bool on) {
        view.SetWeathering(on);
        SyncLightLabels();
        MarkSettingsDirty();
    };
    weatherCheck = wcb;

    auto weatherLbl = panel->Make<xx::Label>();
    weatherLbl->Init(11, {48.f, 55.f}, {0.f, 0.5f}, 17.f, {230, 240, 255, 255});
    weatherStateLabel = weatherLbl;

    auto farCb = panel->Make<xx::CheckBox>();
    farCb->Init(12, {14.f, 74.f}, {0.f, 0.f}, {24.f, 24.f}, view.skyFarEnabled);
    farCb->onValueChanged = [this](bool on) {
        view.SetSkyLayers(view.skyNebulaEnabled, on, view.skyNearEnabled, view.skyLegacy);
        SyncLightLabels();
        MarkSettingsDirty();
    };
    skyFarCheck = farCb;

    auto farLbl = panel->Make<xx::Label>();
    farLbl->Init(11, {48.f, 86.f}, {0.f, 0.5f}, 17.f, {230, 240, 255, 255});
    skyFarStateLabel = farLbl;

    auto nearCb = panel->Make<xx::CheckBox>();
    nearCb->Init(12, {14.f, 105.f}, {0.f, 0.f}, {24.f, 24.f}, view.skyNearEnabled);
    nearCb->onValueChanged = [this](bool on) {
        view.SetSkyLayers(view.skyNebulaEnabled, view.skyFarEnabled, on, view.skyLegacy);
        SyncLightLabels();
        MarkSettingsDirty();
    };
    skyNearCheck = nearCb;

    auto nearLbl = panel->Make<xx::Label>();
    nearLbl->Init(11, {48.f, 117.f}, {0.f, 0.5f}, 17.f, {230, 240, 255, 255});
    skyNearStateLabel = nearLbl;

    auto legacyCb = panel->Make<xx::CheckBox>();
    legacyCb->Init(12, {14.f, 136.f}, {0.f, 0.f}, {24.f, 24.f}, view.skyLegacy);
    legacyCb->onValueChanged = [this](bool on) {
        view.SetSkyLayers(view.skyNebulaEnabled, view.skyFarEnabled, view.skyNearEnabled, on);
        SyncLightLabels();
        MarkSettingsDirty();
    };
    skyLegacyCheck = legacyCb;

    auto legacyLbl = panel->Make<xx::Label>();
    legacyLbl->Init(11, {48.f, 148.f}, {0.f, 0.5f}, 17.f, {230, 240, 255, 255});
    skyLegacyStateLabel = legacyLbl;

    auto ocb = panel->Make<xx::CheckBox>();
    ocb->Init(12, {14.f, 167.f}, {0.f, 0.f}, {24.f, 24.f}, showOverlay);
    ocb->onValueChanged = [this](bool on) {
        showOverlay = on;
        SyncLightLabels();
        MarkSettingsDirty();
    };
    overlayCheck = ocb;

    auto overlayLbl = panel->Make<xx::Label>();
    overlayLbl->Init(11, {48.f, 179.f}, {0.f, 0.5f}, 17.f, {230, 240, 255, 255});
    overlayStateLabel = overlayLbl;

    auto scb = panel->Make<xx::CheckBox>();
    scb->Init(12, {14.f, 198.f}, {0.f, 0.f}, {24.f, 24.f}, cameraStabilize);
    scb->onValueChanged = [this](bool on) {
        cameraStabilize = on;
        ResetCameraStabilizer();
        SyncLightLabels();
        MarkSettingsDirty();
    };
    camStableCheck = scb;

    auto stableLbl = panel->Make<xx::Label>();
    stableLbl->Init(11, {48.f, 210.f}, {0.f, 0.5f}, 17.f, {230, 240, 255, 255});
    camStableStateLabel = stableLbl;

    auto shcb = panel->Make<xx::CheckBox>();
    shcb->Init(12, {14.f, 229.f}, {0.f, 0.f}, {24.f, 24.f}, screenShake);
    shcb->onValueChanged = [this](bool on) {
        screenShake = on;
        if (!on) cameraShake.Reset();
        SyncLightLabels();
        MarkSettingsDirty();
    };
    camShakeCheck = shcb;

    auto shakeLbl = panel->Make<xx::Label>();
    shakeLbl->Init(11, {48.f, 241.f}, {0.f, 0.5f}, 17.f, {230, 240, 255, 255});
    camShakeStateLabel = shakeLbl;

    auto shakeSliderCfg = uiDefaults.slider;
    shakeSliderCfg.bar = sparkBar;

    auto makeShakeSlider = [&](float x, float y, double value, xx::Weak<xx::Label>& label) {
        auto lbl = panel->Make<xx::Label>();
        lbl->Init(11, {x, y}, {0.f, 0.5f}, 15.f, {248, 178, 128, 255});
        label = lbl;
        auto sl = panel->Make<xx::Slider>();
        sl->Init(12, {x, y + 10.f}, {0.f, 0.f}, {260.f, 20.f}, value, shakeSliderCfg);
        sl->insetLeft = sl->insetRight = 10.f;
        sl->FillTrans();
        sl->callbackWhenBlockMoving = true;
        return sl;
    };

    auto speedSl = makeShakeSlider(302.f, 20.f, ShakeSpeedToSlider(screenShakeSpeed), camShakeSpeedLabel);
    speedSl->onChanged = [this](double v) {
        double next = SliderToShakeSpeed(v);
        if (std::abs(next - screenShakeSpeed) > 1e-6) {
            screenShakeSpeed = next;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    camShakeSpeedSlider = speedSl;

    auto shDurSl = makeShakeSlider(302.f, 64.f, ShakeDurationToSlider(screenShakeDuration), camShakeDurationLabel);
    shDurSl->onChanged = [this](double v) {
        double next = SliderToShakeDuration(v);
        if (std::abs(next - screenShakeDuration) > 1e-6) {
            screenShakeDuration = next;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    camShakeDurationSlider = shDurSl;

    auto radiusSl = makeShakeSlider(302.f, 108.f, ShakeRadiusToSlider(cameraShake.RadiusPx()), camShakeRadiusLabel);
    radiusSl->onChanged = [this](double v) {
        int radius = SliderToShakeRadius(v);
        if (radius != cameraShake.RadiusPx()) {
            cameraShake.SetRadiusPx(radius);
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    camShakeRadiusSlider = radiusSl;

    auto rangeLbl = panel->Make<xx::Label>();
    rangeLbl->Init(11, {14.f, 269.f}, {0.f, 0.5f}, 15.f, {182, 206, 236, 255});
    lightRangeLabel = rangeLbl;

    auto slider = panel->Make<xx::Slider>();
    slider->Init(12, {14.f, 279.f}, {0.f, 0.f}, {260.f, 20.f}, LightRangeToSlider(view.lightRange));
    slider->insetLeft = slider->insetRight = 10.f;
    slider->FillTrans();
    slider->callbackWhenBlockMoving = true;
    slider->onChanged = [this](double v) {
        int range = SliderToLightRange(v);
        if (range != view.lightRange) {
            view.SetLighting(view.lightingEnabled, range);
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    lightRangeSlider = slider;

    auto shipLbl = panel->Make<xx::Label>();
    shipLbl->Init(11, {14.f, 313.f}, {0.f, 0.5f}, 15.f, {250, 214, 152, 255});
    shipSizeLabel = shipLbl;

    auto shipSl = panel->Make<xx::Slider>();
    shipSl->Init(12, {14.f, 323.f}, {0.f, 0.f}, {260.f, 20.f}, ShipScaleToSlider(ship.sizeScale));
    shipSl->insetLeft = shipSl->insetRight = 10.f;
    shipSl->FillTrans();
    shipSl->callbackWhenBlockMoving = true;
    shipSl->onChanged = [this](double v) {
        double nextScale = SliderToShipScale(v);
        if (std::abs(nextScale - ship.sizeScale) > 1e-6) {
            double oldScale = ship.sizeScale;
            ship.SetSizeScale(world, nextScale);
            if (followShip) {
                scale = std::clamp(scale * (oldScale / ship.sizeScale), MinZoom(), MaxZoom());
                camOffset *= (ship.sizeScale / oldScale);
                ClampCamera();
                ResetCameraStabilizer();
            }
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    shipSizeSlider = shipSl;

    auto spdLbl = panel->Make<xx::Label>();
    spdLbl->Init(11, {14.f, 357.f}, {0.f, 0.5f}, 15.f, {158, 232, 204, 255});
    shipSpeedLabel = spdLbl;

    auto spdSl = panel->Make<xx::Slider>();
    spdSl->Init(12, {14.f, 367.f}, {0.f, 0.f}, {260.f, 20.f}, ShipSpeedToSlider(ship.speedScale));
    spdSl->insetLeft = spdSl->insetRight = 10.f;
    spdSl->FillTrans();
    spdSl->callbackWhenBlockMoving = true;
    spdSl->onChanged = [this](double v) {
        double nextSpd = SliderToShipSpeed(v);
        if (std::abs(nextSpd - ship.speedScale) > 1e-6) {
            ship.SetSpeedScale(nextSpd);
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    shipSpeedSlider = spdSl;

    auto turnMinLbl = panel->Make<xx::Label>();
    turnMinLbl->Init(11, {14.f, 401.f}, {0.f, 0.5f}, 15.f, {158, 232, 204, 255});
    shipTurnMinLabel = turnMinLbl;

    auto turnMinSl = panel->Make<xx::Slider>();
    turnMinSl->Init(12, {14.f, 411.f}, {0.f, 0.f}, {260.f, 20.f}, ShipTurnSpeedToSlider(ship.turnSpeedMinScale));
    turnMinSl->insetLeft = turnMinSl->insetRight = 10.f;
    turnMinSl->FillTrans();
    turnMinSl->callbackWhenBlockMoving = true;
    turnMinSl->onChanged = [this](double v) {
        double nextTurn = SliderToShipTurnSpeed(v);
        if (std::abs(nextTurn - ship.turnSpeedMinScale) > 1e-6) {
            ship.SetTurnSpeedScales(nextTurn, ship.turnSpeedMaxScale);
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    shipTurnMinSlider = turnMinSl;

    auto turnMaxLbl = panel->Make<xx::Label>();
    turnMaxLbl->Init(11, {14.f, 445.f}, {0.f, 0.5f}, 15.f, {158, 232, 204, 255});
    shipTurnMaxLabel = turnMaxLbl;

    auto turnMaxSl = panel->Make<xx::Slider>();
    turnMaxSl->Init(12, {14.f, 455.f}, {0.f, 0.f}, {260.f, 20.f}, ShipTurnSpeedToSlider(ship.turnSpeedMaxScale));
    turnMaxSl->insetLeft = turnMaxSl->insetRight = 10.f;
    turnMaxSl->FillTrans();
    turnMaxSl->callbackWhenBlockMoving = true;
    turnMaxSl->onChanged = [this](double v) {
        double nextTurn = SliderToShipTurnSpeed(v);
        if (std::abs(nextTurn - ship.turnSpeedMaxScale) > 1e-6) {
            ship.SetTurnSpeedScales(ship.turnSpeedMinScale, nextTurn);
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    shipTurnMaxSlider = turnMaxSl;

    auto drillSliderCfg = uiDefaults.slider;
    drillSliderCfg.bar = sparkBar;

    auto drRateLbl = panel->Make<xx::Label>();
    drRateLbl->Init(11, {302.f, 152.f}, {0.f, 0.5f}, 15.f, {255, 198, 134, 255});
    drillRateLabel = drRateLbl;

    auto drRateSl = panel->Make<xx::Slider>();
    drRateSl->Init(12, {302.f, 162.f}, {0.f, 0.f}, {260.f, 20.f}, DrillRateToSlider(ship.drillAttackRate), drillSliderCfg);
    drRateSl->insetLeft = drRateSl->insetRight = 10.f;
    drRateSl->FillTrans();
    drRateSl->callbackWhenBlockMoving = true;
    drRateSl->onChanged = [this](double v) {
        double nextRate = SliderToDrillRate(v);
        if (std::abs(nextRate - ship.drillAttackRate) > 1e-6) {
            ship.drillAttackRate = nextRate;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    drillRateSlider = drRateSl;

    auto drStrLbl = panel->Make<xx::Label>();
    drStrLbl->Init(11, {302.f, 196.f}, {0.f, 0.5f}, 15.f, {255, 176, 128, 255});
    drillStrengthLabel = drStrLbl;

    auto drStrSl = panel->Make<xx::Slider>();
    drStrSl->Init(12, {302.f, 206.f}, {0.f, 0.f}, {260.f, 20.f}, DrillStrengthToSlider(ship.drillStrength), drillSliderCfg);
    drStrSl->insetLeft = drStrSl->insetRight = 10.f;
    drStrSl->FillTrans();
    drStrSl->callbackWhenBlockMoving = true;
    drStrSl->onChanged = [this](double v) {
        int nextStr = SliderToDrillStrength(v);
        if (nextStr != ship.drillStrength) {
            ship.drillStrength = nextStr;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    drillStrengthSlider = drStrSl;

    auto hpSliderCfg = uiDefaults.slider;
    hpSliderCfg.bar = fogBar;

    auto drRecLbl = panel->Make<xx::Label>();
    drRecLbl->Init(11, {302.f, 240.f}, {0.f, 0.5f}, 15.f, {255, 176, 128, 255});
    drillRecoilLabel = drRecLbl;

    auto drRecSl = panel->Make<xx::Slider>();
    drRecSl->Init(12, {302.f, 250.f}, {0.f, 0.f}, {260.f, 20.f}, DrillRecoilToSlider(ship.drillRecoil), drillSliderCfg);
    drRecSl->insetLeft = drRecSl->insetRight = 10.f;
    drRecSl->FillTrans();
    drRecSl->callbackWhenBlockMoving = true;
    drRecSl->onChanged = [this](double v) {
        double nextRecoil = SliderToDrillRecoil(v);
        if (std::abs(nextRecoil - ship.drillRecoil) > 1e-6) {
            ship.drillRecoil = nextRecoil;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    drillRecoilSlider = drRecSl;

    auto hpLbl = panel->Make<xx::Label>();
    hpLbl->Init(11, {302.f, 284.f}, {0.f, 0.5f}, 15.f, {236, 206, 158, 255});
    tileHpLabel = hpLbl;

    auto hpSl = panel->Make<xx::Slider>();
    hpSl->Init(12, {302.f, 294.f}, {0.f, 0.f}, {260.f, 20.f}, TileHpToSlider(ship.tileHp), hpSliderCfg);
    hpSl->insetLeft = hpSl->insetRight = 10.f;
    hpSl->FillTrans();
    hpSl->callbackWhenBlockMoving = true;
    hpSl->onChanged = [this](double v) {
        int nextHp = SliderToTileHp(v);
        if (nextHp != ship.tileHp) {
            ship.SetTileHp(nextHp);
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    tileHpSlider = hpSl;

    auto crackLbl = panel->Make<xx::Label>();
    crackLbl->Init(11, {302.f, 328.f}, {0.f, 0.5f}, 15.f, {236, 206, 158, 255});
    crackFadeLabel = crackLbl;

    auto crackSliderCfg = uiDefaults.slider;
    crackSliderCfg.bar = fogBar;
    auto crackSl = panel->Make<xx::Slider>();
    crackSl->Init(12, {302.f, 338.f}, {0.f, 0.f}, {260.f, 20.f}, CrackFadeToSlider(ship.crackFadeMaxSeconds), crackSliderCfg);
    crackSl->insetLeft = crackSl->insetRight = 10.f;
    crackSl->FillTrans();
    crackSl->callbackWhenBlockMoving = true;
    crackSl->onChanged = [this](double v) {
        double nextSecs = SliderToCrackFade(v);
        if (std::abs(nextSecs - ship.crackFadeMaxSeconds) > 1e-6) {
            ship.crackFadeMaxSeconds = nextSecs;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    crackFadeSlider = crackSl;

    auto vfxLbl = panel->Make<xx::Label>();
    vfxLbl->Init(11, {302.f, 372.f}, {0.f, 0.5f}, 15.f, {255, 198, 134, 255});
    vfxStyleLabel = vfxLbl;

    auto vfxDd = panel->Make<xx::DropDownList>();
    vfxDd->InitBegin(14, {302.f, 383.f}, {0.f, 0.f}, {260.f, 32.f}, uiDefaults);
    vfxDd->items.Emplace(U"沙暴漫天 (浓雾碎石)");
    vfxDd->items.Emplace(U"熔岩爆裂 (火花余烬)");
    vfxDd->items.Emplace(U"晶石迸溅 (青蓝晶屑)");
    vfxDd->items.Emplace(U"经典碎石 (均衡特效)");
    vfxDd->items.Emplace(U"极简轻量 (低开销)");
    vfxDd->items.Emplace(U"裂纹崩解 (多边形碎)");
    vfxDd->InitEnd(int32_t(ship.vfxStyle));
    vfxDd->onSelectedIndexChanged = [this](int32_t idx) {
        if (idx >= 0 && idx < int32_t(Ship::VfxStyle::Count)) {
            ship.SetVfxStyle(Ship::VfxStyle(idx));
            SyncVfxParamControls();
            MarkSettingsDirty();
        }
    };
    vfxStyleList = vfxDd;

    auto pmLbl = panel->Make<xx::Label>();
    pmLbl->Init(11, {302.f, 428.f}, {0.f, 0.5f}, 15.f, {134, 224, 255, 255});
    particleModeLabel = pmLbl;

    auto pmDd = panel->Make<xx::DropDownList>();
    pmDd->InitBegin(13, {302.f, 439.f}, {0.f, 0.f}, {260.f, 32.f}, uiDefaults);
    pmDd->items.Emplace(U"GPU-A: CS模拟+1/4RT");
    pmDd->items.Emplace(U"CPU 直画 (原版基准)");
    pmDd->InitEnd(int32_t(particleMode));
    pmDd->onSelectedIndexChanged = [this](int32_t idx) {
        if (idx >= 0 && idx < int32_t(Ship::ParticleMode::Count)) {
            SetParticleMode(Ship::ParticleMode(idx), true);
        }
    };
    particleModeList = pmDd;

    auto toggleBtn = panel->Make<xx::LabelButton>();
    toggleBtn->Init(12, {302.f, 486.f}, {0.f, 0.f}, 15.f, {168.f, 32.f}, vfxPanelOpen ? "收起参数 <<" : "参数调节 >>");
    toggleBtn->onClicked = [this] {
        SetVfxPanelOpen(!vfxPanelOpen, true);
    };
    vfxPanelToggleBtn = toggleBtn;

    auto saveBtn = panel->Make<xx::LabelButton>();
    saveBtn->Init(12, {482.f, 486.f}, {0.f, 0.f}, 15.f, {80.f, 32.f}, "存盘", accentBtnCfg);
    saveBtn->onClicked = [this] {
        SaveSettingsNow(true);
    };
    quickSaveBtn = saveBtn;

    // Secondary per-VFX parameter tuning panel docked to the right of the primary panel.
    auto sub = ui->Make<LightPanel>();
    sub->screenAnchor = xx::ScreenAnchor::TopLeft;
    sub->scale = panelScale;
    sub->Init(10, {16.f + (panelWidth + 10.f) * panelScale, 16.f}, {0.f, 0.f}, {panelWidth, 528.f}, subPanelBg);
    vfxPanel = sub;

    auto subTitle = sub->Make<xx::Label>();
    subTitle->Init(11, {14.f, 24.f}, {0.f, 0.5f}, 16.5f, {255, 212, 140, 255});
    vfxPanelTitle = subTitle;

    auto closeBtn = sub->Make<xx::LabelButton>();
    closeBtn->Init(12, {panelWidth - 14.f, 12.f}, {1.f, 0.f}, 13.5f, {52.f, 24.f}, "收起");
    closeBtn->onClicked = [this] {
        SetVfxPanelOpen(false, true);
    };
    vfxCloseBtn = closeBtn;

    auto fogSliderCfg = uiDefaults.slider;
    fogSliderCfg.bar = fogBar;
    auto sparkSliderCfg = uiDefaults.slider;
    sparkSliderCfg.bar = sparkBar;

    auto const& activeVp = ship.ActiveVfxParams();
    for (size_t i = 0; i < kVfxParamDescs.size(); ++i) {
        auto const& d = kVfxParamDescs[i];
        float colX = (i < 5) ? 14.f : 302.f;
        float rowY = 44.f + float(i % 5) * 44.f;
        bool isFog = (i >= 4 && i <= 7);
        bool isSpark = (i >= 8);
        xx::RGBA8 lblColor = isFog   ? xx::RGBA8{248, 218, 158, 255}
                           : isSpark ? xx::RGBA8{255, 192, 148, 255}
                                     : xx::RGBA8{198, 222, 246, 255};
        auto const& slCfg = isFog ? fogSliderCfg : isSpark ? sparkSliderCfg : uiDefaults.slider;

        auto lbl = sub->Make<xx::Label>();
        lbl->Init(11, {colX, rowY + 8.f}, {0.f, 0.5f}, 14.5f, lblColor);
        vfxParamLabels[i] = lbl;

        auto sl = sub->Make<xx::Slider>();
        sl->Init(12, {colX, rowY + 18.f}, {0.f, 0.f}, {260.f, 22.f}, d.ToSlider(d.constAccessor(activeVp)), slCfg);
        sl->insetLeft = sl->insetRight = 10.f;
        sl->FillTrans();
        sl->callbackWhenBlockMoving = true;
        sl->onChanged = [this, i](double v) {
            auto const& desc = kVfxParamDescs[i];
            float& field = desc.accessor(ship.ActiveVfxParams());
            float nextVal = desc.FromSlider(v);
            if (std::abs(nextVal - field) > 1e-4f) {
                field = nextVal;
                if (auto l = vfxParamLabels[i].Lock()) {
                    l->SetText(FormatParamLabel(desc, field));
                }
                MarkSettingsDirty();
            }
        };
        vfxParamSliders[i] = sl;
    }

    // Shared VFX playback & shockwave ring controls (always visible in sub-panel).
    auto fracSpdLbl = sub->Make<xx::Label>();
    fracSpdLbl->Init(11, {14.f, 288.f}, {0.f, 0.5f}, 14.5f, {255, 212, 140, 255});
    fractureSpeedLabel = fracSpdLbl;

    auto fracSpdSl = sub->Make<xx::Slider>();
    fracSpdSl->Init(12, {14.f, 298.f}, {0.f, 0.f}, {260.f, 22.f}, FractureSpeedToSlider(ship.fracturePlaySpeed), crackSliderCfg);
    fracSpdSl->insetLeft = fracSpdSl->insetRight = 10.f;
    fracSpdSl->FillTrans();
    fracSpdSl->callbackWhenBlockMoving = true;
    fracSpdSl->onChanged = [this](double v) {
        double nextSpd = SliderToFractureSpeed(v);
        if (std::abs(nextSpd - ship.fracturePlaySpeed) > 1e-6) {
            ship.fracturePlaySpeed = nextSpd;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    fractureSpeedSlider = fracSpdSl;

    auto ringCb = sub->Make<xx::CheckBox>();
    ringCb->Init(12, {14.f, 332.f}, {0.f, 0.f}, {24.f, 24.f}, ship.shockRingsEnabled);
    ringCb->onValueChanged = [this](bool on) {
        ship.SetShockRingsEnabled(on);
        SyncLightLabels();
        MarkSettingsDirty();
    };
    shockRingCheck = ringCb;

    auto ringLbl = sub->Make<xx::Label>();
    ringLbl->Init(11, {48.f, 344.f}, {0.f, 0.5f}, 15.5f, {255, 212, 140, 255});
    shockRingStateLabel = ringLbl;

    // Fracture-only polygon shard controls (shown only when vfxStyle == Fracture).
    auto fracCntLbl = sub->Make<xx::Label>();
    fracCntLbl->Init(11, {14.f, 370.f}, {0.f, 0.5f}, 14.5f, {255, 212, 140, 255});
    fractureShardLabel = fracCntLbl;

    auto fracCntSl = sub->Make<xx::Slider>();
    fracCntSl->Init(12, {14.f, 380.f}, {0.f, 0.f}, {260.f, 22.f}, FractureShardsToSlider(ship.fractureShardCount), crackSliderCfg);
    fracCntSl->insetLeft = fracCntSl->insetRight = 10.f;
    fracCntSl->FillTrans();
    fracCntSl->callbackWhenBlockMoving = true;
    fracCntSl->onChanged = [this](double v) {
        int nextCnt = SliderToFractureShards(v);
        if (nextCnt != ship.fractureShardCount) {
            ship.fractureShardCount = nextCnt;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    fractureShardSlider = fracCntSl;

    auto fracMaxLbl = sub->Make<xx::Label>();
    fracMaxLbl->Init(11, {14.f, 414.f}, {0.f, 0.5f}, 14.5f, {255, 212, 140, 255});
    fractureMaxTilesLabel = fracMaxLbl;

    auto fracMaxSl = sub->Make<xx::Slider>();
    fracMaxSl->Init(12, {14.f, 424.f}, {0.f, 0.f}, {260.f, 22.f}, FractureTilesToSlider(ship.fractureMaxTiles), crackSliderCfg);
    fracMaxSl->insetLeft = fracMaxSl->insetRight = 10.f;
    fracMaxSl->FillTrans();
    fracMaxSl->callbackWhenBlockMoving = true;
    fracMaxSl->onChanged = [this](double v) {
        int nextMax = SliderToFractureTiles(v);
        if (nextMax != ship.fractureMaxTiles) {
            ship.fractureMaxTiles = nextMax;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    fractureMaxTilesSlider = fracMaxSl;

    auto fracFrontLbl = sub->Make<xx::Label>();
    fracFrontLbl->Init(11, {14.f, 458.f}, {0.f, 0.5f}, 14.5f, {255, 212, 140, 255});
    fractureFrontLabel = fracFrontLbl;

    auto fracFrontSl = sub->Make<xx::Slider>();
    fracFrontSl->Init(12, {14.f, 468.f}, {0.f, 0.f}, {260.f, 22.f},
        std::clamp(ship.fractureFrontRatio, Ship::MinFractureFrontRatio, Ship::MaxFractureFrontRatio), crackSliderCfg);
    fracFrontSl->insetLeft = fracFrontSl->insetRight = 10.f;
    fracFrontSl->FillTrans();
    fracFrontSl->callbackWhenBlockMoving = true;
    fracFrontSl->onChanged = [this](double v) {
        double nextRatio = std::clamp(std::round(v * 100.0) * 0.01, Ship::MinFractureFrontRatio, Ship::MaxFractureFrontRatio);
        if (std::abs(nextRatio - ship.fractureFrontRatio) > 1e-6) {
            ship.fractureFrontRatio = nextRatio;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    fractureFrontSlider = fracFrontSl;

    auto fracLifeLbl = sub->Make<xx::Label>();
    fracLifeLbl->Init(11, {302.f, 288.f}, {0.f, 0.5f}, 14.5f, {255, 212, 140, 255});
    fractureShardLifeLabel = fracLifeLbl;

    auto fracLifeSl = sub->Make<xx::Slider>();
    fracLifeSl->Init(12, {302.f, 298.f}, {0.f, 0.f}, {260.f, 22.f},
        FractureShardLifeToSlider(ship.fractureShardLifeSeconds), crackSliderCfg);
    fracLifeSl->insetLeft = fracLifeSl->insetRight = 10.f;
    fracLifeSl->FillTrans();
    fracLifeSl->callbackWhenBlockMoving = true;
    fracLifeSl->onChanged = [this](double v) {
        double nextSecs = SliderToFractureShardLife(v);
        if (std::abs(nextSecs - ship.fractureShardLifeSeconds) > 1e-6) {
            ship.fractureShardLifeSeconds = nextSecs;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    fractureShardLifeSlider = fracLifeSl;

    auto fracOpaLbl = sub->Make<xx::Label>();
    fracOpaLbl->Init(11, {302.f, 332.f}, {0.f, 0.5f}, 14.5f, {255, 212, 140, 255});
    fractureShardOpacityLabel = fracOpaLbl;

    auto fracOpaSl = sub->Make<xx::Slider>();
    fracOpaSl->Init(12, {302.f, 342.f}, {0.f, 0.f}, {260.f, 22.f},
        std::clamp(ship.fractureShardOpacity, Ship::MinFractureShardOpacity, Ship::MaxFractureShardOpacity), crackSliderCfg);
    fracOpaSl->insetLeft = fracOpaSl->insetRight = 10.f;
    fracOpaSl->FillTrans();
    fracOpaSl->callbackWhenBlockMoving = true;
    fracOpaSl->onChanged = [this](double v) {
        double nextOpacity = SliderToFractureShardOpacity(v);
        if (std::abs(nextOpacity - ship.fractureShardOpacity) > 1e-6) {
            ship.fractureShardOpacity = nextOpacity;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    fractureShardOpacitySlider = fracOpaSl;

    auto fracDragLbl = sub->Make<xx::Label>();
    fracDragLbl->Init(11, {302.f, 376.f}, {0.f, 0.5f}, 14.5f, {255, 212, 140, 255});
    fractureShardDragLabel = fracDragLbl;

    auto fracDragSl = sub->Make<xx::Slider>();
    fracDragSl->Init(12, {302.f, 386.f}, {0.f, 0.f}, {260.f, 22.f},
        FractureShardDragToSlider(ship.fractureShardDrag), crackSliderCfg);
    fracDragSl->insetLeft = fracDragSl->insetRight = 10.f;
    fracDragSl->FillTrans();
    fracDragSl->callbackWhenBlockMoving = true;
    fracDragSl->onChanged = [this](double v) {
        double nextDrag = SliderToFractureShardDrag(v);
        if (std::abs(nextDrag - ship.fractureShardDrag) > 1e-6) {
            ship.fractureShardDrag = nextDrag;
            SyncLightLabels();
            MarkSettingsDirty();
        }
    };
    fractureShardDragSlider = fracDragSl;

    auto subReset = sub->Make<xx::LabelButton>();
    subReset->Init(12, {302.f, 430.f}, {0.f, 0.f}, 14.5f, {126.f, 32.f}, "重置当前");
    subReset->onClicked = [this] {
        ship.ResetActiveVfxParams();
        SyncVfxParamControls();
        MarkSettingsDirty();
        SetVfxStatus("已重置当前特效 (未存盘)", {246, 214, 138, 255});
    };
    vfxResetBtn = subReset;

    auto subReload = sub->Make<xx::LabelButton>();
    subReload->Init(12, {436.f, 430.f}, {0.f, 0.f}, 14.5f, {126.f, 32.f}, "重新读档");
    subReload->onClicked = [this] {
        AppSettings loaded{};
        if (AppSettings::Load(configPath, loaded)) {
            ApplySettings(loaded, true);
            settingsDirty = false;
            SyncSaveButtonText();
            SyncAllControlsFromState();
            SetVfxStatus(std::format("已从 {} 恢复", FileNameUtf8(configPath)), {146, 232, 186, 255});
        } else {
            SetVfxStatus("未找到存档文件", {255, 190, 128, 255});
        }
    };
    vfxReloadBtn = subReload;

    auto statusLbl = sub->Make<xx::Label>();
    statusLbl->Init(11, {14.f, 506.f}, {0.f, 0.5f}, 13.5f, {158, 186, 218, 255});
    vfxStatusLabel = statusLbl;

    SyncLightLabels();
    SyncVfxParamControls();
    if (!vfxStatusStr.empty()) {
        statusLbl->SetText(vfxStatusStr);
    }
    panel->FillTransRecursive();
    if (ui) ui->Resize(xx::GameBase::scale);
}

void Game::GfxInit() {
    InitDefaultCursors();
    uiCursorScale = 1.5f;
    if (configPath.empty()) configPath = DefaultSettingsPath();
    AppSettings cfg{};
    bool loadedFromDisk = false;
    if (!noLoadConfig) {
        loadedFromDisk = AppSettings::Load(configPath, cfg);
    }
    if (cliLighting) cfg.lighting = *cliLighting;
    if (cliLightRange) cfg.lightRange = *cliLightRange;
    if (cliWeathering) cfg.weathering = *cliWeathering;
    if (cliShowOverlay) cfg.showOverlay = *cliShowOverlay;
    if (cliShipScale) cfg.shipScale = *cliShipScale;
    if (cliShipSpeed) cfg.shipSpeed = *cliShipSpeed;
    if (cliVfxStyle) cfg.vfxStyle = *cliVfxStyle;
    if (cliParticleMode) cfg.particleMode = *cliParticleMode;
    if (cliOpenVfxPanel) cfg.vfxPanelOpen = *cliOpenVfxPanel;
    cfg.Clamp();

    ApplySettings(cfg, false);
    vfxStatusStr = loadedFromDisk
        ? std::format("存档: {} (已载入)", FileNameUtf8(configPath))
        : std::format("存档: {} (默认)", FileNameUtf8(configPath));

    view.Init(clearColor);
    world.Reset();
    if (rockPreview) {
        ApplyRockPreviewCarves(world);
    }
    if (!rockPreview) {
        if (shakeTest) {
            // The shake fixture always starts with the smallest ship. The
            // camera is set to MaxZoom below so the configured pixel distance
            // can be observed without a long flight through the map.
            ship.sizeScale = Ship::MinSizeScale;
        }
        ship.Spawn(world);
        if (shakeTest) {
            auto const& cutter = ship.pose.BaseRig().Cutters().back();
            Vec2d cutterPos = ship.pose.position + cutter.center * ship.sizeScale;
            Vec2d dir = ship.pose.Forward();
            // Use the LOD0 cell containing the cutter tip. A 1-cell fixture is
            // therefore guaranteed to be immediately drillable at 1x.
            double tileX = std::floor(cutterPos.x + dir.x * 0.05) + 0.5;
            double tileY = std::floor(cutterPos.y + dir.y * 0.05) + 0.5;
            world.SetupShakeTestTile(tileX, tileY);
            followShip = true;
            camOffset = {};
            cameraStabilize = false;
            scale = MaxZoom();
            ClampCamera();
        }
    }
#ifdef _WIN32
    constexpr std::u32string_view kHudChars = U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:.,()/-+= ";
    xx::Shared<xx::BMFont> hudFont;
    hudFont.Emplace()->FillSystemFont(48, kHudChars, L"Consolas");
    hudText.bmf = std::move(hudFont);
    hudText.fontSize = 20.f * std::max(0.1f, xx::GameBase::scale);
    hudText.pos = {16.f, 46.f};
    hudText.anchor = 0;
#endif
    InitLightUI();
    lastViewUiScale = std::max(1e-6, double(xx::GameBase::scale));
    if (saveConfigOnStart) {
        SaveSettingsNow(true);
    }
    if (openVfxMenuOnStart) {
        if (auto vfx = vfxStyleList.Lock()) vfx->PopList();
    }
    if (rockPreview) {
        followShip = false;
        // Keep the clearing-mask preview centered by default. Explicit offsets remain
        // available for close edge and seam experiments.
        double previewX = rockPreviewOffsetX.value_or(580.0);
        double previewY = rockPreviewOffsetY.value_or(0.0);
        camX = world.homeX + previewX;
        camY = world.homeY + previewY;
        scale = initialScale > 0.0 ? initialScale : 10.25;
        ClampCamera();
        showHud = false;
        vfxPanelOpen = false;
    } else if (fitMap) FitWholeMap();
    else Home();
    if (initialScale > 0.0) {
        if (!rockPreview) scale = initialScale;
        ClampCamera();
    }
    if (shakeTest && !rockPreview) {
        scale = MaxZoom();
        ClampCamera();
        ResetCameraStabilizer();
    }
    started = xx::PlatformTime();
    lastFrameTime = started;
    PrepareFrame();
}

void Game::OnResize(bool) {
    float uiS = std::max(0.1f, xx::GameBase::scale);
    double curUiScale = double(uiS);
    if (lastViewUiScale > 1e-6 && std::abs(curUiScale - lastViewUiScale) > 1e-9) {
        double ratio = curUiScale / lastViewUiScale;
        scale = std::clamp(scale * ratio, MinZoom(), MaxZoom());
        ResetCameraStabilizer();
        lastViewUiScale = curUiScale;
    }
    hudText.fontSize = 20.f * uiS;
    hudLastStr.clear();
    if (ui) ui->Resize(xx::GameBase::scale);
    ClampCamera();
}

void Game::OnExit() {
    uiHandler.Reset();
    ui.Reset();
}

void Game::OnMouseDown(int button, int) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) leftDown = true;
    else if (button == GLFW_MOUSE_BUTTON_RIGHT) rightDown = true;
    else if (button == GLFW_MOUSE_BUTTON_MIDDLE) middleDown = true;
}

void Game::OnMouseUp(int button) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        leftDown = false;
        lastDigPos.reset();
    } else if (button == GLFW_MOUSE_BUTTON_RIGHT) rightDown = false;
    else if (button == GLFW_MOUSE_BUTTON_MIDDLE) middleDown = false;
}

void Game::OnMouseCancel() {
    leftDown = rightDown = middleDown = false;
    panning = false;
    lastDigPos.reset();
}

void Game::OnMouseWheel(double, double steps) {
    if (!steps || (console && console->visible) || PointerOverUI()) return;
    bool fast = keyboard[GLFW_KEY_LEFT_SHIFT] || keyboard[GLFW_KEY_RIGHT_SHIFT];
    double factor = fast ? 1.65 : 1.30;
    ZoomTo(scale * std::pow(factor, steps), mousePos);
}

void Game::Update() {
    world.BeginFrame();
    double now = xx::PlatformTime();
    double dtFrame = std::clamp(now - lastFrameTime, 1e-5, 0.25);
    lastFrameTime = now;
    lastFrameDt = dtFrame;
    smoothFps = smoothFps * 0.92 + (1.0 / dtFrame) * 0.08;

    bool enabled = focused && !(console && console->visible);
    if (enabled && keyboard[GLFW_KEY_ESCAPE].Once()) {
        running = false;
        return;
    }
    if (rockPreview) {
        PrepareFrame();
        if (runSeconds > 0 && xx::PlatformTime() - started >= runSeconds) {
            if (!capturePath.empty()) delayUpdates.Emplace([this] {
                failed = xx::CaptureBackbuffer(true, capturePath, true, false).savedFile.empty();
            });
            running = false;
        }
        return;
    }
    if (enabled && keyboard[GLFW_KEY_R].Once()) {
        world.Reset(world.worldSeed);
        view.Reset();
        ship.Spawn(world);
        cameraShake.Reset();
        Home();
        lastDigPos.reset();
    }
    if (enabled && keyboard[GLFW_KEY_HOME].Once()) Home();
    if (enabled && keyboard[GLFW_KEY_F].Once()) FitWholeMap();
    if (enabled && keyboard[GLFW_KEY_C].Once()) {
        if (auto cb = overlayCheck.Lock()) cb->SetValueEx(!cb->value);
        else {
            showOverlay = !showOverlay;
            SyncLightLabels();
        }
    }
    if (enabled && (keyboard[GLFW_KEY_H].Once() || keyboard[GLFW_KEY_GRAVE_ACCENT].Once())) {
        showHud = !showHud;
        if (!showHud) {
            if (auto vfx = vfxStyleList.Lock()) vfx->CloseList();
            if (auto pm = particleModeList.Lock()) pm->CloseList();
        }
        if (auto p = uiPanel.Lock()) p->SetVisibleRecursive(showHud);
        SyncVfxPanelLayout();
    }
    if (enabled && keyboard[GLFW_KEY_G].Once()) {
        int nextIdx = (int(particleMode) + 1) % int(Ship::ParticleMode::Count);
        SetParticleMode(Ship::ParticleMode(nextIdx), true);
    }
    if (enabled && keyboard[GLFW_KEY_P].Once()) {
        if (!showHud) {
            showHud = true;
            if (auto p = uiPanel.Lock()) p->SetVisibleRecursive(true);
        }
        SetVfxPanelOpen(!vfxPanelOpen, true);
    }
    if (enabled && keyboard[GLFW_KEY_V].Once()) {
        int nextIdx = (int(ship.vfxStyle) + 1) % int(Ship::VfxStyle::Count);
        ship.SetVfxStyle(Ship::VfxStyle(nextIdx));
        if (auto vfx = vfxStyleList.Lock()) vfx->SetSelectedIndex(nextIdx);
        SyncVfxParamControls();
        MarkSettingsDirty();
    }
    if (enabled && keyboard[GLFW_KEY_L].Once()) {
        if (auto cb = lightCheck.Lock()) cb->SetValueEx(!cb->value);
        else {
            view.SetLighting(!view.lightingEnabled, view.lightRange);
            SyncLightLabels();
        }
    }
    if (enabled && keyboard[GLFW_KEY_E].Once()) {
        if (auto cb = weatherCheck.Lock()) cb->SetValueEx(!cb->value);
        else {
            view.SetWeathering(!view.weatheringEnabled);
            SyncLightLabels();
        }
    }
    if (enabled) {
        if (keyboard[GLFW_KEY_1].Once() || keyboard[GLFW_KEY_KP_1].Once()) {
            Home();
        } else {
            for (int slot = 2; slot <= 5; ++slot) {
                if (keyboard[GLFW_KEY_1 + (slot - 1)].Once() || keyboard[GLFW_KEY_KP_1 + (slot - 1)].Once()) {
                    SetScalePreset(slot);
                    break;
                }
            }
        }
        int adjust = int(keyboard[GLFW_KEY_EQUAL].Once()) - int(keyboard[GLFW_KEY_MINUS].Once());
        if (adjust) brushLevel = std::clamp(brushLevel + adjust, 0, 8);
    }

    bool overUi = PointerOverUI() || bool(uiHandler);
    bool drag = enabled && (rightDown || middleDown);
    if (drag && panning) {
        camX -= double(mousePos.x - previousMouse.x) / scale;
        camY -= double(mousePos.y - previousMouse.y) / scale;
        ClampCamera();
        followShip = false;
        ResetCameraStabilizer();
    }
    panning = drag;
    previousMouse = mousePos;

    bool inWindow = !mousePos.IsOutOfEdge(windowSize);
    bool shiftHeld = keyboard[GLFW_KEY_LEFT_SHIFT] || keyboard[GLFW_KEY_RIGHT_SHIFT];
    bool brushMode = enabled && !drag && !overUi && inWindow && shiftHeld;
    bool pressing = enabled && !drag && !overUi && leftDown && inWindow;

    if (pressing && brushMode) {
        auto cur = ScreenToWorld(mousePos);
        auto prev = lastDigPos.value_or(cur);
        world.EraseStroke(prev.first, prev.second, cur.first, cur.second, BrushWorldRadius());
        lastDigPos = cur;
    } else {
        lastDigPos.reset();
    }

    Ship::Input input{};
    if (enabled && !drag && !brushMode) {
        input.thrust = float(keyboard[GLFW_KEY_W] || keyboard[GLFW_KEY_UP]) - float(keyboard[GLFW_KEY_S] || keyboard[GLFW_KEY_DOWN]);
        input.turn = float(keyboard[GLFW_KEY_D] || keyboard[GLFW_KEY_RIGHT]) - float(keyboard[GLFW_KEY_A] || keyboard[GLFW_KEY_LEFT]);
        input.drill = keyboard[GLFW_KEY_SPACE];
        input.boost = keyboard[GLFW_KEY_SPACE];
    }
    if (demoMode) {
        input.thrust = 1.f;
        input.drill = true;
    }
    if (shakeTest) {
        input = {};
        input.drill = true;
    }
    bool aimDrive = pressing && !brushMode && !input.turn && !input.thrust && !demoMode;

    int steps = simClock.Advance(dtFrame);
    if (steps > 0) {
        double simStart = xx::PlatformTime();
        for (int i = 0; i < steps; ++i) {
            Ship::Input drive = input;
            if (aimDrive) {
                auto [mx, my] = ScreenToWorld(mousePos);
                Vec2d delta{mx - ship.pose.position.x, my - ship.pose.position.y};
                Vec2d dir = ship.pose.Forward();
                double angle = std::atan2(dir.x * delta.y - dir.y * delta.x, Dot(dir, delta));
                double stopR = 1.5 * ship.HalfWidthCells();
                drive.turn = float(std::clamp(angle * 4.0, -1.0, 1.0));
                drive.thrust = (std::abs(angle) < 0.5 && Dot(delta, delta) > stopR * stopR) ? 1.f : 0.f;
                drive.drill = std::abs(angle) < 0.5;
            }
            ship.Tick(world, drive);
            float impulse = ship.TakePendingShake();
            if (screenShake) cameraShake.Tick(impulse, screenShakeSpeed, screenShakeDuration);
            if (drive.turn != 0.f || drive.thrust != 0.f || drive.drill) {
                followShip = true;
                if (drive.thrust != 0.f || drive.turn != 0.f) camOffset *= 0.985;
            }
        }
        // Normalize simulation cost to 60 FPS frame equivalent (2 ticks per 16.67ms frame).
        double simPer60HzMs = ((xx::PlatformTime() - simStart) * 1000.0 / double(steps)) * (double(SimulationClock::hz) / 60.0);
        smoothSimMs = smoothSimMs * 0.90 + simPer60HzMs * 0.10;
    }

    world.TrimCache();
    showBrush = brushMode;
    pendingSimSteps += uint32_t(std::max(0, steps));
    UpdateCursor();
    PrepareFrame();

    if (runSeconds > 0 && xx::PlatformTime() - started >= runSeconds) {
        if (!capturePath.empty()) delayUpdates.Emplace([this] {
            failed = xx::CaptureBackbuffer(true, capturePath, true, false).savedFile.empty();
        });
        running = false;
    }
}

void Game::UpdateCursor() {
    uiCursorVisible = true;
    bool blocked = !focused || (console && console->visible);
    if (blocked) {
        uiCursor = uiCursor_arrow;
        return;
    }
    auto cb = lightCheck.Lock();
    auto wcb = weatherCheck.Lock();
    auto ocb = overlayCheck.Lock();
    auto scb = camStableCheck.Lock();
    auto shcb = camShakeCheck.Lock();
    auto shStrSl = camShakeSpeedSlider.Lock();
    auto shDurSl = camShakeDurationSlider.Lock();
    auto shRadiusSl = camShakeRadiusSlider.Lock();
    auto sl = lightRangeSlider.Lock();
    auto ssl = shipSizeSlider.Lock();
    auto spd = shipSpeedSlider.Lock();
    auto fsl = fractureSpeedSlider.Lock();
    auto fcsl = fractureShardSlider.Lock();
    auto ffsl = fractureFrontSlider.Lock();
    auto rcb = shockRingCheck.Lock();
    auto vfx = vfxStyleList.Lock();
    auto pm = particleModeList.Lock();
    auto tbtn = vfxPanelToggleBtn.Lock();
    auto qsave = quickSaveBtn.Lock();
    auto cbtn = vfxCloseBtn.Lock();
    auto rbtn = vfxResetBtn.Lock();
    auto lbtn = vfxReloadBtn.Lock();
    bool overVfxItem = false;
    if (vfx && vfx->IsOpen()) {
        for (int32_t i = 0; i < vfx->items.len; ++i) {
            if (auto* item = vfx->ItemsAt(i); item && item->highLight) {
                overVfxItem = true;
                break;
            }
        }
    }
    bool overPmItem = false;
    if (pm && pm->IsOpen()) {
        for (int32_t i = 0; i < pm->items.len; ++i) {
            if (auto* item = pm->ItemsAt(i); item && item->highLight) {
                overPmItem = true;
                break;
            }
        }
    }
    bool overSubSlider = false;
    if (showHud && vfxPanelOpen) {
        for (auto const& ws : vfxParamSliders) {
            if (auto s = ws.Lock(); s && (s->hovered || s->blockMoving)) {
                overSubSlider = true;
                break;
            }
        }
        bool isFracture = (ship.vfxStyle == Ship::VfxStyle::Fracture);
        overSubSlider = overSubSlider
            || (fsl && (fsl->hovered || fsl->blockMoving))
            || (rcb && rcb->hovered)
            || (isFracture && ((fcsl && (fcsl->hovered || fcsl->blockMoving))
                || (ffsl && (ffsl->hovered || ffsl->blockMoving))));
    }
    if ((cb && cb->hovered) || (wcb && wcb->hovered) || (ocb && ocb->hovered)
        || (scb && scb->hovered) || (shcb && shcb->hovered)
        || (shStrSl && (shStrSl->hovered || shStrSl->blockMoving))
        || (shDurSl && (shDurSl->hovered || shDurSl->blockMoving))
        || (shRadiusSl && (shRadiusSl->hovered || shRadiusSl->blockMoving))
        || (sl && (sl->hovered || sl->blockMoving))
        || (ssl && (ssl->hovered || ssl->blockMoving))
        || (spd && (spd->hovered || spd->blockMoving))
        || (vfx && vfx->hovered) || overVfxItem
        || (pm && pm->hovered) || overPmItem
        || (tbtn && tbtn->hovered) || (qsave && qsave->hovered)
        || (cbtn && cbtn->hovered)
        || (rbtn && rbtn->hovered) || (lbtn && lbtn->hovered)
        || overSubSlider) {
        uiCursor = uiCursor_hand;
        return;
    }
    if (PointerOverUI()) {
        uiCursor = uiCursor_arrow;
        return;
    }
    if (panning) {
        uiCursor = uiCursor_move;
    } else if (showBrush) {
        uiCursor = uiCursor_crosshair;
    } else {
        uiCursor = uiCursor_arrow;
    }
}

void Game::PrepareFrame() {
    if (rockPreview) {
        view.Prepare(world, camX, camY, scale, windowSize);
        return;
    }
    auto pose = ship.Interpolate(simClock.fraction);
    if (followShip) {
        double targetX = pose.position.x + camOffset.x;
        double targetY = pose.position.y + camOffset.y;
        if (cameraStabilize) {
            double dtCam = std::clamp(lastFrameDt, 0.0, 0.05);
            if (!camStableInit || dtCam <= 1e-6) {
                camX = targetX;
                camY = targetY;
                prevTargetX = targetX;
                prevTargetY = targetY;
                camVelX = camVelY = 0.0;
                camStableVelX = camStableVelY = 0.0;
                camStableInit = true;
            } else {
                // Moving-average velocity feed-forward + critically damped spring (SmoothDamp):
                // suppresses per-tile start/stop drill surges while keeping the ship centered at
                // any speed scale and ship size.
                constexpr double kVelTau = 0.20;
                constexpr double kSmoothTime = 0.10;
                double instVx = (targetX - prevTargetX) / dtCam;
                double instVy = (targetY - prevTargetY) / dtCam;
                prevTargetX = targetX;
                prevTargetY = targetY;

                double velAlpha = 1.0 - std::exp(-dtCam / kVelTau);
                camStableVelX += (instVx - camStableVelX) * velAlpha;
                camStableVelY += (instVy - camStableVelY) * velAlpha;

                double goalX = targetX + camStableVelX * kSmoothTime;
                double goalY = targetY + camStableVelY * kSmoothTime;

                double omega = 2.0 / kSmoothTime;
                double expF = std::exp(-omega * dtCam);
                auto dampAxis = [&](double& pos, double& vel, double goal) {
                    double x = pos - goal;
                    double temp = (vel + omega * x) * dtCam;
                    vel = (vel - omega * temp) * expF;
                    pos = goal + (x + temp) * expF;
                };
                dampAxis(camX, camVelX, goalX);
                dampAxis(camY, camVelY, goalY);

                double maxLag = std::max(2.0, ship.LengthCells() * 2.5);
                double dx = targetX - camX;
                double dy = targetY - camY;
                double dist = std::hypot(dx, dy);
                if (dist > maxLag) {
                    double pull = (dist - maxLag) / dist;
                    camX += dx * pull;
                    camY += dy * pull;
                }
            }
        } else {
            camX = targetX;
            camY = targetY;
            camStableInit = false;
        }
        ClampCamera();
    } else {
        camStableInit = false;
    }
    if (showBrush) {
        float uiS = std::max(0.1f, xx::GameBase::scale);
        brushCenter = mousePos;
        brushScreenRadius = std::max(4.f * uiS, float(BrushWorldRadius() * scale));
        brushInner = std::max(0.f, 1.f - 2.f * uiS / brushScreenRadius);
    }
    double renderCamX = camX;
    double renderCamY = camY;
    Vec2d shakePx = cameraShake.OffsetPx();
    if (screenShake && (shakePx.x != 0.0 || shakePx.y != 0.0) && scale > 1e-6) {
        double winW = std::max(1.0, double(windowSize.x));
        double winH = std::max(1.0, double(windowSize.y));

        // Reduce shake for large ships and for ships smaller than their Home() framing.
        double sizeRatio = std::max(1.0, ship.sizeScale / Ship::MinSizeScale);
        double sizeAtten = 1.0 / std::sqrt(sizeRatio);
        double shipScreenLengthPx = std::max(0.0, ship.LengthCells() * scale);

        // Fade smoothly as the ship moves off-screen.
        double sx = (pose.position.x - camX) * scale + winW * 0.5;
        double sy = (pose.position.y - camY) * scale + winH * 0.5;
        double shipRadiusPx = shipScreenLengthPx * 0.5;
        double dxOut = std::max({0.0, -sx - shipRadiusPx, sx - shipRadiusPx - winW});
        double dyOut = std::max({0.0, -sy - shipRadiusPx, sy - shipRadiusPx - winH});
        double outDistPx = std::hypot(dxOut, dyOut);
        double falloffPx = std::max(120.0, std::min(winW, winH) * 0.75);
        double vt = std::clamp(1.0 - outDistPx / falloffPx, 0.0, 1.0);
        double visAtten = vt * vt * (3.0 - 2.0 * vt);

        double displayScale = std::max(0.1, double(xx::GameBase::scale));
        CameraShakeView shakeView{scale, winH, shipScreenLengthPx, displayScale, sizeAtten, visAtten};
        double worldPerPixel = shakeView.WorldPerDesignPixel();
        renderCamX += shakePx.x * worldPerPixel;
        renderCamY += shakePx.y * worldPerPixel;
    }
    view.Prepare(world, renderCamX, renderCamY, scale, windowSize);
    view.PrepareShip(world, ship, pose, renderCamX, renderCamY, scale, windowSize, showOverlay, particleMode, pendingSimSteps);
    pendingSimSteps = 0u;
    if (showHud && hudText.bmf) {
        char scaleStr[32];
        if (scale >= 0.01) std::snprintf(scaleStr, sizeof(scaleStr), "%.3f", scale);
        else std::snprintf(scaleStr, sizeof(scaleStr), "%.2e", scale);
        char buf[320];
        char shipStr[32];
        std::snprintf(shipStr, sizeof(shipStr), "%gx%g", ship.WidthCells(), ship.LengthCells());
        char const* modeTag = (particleMode == Ship::ParticleMode::GpuQuarterRt) ? "GPU-A" : "CPU";
        uint32_t fogCount = 0u, solidCount = 0u;
        if (particleMode == Ship::ParticleMode::CpuDirect) {
            fogCount = uint32_t(ship.fogParticles.size());
            solidCount = uint32_t(ship.particles.size());
        } else {
            auto const& gs = view.GpuStats();
            fogCount = gs.aliveFog;
            solidCount = gs.aliveSolid;
        }
        std::snprintf(buf, sizeof(buf),
            "FPS:%.0f  SIM:%.2fms  PTL:%s(F:%u S:%u)  SHIP:%s  MINED:%llu  LOD:%d  SCALE:%s  VIS:%d (B:%d)",
            smoothFps, smoothSimMs, modeTag, fogCount, solidCount, shipStr,
            (unsigned long long)ship.mined,
            view.activeLod, scaleStr,
            view.visibleChunks, view.bakedThisFrame);
        if (hudLastStr != buf) {
            float uiS = std::max(0.1f, xx::GameBase::scale);
            hudLastStr = buf;
            hudText.fontSize = 20.f * uiS;
            hudText.SetText(hudLastStr);
            hudText.pos = {16.f * uiS, windowSize.y - hudText.size.y - 12.f * uiS};
            hudText.SyncDraw();
            hudBg.Fill({0, 0, 1, 1}, {8.f * uiS, hudText.pos.y - 4.f * uiS}, hudText.size + xx::XY{16.f * uiS, 8.f * uiS}, 0.f, {0, 0, 0, 192});
        }
    }
}

void Game::Draw() {
    view.Draw();
    if (rockPreview) return;
    if (showBrush) {
        Quad().DrawRing(brushCenter, brushScreenRadius, brushInner, 0xffce78_rgb, 0, 0, .5f, 0, 1, {}, .12f);
    }
    if (showHud && hudText.bmf && !hudLastStr.empty()) {
        *Quad().Alloc(whiteTex.tex.pointer, 1, xx::QuadMode::Normal, xx::QuadAnchorMode::TopLeft) = hudBg;
        hudText.DrawCached();
    }
    if (ui) {
        DrawNode(ui);
    }
}

} // namespace terraex2
