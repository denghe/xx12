#pragma once
#include "universe.h"
#include <filesystem>

namespace terra_star {

// A blueprint is a generated base and a separate hand-painted layer. Vacuum
// is an explicit cut, while 'natural' keeps following the generator.
struct PlanetRecipe {
    static constexpr int minRadius = 24, maxRadius = 120, maxSeed = 9999;
    int type = 0, radius = 100, seed = 2026, veins = 100, caves = 100;
    bool operator==(PlanetRecipe const&) const = default;
    bool Valid() const;
    void Generate(Universe::Cells& cells) const;
};

struct PlanetDesign {
    static constexpr int side = Universe::side;
    static constexpr uint8_t natural = 255;
    static_assert(terra::materialCount < natural);
    PlanetRecipe recipe;
    std::vector<uint8_t> paint = std::vector<uint8_t>(side * side, natural);
    bool operator==(PlanetDesign const&) const = default;
    void Render(Universe::Cells& cells) const;
    void Fill(Universe& room) const;
    static PlanetDesign Load(std::filesystem::path const& path);
    void Save(std::filesystem::path const& path) const;
};

// One history entry per drag, including slider drags. Keep the document
// alive across test flights, but never give the ship the editable buffer.
inline constexpr int planetSlotCount = 3;
std::filesystem::path PlanetBlueprintPath(std::filesystem::path const& worldDirectory, int slot);

struct PlanetDocument {
    static constexpr int historyLimit = 32;
    PlanetDesign const& Current() const { return history[cursor]; }
    bool Dirty() const { return Current() != saved; }
    bool CanUndo() const { return cursor > 0; }
    bool CanRedo() const { return cursor + 1 < history.size(); }
    void Load(std::filesystem::path const& path);
    void Save(std::filesystem::path const& path);
    void SetRecipe(PlanetRecipe recipe);
    void Paint(DigCircle brush, uint8_t material, DigCircle const* previous = nullptr);
    void ClearPaint(bool blank);
    void EndGesture() { editing = false; }
    void Undo();
    void Redo();

private:
    PlanetDesign saved;
    std::vector<PlanetDesign> history{saved};
    size_t cursor{};
    bool editing{};
    PlanetDesign& Edit();
};

} // namespace terra_star
