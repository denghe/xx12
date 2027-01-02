#pragma once
#include <filesystem>
#include <format>
#include <string>

namespace terra_star {

inline constexpr char const* settingsFileName = "settings.mdb";
inline constexpr char const* planetsFileName = "planets.mdb";
inline constexpr char const* mapsFileName = "maps.mdb";

inline std::string MapFileName(int id) {
    return std::format("map_{:03d}.mdb", id);
}

inline std::filesystem::path SettingsPath(std::filesystem::path const& dataRoot) {
    return dataRoot / settingsFileName;
}

inline std::filesystem::path PlanetsPath(std::filesystem::path const& dataRoot) {
    return dataRoot / planetsFileName;
}

inline std::filesystem::path MapsPath(std::filesystem::path const& dataRoot) {
    return dataRoot / mapsFileName;
}

inline std::filesystem::path LockPath(std::filesystem::path const& dbPath) {
    auto lock = dbPath;
    lock += "-lock";
    return lock;
}


} // namespace terra_star
