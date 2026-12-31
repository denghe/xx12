#include "settings.h"
#include "simulation_clock.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>

namespace terra_star {

int DrillTuning::TicksToBreak(int health) const {
    int perHit = std::max(1, int(damage));
    int rate = std::clamp(int(hitsPerSecond), 1, SimulationClock::hz);
    int hits = (health + perHit - 1) / perHit;
    return (hits * SimulationClock::hz + rate - 1) / rate;
}

double SliderRange::Normalize(float value) const {
    return std::clamp(double(value-min) / (max-min), 0., 1.);
}

float SliderRange::FromSlider(double value) const {
    auto steps = std::round(std::clamp(value, 0., 1.) * (max-min) / step);
    return std::clamp(float(min + steps * step), min, max);
}

void ShipSettings::FixFadeRange(bool movedEnd) {
    if (movedEnd) exhaust.tailFadeStart = std::min(exhaust.tailFadeStart, exhaust.tailFadeEnd - .01f);
    else exhaust.tailFadeEnd = std::max(exhaust.tailFadeEnd, exhaust.tailFadeStart + .01f);
}

ShipSettings ShipSettings::Read(std::istream& in) {
    ShipSettings result;
    std::string key;
    float value;
    while (in >> key >> value) {
        for (auto& def : settings) {
            if (key != def.key) continue;
            // Preserve the precision of older continuous flame controls.
            auto& r = def.range;
            def.get(result) = std::clamp(r.step == 1 ? std::round(value) : value, r.min, r.max);
            break;
        }
    }
    result.FixFadeRange();
    return result;
}

void ShipSettings::Write(std::ostream& out) const {
    auto copy = *this;
    out << std::setprecision(9);
    for (auto& def : settings) out << def.key << ' ' << def.get(copy) << '\n';
}

ShipSettings ShipSettings::Load(std::filesystem::path const& path) {
    std::ifstream in(path);
    return Read(in);
}

void ShipSettings::Save(std::filesystem::path const& path) const {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) throw std::runtime_error("Cannot create exhaust-settings.txt.tmp");
    Write(out);
    out.close();
    if (!out) throw std::runtime_error("Cannot write exhaust-settings.txt.tmp");
    std::filesystem::rename(tmp, path);
}

FractureSettings FractureSettings::Read(std::istream& in) {
    FractureSettings result;
    std::string key;
    float value;
    while (in >> key >> value) {
        for (auto& def : fractureSettings) {
            if (key != def.key) continue;
            auto& r = def.range;
            def.get(result) = std::clamp(r.step == 1 ? std::round(value) : value, r.min, r.max);
            break;
        }
    }
    return result;
}

void FractureSettings::Write(std::ostream& out) const {
    auto copy = *this;
    out << std::setprecision(9);
    for (auto& def : fractureSettings) out << def.key << ' ' << def.get(copy) << '\n';
}

FractureSettings FractureSettings::Load(std::filesystem::path const& path) {
    std::ifstream in(path);
    return Read(in);
}

void FractureSettings::Save(std::filesystem::path const& path) const {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) throw std::runtime_error("Cannot create fracture-settings.txt.tmp");
    Write(out);
    out.close();
    if (!out) throw std::runtime_error("Cannot write fracture-settings.txt.tmp");
    std::filesystem::rename(tmp, path);
}

} // namespace terra_star
