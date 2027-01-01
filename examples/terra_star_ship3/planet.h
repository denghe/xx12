#pragma once
#include "universe.h"
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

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

// A generated library entry is a reusable local planet template. The template
// uses the same 256x256 cell format as a test planet; world instances remap it
// to their own radius, so a small catalogue can cover the whole galaxy.
struct PlanetAsset {
    uint32_t id{};
    uint32_t tier{};
    PlanetRecipe recipe;
    Universe::Cells cells{};
};

class PlanetLibrary {
public:
    static constexpr uint32_t version = 1;
    static constexpr int tierCount = 5;
    static constexpr int variantCount = 8;

    static std::shared_ptr<PlanetLibrary const> BuiltIn();
    static std::shared_ptr<PlanetLibrary> LoadOrBuild(std::filesystem::path const& path);
    static PlanetLibrary Build();
    void AddGenerated(int count);
    void SaveTo(std::filesystem::path const& path) const;

    PlanetAsset const* Find(uint32_t id) const;
    uint32_t Choose(uint64_t worldSeed, uint32_t bodyIndex, int radius, int type) const;
    static int TierForRadius(int radius);
    std::vector<PlanetAsset> const& Assets() const { return assets; }

private:
    std::vector<PlanetAsset> assets;
    void Load(std::filesystem::path const& path);
    void Save(std::filesystem::path const& path) const;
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

// Every editable planet lives in its own file: <world parent>/planets/planet-N.ts2.
// Built-in catalogue entries are materialized once as ordinary files so they can
// be edited or deleted like any hand-made planet.
struct PlanetEntry {
    int id{};
    PlanetRecipe recipe{};
};

class PlanetRepository {
public:
    // Display groups follow the five catalogue size tiers.
    static constexpr int tierCount = PlanetLibrary::tierCount;
    static constexpr int tierRadii[tierCount]{32, 60, 90, 110, 120};
    static constexpr int tierMin[tierCount]{24, 46, 76, 101, 116};
    static constexpr int tierMax[tierCount]{45, 75, 100, 115, 120};

    static std::filesystem::path Directory(std::filesystem::path const& worldDirectory);
    static std::filesystem::path FilePath(std::filesystem::path const& worldDirectory, int id);
    static int ParseId(std::string_view filename);
    static int TierForRadius(int radius);
    static std::string Name(PlanetRecipe const& recipe, int id);
    static std::string TierTitle(int tier);
    // Write the batch-generated placeholders once, without touching existing files.
    static void SeedPlaceholders(std::filesystem::path const& worldDirectory);
    static std::vector<PlanetEntry> List(std::filesystem::path const& worldDirectory);
    static int NextId(std::filesystem::path const& worldDirectory);
    static bool Remove(std::filesystem::path const& worldDirectory, int id);
};

// One history entry per drag, including slider drags. Keep the document
// alive across test flights, but never give the ship the editable buffer.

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
