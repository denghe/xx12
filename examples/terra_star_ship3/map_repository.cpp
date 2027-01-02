#include "map_repository.h"

#include <algorithm>
#include <array>
#include <charconv>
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

void WriteActive(xx::LMDBTxn& tx, MDB_dbi metaDb, int activeId) {
    int32_t active = int32_t(activeId);
    Check(tx.Put(metaDb, "active", xx::LMDBView(active)));
}

void WriteEntry(xx::LMDBTxn& tx, MDB_dbi mapsDb, MapEntry const& entry, unsigned flags = 0) {
    auto key = KeyBytes(entry.id);
    Check(tx.Put(mapsDb, xx::LMDBView(key), EncodeRecord(entry.seed, entry.name), flags));
}

auto PendingDelete(std::filesystem::path path) {
    path += ".ts3-deleting";
    return path;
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
    return dataRoot / FileName(id);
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

void MapRepository::Open(std::filesystem::path const& dataRoot) {
    root = std::filesystem::absolute(dataRoot).lexically_normal();
    entries.clear();
    activeId = 0;
    ready = false;
    metaDb = mapsDb = 0;
    std::filesystem::create_directories(root);
    Check(lmdb.Init(MapsPath(root), IndexOptions()));
    try {
        LoadOrCreate();
        RecoverDeletes();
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
        Check(tx.Put(meta, "version", xx::LMDBView(formatVersion)));
        WriteActive(tx, meta, activeId);
        WriteEntry(tx, maps, entries.front());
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
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, 0));
    WriteActive(tx, metaDb, id);
    Check(tx.Commit());
    activeId = id;
    return true;
}

MapEntry MapRepository::Create(uint64_t seed) {
    int nextId = entries.empty() ? 0 : entries.back().id;
    for (;;) {
        if (nextId == INT_MAX) throw std::runtime_error("Map ids exhausted");
        ++nextId;
        auto file = FilePath(root, nextId);
        if (!std::filesystem::exists(file) && !std::filesystem::exists(LockPath(file))
            && !std::filesystem::exists(PendingDelete(file))) break;
    }
    if (seed == 0) {
        auto now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        seed = uint64_t(now) ^ (uint64_t(nextId) * 0x9e3779b97f4a7c15ull);
        if (seed == 0) seed = 1;
    }
    MapEntry entry{nextId, seed, Name(nextId), {}};
    auto result = Resolve(entry);
    entries.reserve(entries.size() + 1);
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, 0));
    WriteEntry(tx, mapsDb, entry, MDB_NOOVERWRITE);
    WriteActive(tx, metaDb, nextId);
    Check(tx.Commit());
    entries.push_back(std::move(entry));
    activeId = nextId;
    return result;
}

bool MapRepository::Rename(int id, std::string_view name) {
    auto it = std::find_if(entries.begin(), entries.end(), [id](MapEntry const& e) { return e.id == id; });
    if (it == entries.end()) return false;
    auto cleaned = CleanName(name);
    MapEntry renamed{id, it->seed, cleaned.empty() ? Name(id) : std::move(cleaned), {}};
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, 0));
    WriteEntry(tx, mapsDb, renamed);
    Check(tx.Commit());
    it->name.swap(renamed.name);
    return true;
}

bool MapRepository::Remove(int id) {
    auto it = std::find_if(entries.begin(), entries.end(), [id](MapEntry const& e) { return e.id == id; });
    if (it == entries.end() || entries.size() <= 1) return false;
    auto file = FilePath(root, id);
    auto staged = PendingDelete(file);
    if (std::filesystem::exists(staged)) throw std::runtime_error("Pending map deletion needs recovery");
    int next = activeId == id ? entries[it == entries.begin() ? 1 : 0].id : activeId;
    xx::LMDBTxn tx;
    Check(tx.Begin(lmdb, 0));
    Check(tx.Del(mapsDb, xx::LMDBView(KeyBytes(id))));
    WriteActive(tx, metaDb, next);
    // The lock file is disposable. If another reader holds it, fail before touching the save.
    std::filesystem::remove(LockPath(file));
    bool hasFile = std::filesystem::exists(file);
    if (hasFile) {
        if (!std::filesystem::is_regular_file(file)) throw std::runtime_error("Invalid map file");
        std::filesystem::rename(file, staged);
    }
    try {
        Check(tx.Commit());
    } catch (...) {
        if (hasFile) std::filesystem::rename(staged, file);
        throw;
    }
    entries.erase(it);
    activeId = next;
    std::error_code ec;
    if (hasFile) std::filesystem::remove(staged, ec); // Retry cleanup on the next open.
    return true;
}

void MapRepository::RecoverDeletes() {
    // The committed index decides which side of the rename survived a crash.
    for (auto const& item : std::filesystem::directory_iterator(root)) {
        auto name = item.path().filename().u8string();
        if (!name.starts_with(u8"map_") || !name.ends_with(u8".mdb.ts3-deleting")) continue;
        int id{};
        auto begin = reinterpret_cast<char const*>(name.data());
        if (std::from_chars(begin + 4, begin + name.size(), id).ec != std::errc{} || id <= 0) continue;
        auto file = FilePath(root, id);
        if (PendingDelete(file) != item.path() || !item.is_regular_file()) continue;
        if (Find(id)) {
            if (std::filesystem::exists(file)) throw std::runtime_error("Conflicting staged map save");
            std::filesystem::rename(item.path(), file);
        } else {
            std::error_code ec;
            std::filesystem::remove(item.path(), ec);
        }
    }
}

} // namespace terra_star
