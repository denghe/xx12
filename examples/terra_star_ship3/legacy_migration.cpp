#include "legacy_migration.h"
#include "data_paths.h"
#include "map_repository.h"
#include "settings.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace terra_star {
namespace {

struct LegacyMap {
    int id{};
    std::string folder;
    uint64_t seed{};
    std::string name;
};

std::string TrimLine(std::string line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return line;
}

bool ValidFolder(std::string const& folder) {
    if (folder.empty() || folder == "." || folder == "..") return false;
    for (char c : folder)
        if (c == '/' || c == '\\' || c == ':') return false;
    return true;
}

std::vector<LegacyMap> LoadLegacyMaps(std::filesystem::path const& mapsTxt, int& activeId) {
    std::ifstream in(mapsTxt, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open legacy maps.txt");
    std::vector<LegacyMap> maps;
    int version{};
    bool haveVersion{};
    activeId = 0;
    std::string line;
    while (std::getline(in, line)) {
        line = TrimLine(std::move(line));
        if (line.empty()) continue;
        if (line.rfind("version=", 0) == 0) {
            version = std::stoi(line.substr(8));
            haveVersion = true;
        } else if (line.rfind("active=", 0) == 0) {
            activeId = std::stoi(line.substr(7));
        } else if (line.rfind("map=", 0) == 0) {
            auto body = line.substr(4);
            auto p1 = body.find('|');
            if (p1 == std::string::npos) throw std::runtime_error("Invalid legacy maps.txt");
            auto p2 = body.find('|', p1 + 1);
            if (p2 == std::string::npos) throw std::runtime_error("Invalid legacy maps.txt");
            int id = std::stoi(body.substr(0, p1));
            std::string folder = body.substr(p1 + 1, p2 - p1 - 1);
            auto p3 = body.find('|', p2 + 1);
            uint64_t seed = std::stoull(body.substr(p2 + 1, p3 == std::string::npos ? std::string::npos : p3 - p2 - 1));
            std::string name = p3 == std::string::npos ? std::string{} : MapRepository::CleanName(body.substr(p3 + 1));
            if (id <= 0 || !ValidFolder(folder)) throw std::runtime_error("Invalid legacy maps.txt");
            if (std::any_of(maps.begin(), maps.end(), [id](LegacyMap const& m) { return m.id == id; }))
                throw std::runtime_error("Invalid legacy maps.txt");
            if (name.empty()) name = MapRepository::Name(id);
            maps.push_back({id, std::move(folder), seed, std::move(name)});
        } else {
            throw std::runtime_error("Invalid legacy maps.txt");
        }
    }
    if (!haveVersion || version != 1 || maps.empty())
        throw std::runtime_error("Invalid legacy maps.txt");
    std::sort(maps.begin(), maps.end(), [](LegacyMap const& a, LegacyMap const& b) { return a.id < b.id; });
    if (std::none_of(maps.begin(), maps.end(), [activeId](LegacyMap const& m) { return m.id == activeId; }))
        activeId = maps.front().id;
    return maps;
}

} // namespace

LegacyMigrationResult MigrateLegacyData(std::filesystem::path const& dataRoot) {
    namespace fs = std::filesystem;
    LegacyMigrationResult result;
    auto root = fs::absolute(dataRoot).lexically_normal();
    auto mapsTxt = root / "maps.txt";
    auto oldPlanetsDir = root / "planets";
    auto oldPlanetsFile = oldPlanetsDir / "planets.mdb";
    auto shipTxt = root / "exhaust-settings.txt";
    auto fractureTxt = root / "fracture-settings.txt";
    bool hasMaps = fs::exists(mapsTxt);
    bool hasPlanets = fs::exists(oldPlanetsFile);
    bool hasShip = fs::exists(shipTxt);
    bool hasFracture = fs::exists(fractureTxt);
    if (!hasMaps && !hasPlanets && !hasShip && !hasFracture) return result;

    // Preflight all conflicts and parse the legacy index before touching anything.
    if (hasShip || hasFracture) {
        if (fs::exists(SettingsPath(root))) throw std::runtime_error("settings.mdb already exists");
    }
    if (hasPlanets && fs::exists(PlanetsPath(root))) throw std::runtime_error("planets.mdb already exists");
    std::vector<LegacyMap> legacyMaps;
    int legacyActive{};
    if (hasMaps) {
        if (fs::exists(MapsPath(root))) throw std::runtime_error("maps.mdb already exists");
        legacyMaps = LoadLegacyMaps(mapsTxt, legacyActive);
        for (auto const& m : legacyMaps)
            if (fs::exists(MapPath(root, m.id))) throw std::runtime_error("Target map file already exists");
    }

    if (hasShip || hasFracture) {
        ShipSettings ship;
        if (hasShip) {
            std::ifstream in(shipTxt);
            if (!in) throw std::runtime_error("Cannot open legacy exhaust-settings.txt");
            ship = ShipSettings::Read(in);
        }
        FractureSettings fracture;
        if (hasFracture) {
            std::ifstream in(fractureTxt);
            if (!in) throw std::runtime_error("Cannot open legacy fracture-settings.txt");
            fracture = FractureSettings::Read(in);
        }
        {
            SettingsStore store;
            store.Open(SettingsPath(root));
            store.SaveShip(ship);
            store.SaveFracture(fracture);
        }
        if (hasShip) fs::remove(shipTxt);
        if (hasFracture) fs::remove(fractureTxt);
        result.settings = true;
    }

    if (hasPlanets) {
        fs::rename(oldPlanetsFile, PlanetsPath(root));
        std::error_code ec;
        fs::remove_all(oldPlanetsDir, ec);
        if (ec) throw std::system_error(ec, "Cannot remove legacy planets directory");
        result.planets = true;
    }

    if (hasMaps) {
        std::vector<MapEntry> entries;
        entries.reserve(legacyMaps.size());
        for (auto const& m : legacyMaps) {
            auto oldDir = root / m.folder;
            auto oldFile = oldDir / "data.mdb";
            auto newFile = MapPath(root, m.id);
            if (fs::exists(oldFile)) {
                std::error_code ec;
                fs::rename(oldFile, newFile, ec);
                if (ec) throw std::system_error(ec, "Cannot move legacy map file");
            }
            std::error_code ec;
            if (fs::exists(oldDir)) {
                fs::remove_all(oldDir, ec);
                if (ec) throw std::system_error(ec, "Cannot remove legacy map folder");
            }
            entries.push_back({m.id, m.seed, m.name, newFile});
        }
        MapRepository::WriteRegistry(root, entries, legacyActive);
        std::error_code ec;
        fs::remove(mapsTxt, ec);
        if (ec) throw std::system_error(ec, "Cannot remove legacy maps.txt");
        result.maps = true;
        result.mapCount = int(entries.size());
    }
    return result;
}

} // namespace terra_star
