#pragma once
#include "xx_dx12.h"
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <vector>

namespace water {
using V2 = DirectX::XMFLOAT2;
using V3 = DirectX::XMFLOAT3;
using V4 = DirectX::XMFLOAT4;
using Matrix = DirectX::XMFLOAT4X4;
constexpr int grid = 166, res = 448, launchWidth = res / 8, atlasWidth = res * 3 + launchWidth;
constexpr double pitch = 1.32;
constexpr Matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
constexpr V2 off{-99, -99};
constexpr V4 noTrack{-99, -99, -99, -99};
constexpr xx::BlendState opaque{xx::BlendFactor::One, xx::BlendFactor::Zero};
enum class Tide { Low, High, Storm };
enum class View { Reef, Bay, Inlet };

inline double smoothstep(double a, double b, double v) {
    double u = std::clamp((v - a) / (b - a), 0., 1.);
    return u * u * (3. - 2. * u);
}
inline double approach(double value, double target, double step) {
    return value + std::clamp(target - value, -step, step);
}
inline V3 color(unsigned rgb) {
    return {float(rgb >> 16) / 255, float((rgb >> 8) & 255) / 255, float(rgb & 255) / 255};
}
struct Rock {
    V3 center, scale;
    float yaw;
};
struct Grain {
    V3 center, scale;
    float yaw;
    V3 color;
};
struct Shore {
    std::vector<V3> land;
    std::vector<Rock> rocks;
    std::vector<Grain> grains;
    std::vector<V2> bed;
    uint64_t rngState{};
    xx::Texture chart;
    float extent{};
    static double height(double x, double z, bool inlet);
    static std::vector<float> spillLevels(std::vector<float> const& heights, int n);
    void build(bool inlet);
    void makeChart();
};
struct Swash {
    xx::DX12Pipeline solver;
    xx::Texture buffers[4], launches;
    Shore shores[2];
    int latest[2]{-1, -1};
    double seconds{};
    std::vector<V4> sites;
    void setup();
    void setupSpray();
    void advance(double dt, bool stage, bool storm, float tide, V4 track = noTrack,
                 xx::Texture const* fixture = nullptr);
    xx::Texture const& field(bool stage) const { return buffers[latest[stage]]; }
    float heave() const;
};
struct Coast {
    // Row-vector convention. Simulation coordinates always stay in local XZ.
    Matrix transform = identity;
    Swash swash;
    Tide tide = Tide::High;
    bool inlet{}, night{}, sprayEnabled = true, diving{};
    V2 buoy = off;
    double level = -.24, nightBlend{}, rise{}, splashAge = 4.;
    V2 wake = off, lastWake = off, splashOrigin{};
    bool previousInlet{};
    bool storm() const { return tide == Tide::Storm && !inlet; }
    bool showSpray() const { return !inlet && sprayEnabled; }
    void setup();
    void advance(double dt);
    void splash(V2 at) {
        splashAge = 0.;
        splashOrigin = at;
    }
    void moveWake(V2 at) { wake = at; }
    void endWake() { wake = lastWake = off; }
};
bool testSwash(std::filesystem::path const& trace);
} // namespace water
