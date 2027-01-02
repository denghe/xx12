#include "settings.h"
#include "simulation_clock.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>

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

namespace {

constexpr uint32_t settingsVersion = 1;

void Check(int result) {
    if (result != MDB_SUCCESS) throw std::runtime_error(xx::LMDBError(result));
}

void CheckVersion(xx::LMDBTxn& tx, MDB_dbi db) {
    std::string_view value;
    int rc = tx.Get(db, "version", value);
    if (rc == MDB_NOTFOUND) return;
    Check(rc);
    if (value.size() != sizeof(uint32_t)) throw std::runtime_error("Invalid settings.mdb");
    uint32_t version{};
    std::memcpy(&version, value.data(), sizeof(version));
    if (version != settingsVersion) throw std::runtime_error("Incompatible settings.mdb");
}

void SavePayload(xx::LMDB const& lmdb, char const* key, std::string_view payload) {
    if (!lmdb.Ready()) throw std::runtime_error("Settings store is not open");
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, 0));
    MDB_dbi db{};
    Check(tx.OpenDbi(db));
    uint32_t version = settingsVersion;
    Check(tx.Put(db, "version", xx::LMDBView(version)));
    Check(tx.Put(db, key, payload));
    Check(tx.Commit());
}

std::optional<std::string> LoadPayload(xx::LMDB const& lmdb, char const* key) {
    if (!lmdb.Ready()) return std::nullopt;
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, MDB_RDONLY));
    MDB_dbi db{};
    Check(tx.OpenDbi(db));
    CheckVersion(tx, db);
    std::string_view value;
    int rc = tx.Get(db, key, value);
    if (rc == MDB_NOTFOUND) return std::nullopt;
    Check(rc);
    return std::string(value);
}

} // namespace

void SettingsStore::Open(std::filesystem::path const& path) {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    xx::LMDBOptions options;
    options.flags = MDB_NOSUBDIR;
    options.mapSize = 8u << 20;
    options.maxReaders = 126;
    options.maxDbs = 1;
    Check(lmdb.Init(path, options));
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, 0));
    MDB_dbi db{};
    Check(tx.OpenDbi(db));
    std::string_view version;
    int rc = tx.Get(db, "version", version);
    if (rc == MDB_NOTFOUND) {
        uint32_t v = settingsVersion;
        Check(tx.Put(db, "version", xx::LMDBView(v)));
        Check(tx.Commit());
    } else {
        Check(rc);
        tx.Abort();
    }
}

ShipSettings SettingsStore::LoadShip() const {
    auto payload = LoadPayload(lmdb, "ship");
    if (!payload) return {};
    std::istringstream in(*payload);
    return ShipSettings::Read(in);
}

void SettingsStore::SaveShip(ShipSettings const& value) const {
    std::ostringstream out;
    value.Write(out);
    SavePayload(lmdb, "ship", out.str());
}

FractureSettings SettingsStore::LoadFracture() const {
    auto payload = LoadPayload(lmdb, "fracture");
    if (!payload) return {};
    std::istringstream in(*payload);
    return FractureSettings::Read(in);
}

void SettingsStore::SaveFracture(FractureSettings const& value) const {
    std::ostringstream out;
    value.Write(out);
    SavePayload(lmdb, "fracture", out.str());
}

} // namespace terra_star
