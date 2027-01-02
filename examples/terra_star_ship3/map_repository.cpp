#include "map_repository.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <format>
#include <stdexcept>

namespace terra_star {
namespace {

void Check(int result) {
    if (result != MDB_SUCCESS) throw std::runtime_error(xx::LMDBError(result));
}

std::array<uint8_t, 4> KeyBytes(int id) {
    uint32_t value = uint32_t(id);
    return {uint8_t(value >> 24), uint8_t(value >> 16), uint8_t(value >> 8), uint8_t(value)};
}

int KeyId(std::string_view key) {
    if (key.size() != 4) return 0;
    auto p = static_cast<uint8_t const*>(static_cast<void const*>(key.data()));
    return int((uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]);
}

std::string EncodeRecord(uint64_t seed, std::string_view name) {
    std::string value(sizeof(seed) + name.size(), '\0');
    std::memcpy(value.data(), &seed, sizeof(seed));
    if (!name.empty()) std::memcpy(value.data() + sizeof(seed), name.data(), name.size());
    return value;
}

void DecodeRecord(std::string_view value, uint64_t& seed, std::string& name) {
    if (value.size() < sizeof(seed)) throw std::runtime_error("Invalid maps.mdb");
    std::memcpy(&seed, value.data(), sizeof(seed));
    name.assign(value.substr(sizeof(seed)));
}

void WriteAll(xx::LMDBTxn& tx, MDB_dbi metaDb, MDB_dbi mapsDb,
              std::vector<MapEntry> const& entries, int activeId) {
    Check(tx.Drop(mapsDb));
    uint32_t version = MapRepository::formatVersion;
    Check(tx.Put(metaDb, "version", xx::LMDBView(version)));
    int32_t active = int32_t(activeId);
    Check(tx.Put(metaDb, "active", xx::LMDBView(active)));
    for (auto const& entry : entries) {
        auto keyBytes = KeyBytes(entry.id);
        auto name = entry.name.empty() ? MapRepository::Name(entry.id) : entry.name;
        auto value = EncodeRecord(entry.seed, name);
        Check(tx.Put(mapsDb, xx::LMDBView(keyBytes), value));
    }
}

xx::LMDBOptions IndexOptions() {
    xx::LMDBOptions options;
    options.flags = MDB_NOSUBDIR;
    options.mapSize = 16u << 20;
    options.maxReaders = 126;
    options.maxDbs = 2;
    return options;
}

} // namespace

std::string MapRepository::Name(int id) {
    return std::format("地图 #{:03d}", id);
}

std::string MapRepository::FileName(int id) {
    return MapFileName(id);
}

std::filesystem::path MapRepository::FilePath(std::filesystem::path const& dataRoot, int id) {
    return MapPath(dataRoot, id);
}

std::string MapRepository::CleanName(std::string_view input) {
    auto isSpace = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    size_t begin = 0, end = input.size();
    while (begin < end && isSpace(uint8_t(input[begin]))) ++begin;
    while (end > begin && isSpace(uint8_t(input[end - 1]))) --end;
    std::string out;
    size_t codepoints = 0;
    for (size_t i = begin; i < end && codepoints < 24;) {
        unsigned char c = uint8_t(input[i]);
        size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
        if (i + len > end) break;
        bool valid = true;
        if (len > 1) {
            for (size_t k = 1; k < len; ++k)
                if ((uint8_t(input[i + k]) & 0xC0) != 0x80) { valid = false; break; }
        }
        if (!valid) { ++i; continue; }
        if (len == 1 && (c < 0x20 || c == 0x7F)) { ++i; continue; }
        out.append(input.substr(i, len));
        i += len;
        ++codepoints;
    }
    return out;
}

void MapRepository::WriteRegistry(std::filesystem::path const& dataRoot,
                                  std::vector<MapEntry> const& entries, int activeId) {
    auto root = std::filesystem::absolute(dataRoot).lexically_normal();
    std::filesystem::create_directories(root);
    xx::LMDB db;
    Check(db.Init(MapsPath(root), IndexOptions()));
    xx::LMDBTxn tx;
    Check(tx.Begin(db, 0));
    MDB_dbi meta{}, maps{};
    Check(tx.OpenDbi(meta, "meta", MDB_CREATE));
    Check(tx.OpenDbi(maps, "maps", MDB_CREATE));
    WriteAll(tx, meta, maps, entries, activeId);
    Check(tx.Commit());
}

void MapRepository::Open(std::filesystem::path const& dataRoot) {
    root = std::filesystem::absolute(dataRoot).lexically_normal();
    entries.clear();
    activeId = 0;
    ready = false;
    metaDb = mapsDb = 0;
    std::filesystem::create_directories(root);
    if (!std::filesystem::exists(MapsPath(root)) && HasLegacyLayout(root))
        throw std::runtime_error("Legacy data layout detected; run terra_star_ship3_migrate first");
    Check(lmdb.Init(MapsPath(root), IndexOptions()));
    try {
        LoadOrCreate();
    } catch (...) {
        lmdb.Close();
        metaDb = mapsDb = 0;
        throw;
    }
    ready = true;
}

void MapRepository::LoadOrCreate() {
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, 0));
    MDB_dbi meta{}, maps{};
    Check(tx.OpenDbi(meta, "meta", MDB_CREATE));
    Check(tx.OpenDbi(maps, "maps", MDB_CREATE));
    std::string_view versionData;
    int versionRc = tx.Get(meta, "version", versionData);
    if (versionRc == MDB_NOTFOUND) {
        MDB_stat stat{};
        Check(tx.Stat(maps, stat));
        if (stat.ms_entries) throw std::runtime_error("Invalid maps.mdb");
        entries.push_back(MapEntry{1, defaultSeed, Name(1), {}});
        activeId = 1;
        WriteAll(tx, meta, maps, entries, activeId);
        Check(tx.Commit());
        metaDb = meta;
        mapsDb = maps;
        return;
    }
    Check(versionRc);
    if (versionData.size() != sizeof(uint32_t)) throw std::runtime_error("Invalid maps.mdb");
    uint32_t version{};
    std::memcpy(&version, versionData.data(), sizeof(version));
    if (version != formatVersion) throw std::runtime_error("Incompatible maps.mdb");
    std::string_view activeData;
    Check(tx.Get(meta, "active", activeData));
    if (activeData.size() != sizeof(int32_t)) throw std::runtime_error("Invalid maps.mdb");
    int32_t savedActive{};
    std::memcpy(&savedActive, activeData.data(), sizeof(savedActive));
    {
        xx::LMDBCursor cursor;
        Check(tx.OpenCursor(maps, cursor));
        std::string_view key, value;
        int rc = cursor.First(key, value);
        while (rc == MDB_SUCCESS) {
            int id = KeyId(key);
            if (id <= 0) throw std::runtime_error("Invalid map id");
            uint64_t seed{};
            std::string name;
            DecodeRecord(value, seed, name);
            if (name.empty()) name = Name(id);
            entries.push_back(MapEntry{id, seed, std::move(name), {}});
            rc = cursor.Next(key, value);
        }
        if (rc != MDB_NOTFOUND) Check(rc);
    }
    if (entries.empty()) throw std::runtime_error("Invalid maps.mdb");
    std::sort(entries.begin(), entries.end(), [](MapEntry const& a, MapEntry const& b) { return a.id < b.id; });
    for (size_t i = 1; i < entries.size(); ++i)
        if (entries[i - 1].id == entries[i].id) throw std::runtime_error("Invalid maps.mdb");
    activeId = savedActive;
    if (!std::any_of(entries.begin(), entries.end(), [this](MapEntry const& e) { return e.id == activeId; }))
        activeId = entries.front().id;
    Check(tx.Commit());
    metaDb = meta;
    mapsDb = maps;
}

MapEntry MapRepository::Resolve(MapEntry entry) const {
    entry.path = FilePath(root, entry.id);
    if (entry.name.empty()) entry.name = Name(entry.id);
    return entry;
}

std::vector<MapEntry> MapRepository::List() const {
    std::vector<MapEntry> result;
    result.reserve(entries.size());
    for (auto const& entry : entries) result.push_back(Resolve(entry));
    return result;
}

std::optional<MapEntry> MapRepository::Find(int id) const {
    for (auto const& entry : entries)
        if (entry.id == id) return Resolve(entry);
    return std::nullopt;
}

MapEntry MapRepository::Active() const {
    if (entries.empty()) throw std::runtime_error("No maps available");
    for (auto const& entry : entries)
        if (entry.id == activeId) return Resolve(entry);
    return Resolve(entries.front());
}

bool MapRepository::SetActive(int id) {
    if (!std::any_of(entries.begin(), entries.end(), [id](MapEntry const& e) { return e.id == id; }))
        return false;
    if (activeId == id) return true;
    activeId = id;
    Save();
    return true;
}

MapEntry MapRepository::Create(uint64_t seed) {
    int nextId = 1;
    for (auto const& entry : entries) nextId = std::max(nextId, entry.id + 1);
    for (;;) {
        auto file = FilePath(root, nextId);
        if (!std::filesystem::exists(file) && !std::filesystem::exists(LockPath(file))) break;
        ++nextId;
    }
    if (seed == 0) {
        auto now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        seed = uint64_t(now) ^ (uint64_t(nextId) * 0x9e3779b97f4a7c15ull);
        if (seed == 0) seed = 1;
    }
    MapEntry entry{nextId, seed, Name(nextId), {}};
    entries.push_back(entry);
    std::sort(entries.begin(), entries.end(), [](MapEntry const& a, MapEntry const& b) { return a.id < b.id; });
    activeId = nextId;
    Save();
    return Resolve(entry);
}

bool MapRepository::Rename(int id, std::string_view name) {
    auto it = std::find_if(entries.begin(), entries.end(), [id](MapEntry const& e) { return e.id == id; });
    if (it == entries.end()) return false;
    auto cleaned = CleanName(name);
    it->name = cleaned.empty() ? Name(id) : std::move(cleaned);
    Save();
    return true;
}

bool MapRepository::Remove(int id) {
    auto it = std::find_if(entries.begin(), entries.end(), [id](MapEntry const& e) { return e.id == id; });
    if (it == entries.end() || entries.size() <= 1) return false;
    bool wasActive = id == activeId;
    entries.erase(it);
    if (wasActive || !std::any_of(entries.begin(), entries.end(),
            [this](MapEntry const& e) { return e.id == activeId; }))
        activeId = entries.front().id;
    Save();
    return true;
}

void MapRepository::Save() {
    if (!lmdb.Ready()) throw std::runtime_error("Map repository is not open");
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, 0));
    WriteAll(tx, metaDb, mapsDb, entries, activeId);
    Check(tx.Commit());
}

} // namespace terra_star
