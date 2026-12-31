#include "planet.h"
#include <algorithm>
#include <cassert>
#include <format>
#include <fstream>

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

} // namespace

std::filesystem::path PlanetBlueprintPath(std::filesystem::path const& worldDirectory, int slot) {
    return worldDirectory.parent_path() / "planets" / std::format("planet-{}.ts2", slot + 1);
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
    signature = 0;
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

uint64_t PlanetLibrary::Signature() const {
    if (signature) return signature;
    std::vector<uint32_t> ids;
    ids.reserve(assets.size());
    for (auto const& asset : assets) ids.push_back(asset.id);
    signature = Signature(ids);
    return signature;
}

uint64_t PlanetLibrary::Signature(std::vector<uint32_t> const& ids) const {
    uint64_t hash = 1469598103934665603ull;
    auto add = [&](void const* data, size_t size) {
        auto bytes = static_cast<unsigned char const*>(data);
        for (size_t i = 0; i < size; ++i) {
            hash ^= bytes[i];
            hash *= 1099511628211ull;
        }
    };
    for (auto id : ids) {
        auto asset = Find(id);
        if (!asset) continue;
        add(&asset->id, sizeof(asset->id));
        add(&asset->tier, sizeof(asset->tier));
        add(&asset->recipe, sizeof(asset->recipe));
        add(asset->cells.data(), asset->cells.size());
    }
    return hash ? hash : 1;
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
    signature = 0;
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
