#include "planet.h"
#include <algorithm>
#include <cassert>
#include <format>
#include <fstream>

namespace terra_star {

std::filesystem::path PlanetBlueprintPath(std::filesystem::path const& worldDirectory, int slot) {
    return worldDirectory.parent_path() / "planets" / std::format("planet-{}.ts2", slot + 1);
}

bool PlanetRecipe::Valid() const {
    return unsigned(type) < std::size(Body::names) && radius >= minRadius && radius <= maxRadius
        && seed >= 1 && seed <= maxSeed && veins >= 0 && veins <= 200 && caves >= 0 && caves <= 200;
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
