#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace terra_star {

// One saved world map under the app data directory.
struct MapEntry {
    int id{};
    std::string folder;
    uint64_t seed{};
    std::filesystem::path directory;
    bool generated{}; // data.mdb exists
    std::string name;
    bool operator==(MapEntry const&) const = default;
};

// Manages the independent map save folders under the app data root. The
// selected/focused map is also the default entered from the main menu.
class MapRepository {
public:
    static constexpr char const* registryName = "maps.txt";
    static constexpr char const* defaultFolder = "world-65536-v4";
    static constexpr uint64_t defaultSeed = 2026;

    static std::string Name(int id);

    void Open(std::filesystem::path const& dataRoot);
    bool Ready() const { return ready; }
    std::filesystem::path const& Root() const { return root; }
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

    void LoadOrCreate();
    void Save() const;
    MapEntry Resolve(MapEntry entry) const;
};

} // namespace terra_star
