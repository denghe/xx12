#pragma once
#include "universe.h"
#include <array>
#include <filesystem>
#include <functional>
#include "xx_lmdb.h"
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>

namespace terra_star {

class PlanetRepository;

// A blueprint is a generated base and a separate hand-painted layer. Vacuum
// is an explicit cut, while 'natural' keeps following the generator.
struct PlanetRecipe {
    static constexpr int minRadius = 1, maxRadius = 120, maxSeed = 9999;
    // Same outer radius multiplier used by the generator: beyond this distance
    // the planet is always vacuum, so hand-painted cells are limited to it.
    static constexpr float sphereLimit = 1.05f;
    int type = 0, radius = 100, seed = 2026, veins = 100, caves = 100;
    bool operator==(PlanetRecipe const&) const = default;
    bool Valid() const;
    bool ContainsCell(int x, int y) const;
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
    static constexpr int tierCount = 5;
    static constexpr int variantCount = 8;

    static std::shared_ptr<PlanetLibrary const> BuiltIn();
    static PlanetLibrary Build();
    // Assets must be appended in ascending id order (Find uses binary search).
    void AddAsset(PlanetAsset asset) { assets.push_back(std::move(asset)); }

    PlanetAsset const* Find(uint32_t id) const;
    uint32_t Choose(uint64_t worldSeed, uint32_t bodyIndex, int radius, int type) const;
    static int TierForRadius(int radius);
    bool HasTier(int tier) const;
    // Deterministically keeps a fraction of each tier's assets, preserving id order.
    PlanetLibrary Filtered(uint64_t seed, std::array<float, tierCount> const& ratios) const;
    // Opens the shared planets/planets.mdb and renders every stored planet as a template.
    static std::shared_ptr<PlanetLibrary const> FromRepository(PlanetRepository& repository,
                                                               std::filesystem::path const& worldDirectory);
    std::vector<PlanetAsset> const& Assets() const { return assets; }

private:
    std::vector<PlanetAsset> assets;
};

struct PlanetDesign {
    static constexpr int side = Universe::side;
    static constexpr uint8_t natural = 255;
    static_assert(terra::materialCount < natural);
    PlanetRecipe recipe;
    std::vector<uint8_t> paint = std::vector<uint8_t>(side * side, natural);
    bool operator==(PlanetDesign const&) const = default;
    // Recipe plus hand-painted layer, used unchanged by the editor, previews and worlds.
    void Render(Universe::Cells& cells) const;
    void Fill(Universe& room) const;
    // Canonical TS2PLANET 1 bytes: header line + 256x256 paint layer.
    std::vector<uint8_t> Encode() const;
    static PlanetDesign Decode(std::span<const uint8_t> bytes);
};

// Every editable planet is stored in <world parent>/planets/planets.mdb as an
// LMDB entry. Keys are big-endian 32-bit ids; values are zstd-compressed
// TS2PLANET 1 byte streams.
struct PlanetEntry {
    int id{};
    PlanetRecipe recipe{};
    std::string name{};
};

// Editor view/tool state remembered per edited planet in planets/planets.mdb.
struct PlanetEditorMemo {
    float zoom{1.f};
    float centerX{Universe::side * .5f};
    float centerY{Universe::side * .5f};
    float brushRadius{3.f};
    uint8_t material{terra::Gold};
    bool erasing{};
    uint8_t maxRadius{}; // 0 derives the cap from the current recipe radius
    bool operator==(PlanetEditorMemo const&) const = default;
    std::array<uint8_t, 24> Encode() const;
    static PlanetEditorMemo Decode(std::span<uint8_t const> bytes);
};

class PlanetRepository {
public:
    // Display groups follow the five catalogue size tiers.
    static constexpr int tierCount = PlanetLibrary::tierCount;
    // Creation radii for the five size tiers.
    static constexpr int tierRadii[tierCount]{32, 60, 90, 110, 120};

    PlanetRepository() = default;
    ~PlanetRepository();
    PlanetRepository(PlanetRepository const&) = delete;
    PlanetRepository& operator=(PlanetRepository const&) = delete;

    static std::filesystem::path Directory(std::filesystem::path const& worldDirectory);
    static std::filesystem::path MdbPath(std::filesystem::path const& worldDirectory);
    // Actual cell extent of the editable jagged ring for a recipe radius,
    // and the measured maximum for each tier (uses ContainsCell's mask).
    static int MeasuredRadius(int recipeRadius);
    static int TierRadiusMax(int tier);
    static int TierForRadius(int radius);
    static std::string Name(PlanetRecipe const& recipe, int id);
    static std::string TierTitle(int tier);

    // Opens/creates planets/planets.mdb. A fresh database is seeded with the
    // built-in placeholder planets.
    void Open(std::filesystem::path const& worldDirectory);
    void Close();
    bool Ready() const { return lmdb.Ready(); }
    std::vector<PlanetEntry> List() const;
    bool Contains(int id) const;
    PlanetDesign Load(int id) const;
    std::string DisplayName(int id, PlanetRecipe const& recipe) const;
    void Rename(int id, std::string_view name) const;
    int NextId() const;
    int Create(PlanetDesign const& design);
    void Save(int id, PlanetDesign const& design) const;
    void Save(int id, PlanetDesign const& design, PlanetEditorMemo const& memo) const;
    bool LoadEditorMemo(int id, PlanetEditorMemo& memo) const;
    void SaveEditorMemo(int id, PlanetEditorMemo const& memo) const;
    bool Remove(int id);

private:
    std::mutex mutex;
    std::filesystem::path root;
    xx::LMDB lmdb;
    MDB_dbi metaDb{}, planetsDb{}, namesDb{}, stateDb{};

    void CloseImpl();
    void PutPlanet(xx::LMDBTxn& tx, int id, PlanetDesign const& design) const;
    void PutEditorMemo(xx::LMDBTxn& tx, int id, PlanetEditorMemo const& memo) const;
    PlanetDesign GetPlanet(xx::LMDBTxn& tx, int id) const;
    int MaxId(xx::LMDBTxn& tx) const;
};

// One history entry per drag, including slider drags. Keep the document
// alive across test flights, but never give the ship the editable buffer.

struct PlanetDocument {
    static constexpr int historyLimit = 32;
    PlanetDesign const& Current() const { return history[cursor]; }
    bool Dirty() const { return Current() != saved; }
    bool CanUndo() const { return cursor > 0; }
    bool CanRedo() const { return cursor + 1 < history.size(); }
    void LoadDesign(PlanetDesign design);
    void SaveWith(std::function<void(PlanetDesign const&)> const& writer);
    void SetRecipe(PlanetRecipe recipe);
    void Paint(DigCircle brush, uint8_t material, DigCircle const* previous = nullptr);
    // Alt+B restore brush: writes the saved paint layer back into the current draft.
    void RestoreSaved(DigCircle brush, DigCircle const* previous = nullptr);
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
