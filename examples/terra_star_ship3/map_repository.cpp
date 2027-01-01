#include "map_repository.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <fstream>
#include <stdexcept>

namespace terra_star {
namespace {

bool ValidFolder(std::string const& folder) {
    if (folder.empty() || folder == "." || folder == "..") return false;
    for (char c : folder)
        if (c == '/' || c == '\\' || c == ':') return false;
    return true;
}

std::string Trim(std::string line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return line;
}

std::string CleanMapName(std::string_view input) {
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

} // namespace

std::string MapRepository::Name(int id) {
    return std::format("地图 #{:03d}", id);
}

void MapRepository::Open(std::filesystem::path const& dataRoot) {
    root = std::filesystem::absolute(dataRoot).lexically_normal();
    entries.clear();
    activeId = 0;
    ready = false;
    LoadOrCreate();
    ready = true;
}

void MapRepository::LoadOrCreate() {
    auto path = root / registryName;
    std::ifstream in(path);
    if (in) {
        std::string line;
        int version{};
        bool haveVersion{};
        while (std::getline(in, line)) {
            line = Trim(std::move(line));
            if (line.empty()) continue;
            if (line.rfind("version=", 0) == 0) {
                version = std::stoi(line.substr(8));
                haveVersion = true;
            } else if (line.rfind("active=", 0) == 0) {
                activeId = std::stoi(line.substr(7));
            } else if (line.rfind("map=", 0) == 0) {
                auto body = line.substr(4);
                auto p1 = body.find('|');
                if (p1 == std::string::npos) throw std::runtime_error("Invalid maps.txt");
                auto p2 = body.find('|', p1 + 1);
                if (p2 == std::string::npos) throw std::runtime_error("Invalid maps.txt");
                int id = std::stoi(body.substr(0, p1));
                std::string folder = body.substr(p1 + 1, p2 - p1 - 1);
                auto p3 = body.find('|', p2 + 1);
                uint64_t seed = std::stoull(body.substr(p2 + 1, p3 == std::string::npos ? std::string::npos : p3 - p2 - 1));
                std::string name = p3 == std::string::npos ? std::string{} : CleanMapName(body.substr(p3 + 1));
                if (id <= 0 || !ValidFolder(folder)) throw std::runtime_error("Invalid maps.txt");
                if (std::any_of(entries.begin(), entries.end(), [id](MapEntry const& e) { return e.id == id; }))
                    throw std::runtime_error("Invalid maps.txt");
                if (name.empty()) name = Name(id);
                entries.push_back(MapEntry{id, folder, seed, root / folder, false, std::move(name)});
            } else {
                throw std::runtime_error("Invalid maps.txt");
            }
        }
        if (!haveVersion || version != 1 || entries.empty())
            throw std::runtime_error("Invalid maps.txt");
        std::sort(entries.begin(), entries.end(), [](MapEntry const& a, MapEntry const& b) { return a.id < b.id; });
        if (!Find(activeId)) activeId = entries.front().id;
        return;
    }
    entries.push_back(MapEntry{1, defaultFolder, defaultSeed, root / defaultFolder, false, Name(1)});
    activeId = 1;
    std::filesystem::create_directories(root);
    Save();
}

MapEntry MapRepository::Resolve(MapEntry entry) const {
    entry.directory = root / entry.folder;
    entry.generated = std::filesystem::exists(entry.directory / "data.mdb");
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
    std::string folder;
    for (;;) {
        folder = std::format("map-{}", nextId);
        bool used = std::any_of(entries.begin(), entries.end(),
            [&](MapEntry const& entry) { return entry.folder == folder; });
        if (!used && !std::filesystem::exists(root / folder)) break;
        ++nextId;
    }
    if (seed == 0) {
        auto now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        seed = uint64_t(now) ^ (uint64_t(nextId) * 0x9e3779b97f4a7c15ull);
        if (seed == 0) seed = 1;
    }
    MapEntry entry{nextId, folder, seed, root / folder, false, Name(nextId)};
    entries.push_back(entry);
    std::sort(entries.begin(), entries.end(), [](MapEntry const& a, MapEntry const& b) { return a.id < b.id; });
    activeId = nextId;
    Save();
    return Resolve(entry);
}

bool MapRepository::Rename(int id, std::string_view name) {
    auto it = std::find_if(entries.begin(), entries.end(), [id](MapEntry const& e) { return e.id == id; });
    if (it == entries.end()) return false;
    auto cleaned = CleanMapName(name);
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

void MapRepository::Save() const {
    std::filesystem::create_directories(root);
    std::ofstream out(root / registryName, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("Cannot write maps.txt");
    out << "version=1\n";
    out << "active=" << activeId << "\n";
    for (auto const& entry : entries)
        out << "map=" << entry.id << '|' << entry.folder << '|' << entry.seed << '|' << Resolve(entry).name << '\n';
    out.flush();
    if (!out) throw std::runtime_error("Cannot write maps.txt");
}

} // namespace terra_star
