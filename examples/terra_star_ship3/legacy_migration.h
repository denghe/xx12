#pragma once
#include <filesystem>

namespace terra_star {

struct LegacyMigrationResult {
    bool settings{};
    bool planets{};
    bool maps{};
    int mapCount{};
    bool Migrated() const { return settings || planets || maps; }
};

// One-time in-place migration from the legacy directory layout to:
// settings.mdb, planets.mdb, maps.mdb and map_??.mdb files. Old files are removed.
LegacyMigrationResult MigrateLegacyData(std::filesystem::path const& dataRoot);

} // namespace terra_star
