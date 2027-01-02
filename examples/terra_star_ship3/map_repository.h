#pragma once
#include "data_paths.h"
#include "xx_lmdb.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace terra_star {

// One saved world map file under the app data directory.
struct MapEntry {
    int id{};
    uint64_t seed{};
    std::string name;
    std::filesystem::path path;
    bool operator==(MapEntry const&) const = default;
};

// Manages maps.mdb (index) and the single-file map_??.mdb saves. The
// selected/focused map is also the default entered from the main menu.
class MapRepository {
public:
    static constexpr uint32_t formatVersion = 1;
    static constexpr uint64_t defaultSeed = 2026;

    static std::string Name(int id);
    static std::string FileName(int id);
    static std::filesystem::path FilePath(std::filesystem::path const& dataRoot, int id);
    static std::string CleanName(std::string_view input);
    // Writes a fresh maps.mdb index (also used by the legacy migration tool).
    static void WriteRegistry(std::filesystem::path const& dataRoot,
                              std::vector<MapEntry> const& entries, int activeId);

    void Open(std::filesystem::path const& dataRoot);
    bool Ready() const { return ready; }
    std::vector<MapEntry> List() const;
    std::optional<MapEntry> Find(int id) const;
    MapEntry Active() const;
    int ActiveId() const { return activeId; }
    bool SetActive(int id);
    MapEntry Create(uint64_t seed = 0);
    bool Rename(int id, std::string_view name);
    bool Remove(int id);

private:
    std::filesystem::path root;
    std::vector<MapEntry> entries;
    int activeId{};
    bool ready{};
    xx::LMDB lmdb;
    MDB_dbi metaDb{}, mapsDb{};

    void LoadOrCreate();
    void Save();
    MapEntry Resolve(MapEntry entry) const;
};

} // namespace terra_star
