#include "planet.h"
#include <algorithm>
#include <cassert>
#include <charconv>
#include <format>
#include <fstream>
#include <system_error>

namespace terra_star {

namespace {

uint32_t MixLibrary(uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    return v ^ (v >> 16);
}

constexpr char libraryMagic[] = "TS2LIB 1 ";
constexpr char planetMagic[] = "TS2PLANET 1 ";

bool ReadRecipe(std::filesystem::path const& path, PlanetRecipe& recipe) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[sizeof(planetMagic) - 1]{};
    if (!in.read(magic, sizeof(magic)) || std::string_view(magic, sizeof(magic)) != planetMagic) return false;
    if (!(in >> recipe.type >> recipe.radius >> recipe.seed >> recipe.veins >> recipe.caves) || !recipe.Valid()
        || in.get() != '\n') return false;
    return true;
}

} // namespace

constexpr int PlanetRepository::tierRadii[tierCount];
constexpr int PlanetRepository::tierMin[tierCount];
constexpr int PlanetRepository::tierMax[tierCount];

std::filesystem::path PlanetRepository::Directory(std::filesystem::path const& worldDirectory) {
    return worldDirectory.parent_path() / "planets";
}

std::filesystem::path PlanetRepository::FilePath(std::filesystem::path const& worldDirectory, int id) {
    return Directory(worldDirectory) / std::format("planet-{}.ts2", id);
}

int PlanetRepository::ParseId(std::string_view filename) {
    constexpr std::string_view prefix = "planet-", suffix = ".ts2";
    if (!filename.starts_with(prefix) || !filename.ends_with(suffix)) return 0;
    filename.remove_prefix(prefix.size());
    filename.remove_suffix(suffix.size());
    if (filename.empty() || (filename.size() > 1 && filename.front() == '0')) return 0;
    int value{};
    auto [ptr, ec] = std::from_chars(filename.data(), filename.data() + filename.size(), value);
    if (ec != std::errc{} || ptr != filename.data() + filename.size() || value <= 0) return 0;
    return value;
}

int PlanetRepository::TierForRadius(int radius) {
    for (int tier = 0; tier < tierCount; ++tier)
        if (radius <= tierMax[tier]) return tier;
    return tierCount - 1;
}

std::string PlanetRepository::Name(PlanetRecipe const& recipe, int id) {
    auto type = unsigned(recipe.type) < std::size(Body::names) ? recipe.type : 0;
    return std::format("{}  #{:03d}", Body::names[type], id);
}

std::string PlanetRepository::TierTitle(int tier) {
    tier = std::clamp(tier, 0, tierCount - 1);
    return std::format("尺寸等级 {}  ·  半径 {}-{} 格", tier + 1, tierMin[tier], tierMax[tier]);
}

void PlanetRepository::SeedPlaceholders(std::filesystem::path const& worldDirectory) {
    auto dir = Directory(worldDirectory);
    std::filesystem::create_directories(dir);
    auto marker = dir / ".placeholders-v1";
    if (std::filesystem::exists(marker)) return;
    auto library = PlanetLibrary::BuiltIn();
    int id = NextId(worldDirectory);
    std::vector<std::filesystem::path> written;
    try {
        for (auto const& asset : library->Assets()) {
            PlanetDesign design;
            design.recipe = asset.recipe;
            auto path = FilePath(worldDirectory, id++);
            design.Save(path);
            written.push_back(path);
        }
        std::ofstream out(marker, std::ios::binary | std::ios::trunc);
        out << "1\n";
        out.close();
        if (!out) throw std::runtime_error("Cannot write planet repository marker");
    } catch (...) {
        std::error_code ec;
        for (auto const& path : written) std::filesystem::remove(path, ec);
        throw;
    }
}

std::vector<PlanetEntry> PlanetRepository::List(std::filesystem::path const& worldDirectory) {
    std::vector<PlanetEntry> result;
    auto dir = Directory(worldDirectory);
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return result;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entryEc;
        if (!it->is_regular_file(entryEc)) continue;
        int id = ParseId(it->path().filename().string());
        if (id <= 0) continue;
        PlanetRecipe recipe;
        if (!ReadRecipe(it->path(), recipe)) continue;
        result.push_back({id, recipe});
    }
    std::sort(result.begin(), result.end(), [](PlanetEntry const& a, PlanetEntry const& b) { return a.id < b.id; });
    return result;
}

int PlanetRepository::NextId(std::filesystem::path const& worldDirectory) {
    int maxId{};
    auto dir = Directory(worldDirectory);
    std::error_code ec;
    if (std::filesystem::is_directory(dir, ec)) {
        for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code entryEc;
            if (!it->is_regular_file(entryEc)) continue;
            maxId = std::max(maxId, ParseId(it->path().filename().string()));
        }
    }
    return maxId + 1;
}

bool PlanetRepository::Remove(std::filesystem::path const& worldDirectory, int id) {
    std::error_code ec;
    bool removed = std::filesystem::remove(FilePath(worldDirectory, id), ec);
    return removed && !ec;
}

bool PlanetRecipe::Valid() const {
    return unsigned(type) < std::size(Body::names) && radius >= minRadius && radius <= maxRadius
        && seed >= 1 && seed <= maxSeed && veins >= 0 && veins <= 200 && caves >= 0 && caves <= 200;
}

int PlanetLibrary::TierForRadius(int radius) {
    if (radius < 80) return 0;
    if (radius < 300) return 1;
    if (radius < 760) return 2;
    if (radius < 1500) return 3;
    return 4;
}

PlanetLibrary PlanetLibrary::Build() {
    PlanetLibrary result;
    constexpr int radii[tierCount]{32, 60, 90, 110, 120};
    uint32_t id = 1;
    result.assets.reserve(tierCount * variantCount * std::size(Body::names));
    for (int tier = 0; tier < tierCount; ++tier) {
        for (int type = 0; type < int(std::size(Body::names)); ++type) {
            for (int variant = 0; variant < variantCount; ++variant) {
                PlanetAsset asset;
                asset.id = id++;
                asset.tier = tier;
                asset.recipe = {
                    type,
                    radii[tier],
                    1 + ((tier * 997 + type * 131 + variant * 17) % PlanetRecipe::maxSeed),
                    45 + ((variant * 23 + type * 11) % 156),
                    25 + ((tier * 19 + variant * 31 + type * 7) % 176)
                };
                asset.recipe.Generate(asset.cells);
                result.assets.push_back(std::move(asset));
            }
        }
    }
    return result;
}

void PlanetLibrary::AddGenerated(int count) {
    constexpr int radii[tierCount]{32, 60, 90, 110, 120};
    if (count <= 0) return;
    uint32_t id = uint32_t(assets.size()) + 1;
    for (int i = 0; i < count; ++i, ++id) {
        int tier = i % tierCount;
        int type = (i / tierCount) % int(std::size(Body::names));
        PlanetAsset asset;
        asset.id = id;
        asset.tier = tier;
        asset.recipe = {
            type,
            radii[tier],
            1 + int((id * 7919u + tier * 997u + type * 131u) % PlanetRecipe::maxSeed),
            20 + int((id * 37u + type * 11u) % 181),
            20 + int((id * 53u + tier * 19u) % 181)
        };
        asset.recipe.Generate(asset.cells);
        assets.push_back(std::move(asset));
    }
}

std::shared_ptr<PlanetLibrary const> PlanetLibrary::BuiltIn() {
    static std::shared_ptr<PlanetLibrary const> result =
        std::make_shared<PlanetLibrary const>(PlanetLibrary::Build());
    return result;
}

PlanetAsset const* PlanetLibrary::Find(uint32_t id) const {
    if (!id || id > assets.size() || assets[id - 1].id != id) return nullptr;
    return &assets[id - 1];
}

uint32_t PlanetLibrary::Choose(uint64_t worldSeed, uint32_t bodyIndex, int radius, int type) const {
    int tier = TierForRadius(radius);
    uint32_t hash = MixLibrary(uint32_t(worldSeed) ^ uint32_t(worldSeed >> 32)
        ^ MixLibrary(bodyIndex * 0x9e3779b9u) ^ uint32_t(radius * 0x85ebca6bu)
        ^ uint32_t(type * 0xc2b2ae35u));
    std::vector<uint32_t> candidates;
    for (auto const& asset : assets)
        if (int(asset.tier) == tier && asset.recipe.type == type) candidates.push_back(asset.id);
    if (candidates.empty()) return assets.empty() ? 0 : assets.front().id;
    return candidates[hash % candidates.size()];
}

void PlanetLibrary::Save(std::filesystem::path const& path) const {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    auto temp = path;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    uint32_t count = uint32_t(assets.size());
    out.write(libraryMagic, sizeof(libraryMagic) - 1);
    out.write(reinterpret_cast<char const*>(&count), sizeof(count));
    for (auto const& asset : assets) {
        out.write(reinterpret_cast<char const*>(&asset.id), sizeof(asset.id));
        out.write(reinterpret_cast<char const*>(&asset.tier), sizeof(asset.tier));
        out.write(reinterpret_cast<char const*>(&asset.recipe), sizeof(asset.recipe));
        out.write(reinterpret_cast<char const*>(asset.cells.data()), asset.cells.size());
    }
    out.close();
    if (!out) throw std::runtime_error("Cannot write planet library");
    std::filesystem::rename(temp, path);
}

void PlanetLibrary::SaveTo(std::filesystem::path const& path) const {
    Save(path);
}

void PlanetLibrary::Load(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    char magic[sizeof(libraryMagic) - 1]{};
    uint32_t count{};
    if (!in.read(magic, sizeof(magic)) || std::string_view(magic, sizeof(magic)) != libraryMagic
        || !in.read(reinterpret_cast<char*>(&count), sizeof(count))
        || count < tierCount * variantCount * std::size(Body::names))
        throw std::runtime_error("Invalid planet library header");
    assets.clear();
    assets.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        PlanetAsset asset;
        if (!in.read(reinterpret_cast<char*>(&asset.id), sizeof(asset.id))
            || !in.read(reinterpret_cast<char*>(&asset.tier), sizeof(asset.tier))
            || !in.read(reinterpret_cast<char*>(&asset.recipe), sizeof(asset.recipe))
            || !in.read(reinterpret_cast<char*>(asset.cells.data()), asset.cells.size())
            || asset.id != i + 1 || asset.tier >= tierCount || !asset.recipe.Valid())
            throw std::runtime_error("Invalid planet library asset");
        assets.push_back(std::move(asset));
    }
    if (in.peek() != EOF) throw std::runtime_error("Unexpected data after planet library");
}

std::shared_ptr<PlanetLibrary> PlanetLibrary::LoadOrBuild(std::filesystem::path const& path) {
    auto result = std::make_shared<PlanetLibrary>();
    if (std::filesystem::exists(path)) {
        result->Load(path);
    } else {
        *result = Build();
        result->Save(path);
    }
    return result;
}

void PlanetDesign::Render(Universe::Cells& cells) const {
    recipe.Generate(cells);
    for (size_t i = 0; i < cells.size(); ++i)
        if (paint[i] != natural) cells[i] = Cell(paint[i]);
    // Ship::Spawn reserves this same 4x4 launch area. Show it in the editor too.
    for (int y = side/2-2; y < side/2+2; ++y)
        std::fill_n(cells.begin() + Universe::Index(side/2-2, y), 4, vacuum);
}

void PlanetDesign::Fill(Universe& room) const {
    assert(room.size.x == side && room.size.y == side);
    room.cargo = {};
    auto& chunk = room.chunks.front();
    chunk = {};
    chunk.generated = true;
    chunk.cells = std::make_unique<Universe::Cells>();
    Render(*chunk.cells);
    chunk.occupied = uint32_t(chunk.cells->size() - std::count(chunk.cells->begin(), chunk.cells->end(), vacuum));
    if (!chunk.occupied) chunk.cells.reset();
}

PlanetDesign PlanetDesign::Load(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    PlanetDesign result;
    auto& p = result.recipe;
    char magic[12]{};
    if (!in.read(magic, sizeof(magic)) || std::string_view(magic, sizeof(magic)) != "TS2PLANET 1 "
        || !(in >> p.type >> p.radius >> p.seed >> p.veins >> p.caves) || !p.Valid() || in.get() != '\n'
        || !in.read(reinterpret_cast<char*>(result.paint.data()), result.paint.size())
        || in.peek() != EOF || !std::all_of(result.paint.begin(), result.paint.end(), [](uint8_t id) {
            return id == natural || (id < terra::materialCount && id != terra::Cave);
        })) throw std::runtime_error("Invalid planet blueprint");
    return result;
}

void PlanetDesign::Save(std::filesystem::path const& path) const {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << "TS2PLANET 1 " << recipe.type << ' ' << recipe.radius << ' ' << recipe.seed
        << ' ' << recipe.veins << ' ' << recipe.caves << '\n';
    out.write(reinterpret_cast<char const*>(paint.data()), paint.size());
    out.close();
    if (!out) throw std::runtime_error("Cannot write planet blueprint");
    std::filesystem::rename(tmp, path);
}

void PlanetDocument::Load(std::filesystem::path const& path) {
    // Validate the whole file before replacing a possibly unsaved draft.
    saved = std::filesystem::exists(path) ? PlanetDesign::Load(path) : PlanetDesign{};
    history.assign(1, saved);
    cursor = 0;
    EndGesture();
}

void PlanetDocument::Save(std::filesystem::path const& path) {
    EndGesture();
    Current().Save(path);
    saved = Current();
}

PlanetDesign& PlanetDocument::Edit() {
    if (!editing) {
        history.resize(cursor + 1);
        if (history.size() > historyLimit) history.erase(history.begin());
        history.push_back(history.back());
        cursor = history.size() - 1;
        editing = true;
    }
    return history[cursor];
}

void PlanetDocument::SetRecipe(PlanetRecipe recipe) {
    if (recipe.Valid() && recipe != Current().recipe) Edit().recipe = recipe;
}

void PlanetDocument::ClearPaint(bool blank) {
    EndGesture();
    auto value = blank ? uint8_t(vacuum) : PlanetDesign::natural;
    if (!std::all_of(Current().paint.begin(), Current().paint.end(), [=](auto v) { return v == value; }))
        std::fill_n(Edit().paint.begin(), Universe::side * Universe::side, value);
    EndGesture();
}

void PlanetDocument::Undo() {
    EndGesture();
    if (CanUndo()) --cursor;
}

void PlanetDocument::Redo() {
    EndGesture();
    if (CanRedo()) ++cursor;
}

} // namespace terra_star
