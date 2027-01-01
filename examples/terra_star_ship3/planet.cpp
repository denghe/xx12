#include "planet.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <charconv>
#include <cmath>
#include <cstring>
#include <format>
#include <stdexcept>
#include <system_error>
#include <zstd.h>

namespace terra_star {

namespace {

uint32_t MixLibrary(uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    return v ^ (v >> 16);
}

constexpr size_t planetBytesMax = 128 * 1024;
constexpr size_t repositoryMapSize = size_t(256) << 20;

void Check(int result) {
    if (result != MDB_SUCCESS) throw std::runtime_error(mdb_strerror(result));
}

struct Transaction {
    MDB_txn* txn{};
    explicit Transaction(MDB_env* env, unsigned flags = 0) {
        Check(mdb_txn_begin(env, nullptr, flags, &txn));
    }
    ~Transaction() {
        if (txn) mdb_txn_abort(txn);
    }
    Transaction(Transaction const&) = delete;
    Transaction& operator=(Transaction const&) = delete;
    void Commit() {
        Check(mdb_txn_commit(txn));
        txn = nullptr;
    }
};

struct Cursor {
    MDB_cursor* cursor{};
    Cursor(MDB_txn* txn, MDB_dbi db) { Check(mdb_cursor_open(txn, db, &cursor)); }
    ~Cursor() {
        if (cursor) mdb_cursor_close(cursor);
    }
    Cursor(Cursor const&) = delete;
    Cursor& operator=(Cursor const&) = delete;
};

std::array<uint8_t, 4> KeyBytes(int id) {
    uint32_t value = uint32_t(id);
    return {uint8_t(value >> 24), uint8_t(value >> 16), uint8_t(value >> 8), uint8_t(value)};
}

int KeyId(MDB_val const& key) {
    if (key.mv_size != 4) return 0;
    auto p = static_cast<uint8_t const*>(key.mv_data);
    return int((uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]);
}

std::string StoredName(MDB_txn* txn, MDB_dbi namesDb, int id, PlanetRecipe const& recipe) {
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()}, value{};
    int rc = mdb_get(txn, namesDb, &key, &value);
    if (rc == MDB_SUCCESS && value.mv_size > 0)
        return std::string(static_cast<char const*>(value.mv_data), value.mv_size);
    if (rc != MDB_NOTFOUND) Check(rc);
    return PlanetRepository::Name(recipe, id);
}

std::string CleanName(std::string_view input) {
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

bool MetaGet(MDB_txn* txn, MDB_dbi db, std::string_view name, MDB_val& out) {
    MDB_val key{name.size(), const_cast<char*>(name.data())};
    int rc = mdb_get(txn, db, &key, &out);
    if (rc == MDB_NOTFOUND) return false;
    Check(rc);
    return true;
}

void MetaPut(MDB_txn* txn, MDB_dbi db, std::string_view name, void const* data, size_t size) {
    MDB_val key{name.size(), const_cast<char*>(name.data())};
    MDB_val value{size, const_cast<void*>(data)};
    Check(mdb_put(txn, db, &key, &value, 0));
}

std::vector<uint8_t> Compress(std::span<uint8_t const> input) {
    std::vector<uint8_t> output(ZSTD_compressBound(input.size()));
    auto size = ZSTD_compress(output.data(), output.size(), input.data(), input.size(), 1);
    if (ZSTD_isError(size)) throw std::runtime_error(ZSTD_getErrorName(size));
    output.resize(size);
    return output;
}

std::vector<uint8_t> Decompress(MDB_val const& value) {
    auto size = ZSTD_getFrameContentSize(value.mv_data, value.mv_size);
    if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN
        || size == 0 || size > planetBytesMax)
        throw std::runtime_error("Invalid compressed planet");
    std::vector<uint8_t> output(static_cast<size_t>(size));
    auto n = ZSTD_decompress(output.data(), output.size(), value.mv_data, value.mv_size);
    if (ZSTD_isError(n) || n != output.size()) throw std::runtime_error("Invalid compressed planet");
    return output;
}

} // namespace

constexpr int PlanetRepository::tierRadii[tierCount];

std::filesystem::path PlanetRepository::Directory(std::filesystem::path const& worldDirectory) {
    return worldDirectory.parent_path() / "planets";
}

std::filesystem::path PlanetRepository::MdbPath(std::filesystem::path const& worldDirectory) {
    return Directory(worldDirectory) / "planets.mdb";
}

int PlanetRepository::MeasuredRadius(int recipeRadius) {
    recipeRadius = std::clamp(recipeRadius, PlanetRecipe::minRadius, PlanetRecipe::maxRadius);
    static const std::array<int, PlanetRecipe::maxRadius + 1> cache = [] {
        std::array<int, PlanetRecipe::maxRadius + 1> values{};
        for (int r = PlanetRecipe::minRadius; r <= PlanetRecipe::maxRadius; ++r) {
            PlanetRecipe recipe;
            recipe.radius = r;
            int extent = 0;
            for (int y = 0; y < Universe::side; ++y)
                for (int x = 0; x < Universe::side; ++x)
                    if (recipe.ContainsCell(x, y))
                        extent = std::max({extent, x + 1 - Universe::side / 2,
                                           Universe::side / 2 - x,
                                           y + 1 - Universe::side / 2,
                                           Universe::side / 2 - y});
            values[r] = extent;
        }
        return values;
    }();
    return cache[recipeRadius];
}

int PlanetRepository::TierRadiusMax(int tier) {
    tier = std::clamp(tier, 0, tierCount - 1);
    static const std::array<int, tierCount> values = [] {
        std::array<int, tierCount> result{};
        for (int i = 0; i < tierCount; ++i) result[i] = MeasuredRadius(tierRadii[i]);
        return result;
    }();
    return values[tier];
}

int PlanetRepository::TierForRadius(int radius) {
    int measured = MeasuredRadius(radius);
    for (int tier = 0; tier < tierCount; ++tier)
        if (measured <= TierRadiusMax(tier)) return tier;
    return tierCount - 1;
}

std::string PlanetRepository::Name(PlanetRecipe const& recipe, int id) {
    auto type = unsigned(recipe.type) < std::size(Body::names) ? recipe.type : 0;
    return std::format("{}  #{:03d}", Body::names[type], id);
}

std::string PlanetRepository::TierTitle(int tier) {
    tier = std::clamp(tier, 0, tierCount - 1);
    return std::format("尺寸等级 {}  ·  最大半径 {} 格", tier + 1, TierRadiusMax(tier));
}

PlanetRepository::~PlanetRepository() {
    Close();
}

void PlanetRepository::CloseImpl() {
    if (env) {
        mdb_env_close(env);
        env = nullptr;
    }
    metaDb = planetsDb = namesDb = stateDb = 0;
    root.clear();
}

void PlanetRepository::Close() {
    std::lock_guard lock(mutex);
    CloseImpl();
}

void PlanetRepository::PutPlanet(MDB_txn* txn, int id, PlanetDesign const& design) const {
    auto bytes = design.Encode();
    auto compressed = Compress(bytes);
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()};
    MDB_val value{compressed.size(), compressed.data()};
    Check(mdb_put(txn, planetsDb, &key, &value, 0));
}

void PlanetRepository::PutEditorMemo(MDB_txn* txn, int id, PlanetEditorMemo const& memo) const {
    auto bytes = memo.Encode();
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()};
    MDB_val value{bytes.size(), bytes.data()};
    Check(mdb_put(txn, stateDb, &key, &value, 0));
}

PlanetDesign PlanetRepository::GetPlanet(MDB_txn* txn, int id) const {
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()}, value{};
    int rc = mdb_get(txn, planetsDb, &key, &value);
    if (rc == MDB_NOTFOUND) throw std::runtime_error("Planet not found");
    Check(rc);
    auto bytes = Decompress(value);
    return PlanetDesign::Decode(bytes);
}

int PlanetRepository::MaxId(MDB_txn* txn) const {
    Cursor cursor(txn, planetsDb);
    MDB_val key{}, value{};
    int rc = mdb_cursor_get(cursor.cursor, &key, &value, MDB_LAST);
    if (rc == MDB_NOTFOUND) return 0;
    Check(rc);
    int id = KeyId(key);
    if (id <= 0) throw std::runtime_error("Invalid planet id");
    return id;
}

void PlanetRepository::Open(std::filesystem::path const& worldDirectory) {
    std::lock_guard lock(mutex);
    auto normalized = std::filesystem::absolute(worldDirectory).lexically_normal();
    if (env && normalized == root) return;
    CloseImpl();
    auto dir = Directory(normalized);
    std::filesystem::create_directories(dir);
    MDB_env* handle{};
    Check(mdb_env_create(&handle));
    try {
        Check(mdb_env_set_maxdbs(handle, 4));
        Check(mdb_env_set_mapsize(handle, repositoryMapSize));
        auto path = MdbPath(normalized).u8string();
        Check(mdb_env_open(handle, reinterpret_cast<char const*>(path.c_str()), MDB_NOSUBDIR, 0664));
    } catch (...) {
        mdb_env_close(handle);
        throw;
    }
    env = handle;
    root = normalized;
    try {
        Transaction tx(env, 0);
        Check(mdb_dbi_open(tx.txn, "meta", MDB_CREATE, &metaDb));
        Check(mdb_dbi_open(tx.txn, "planets", MDB_CREATE, &planetsDb));
        Check(mdb_dbi_open(tx.txn, "names", MDB_CREATE, &namesDb));
        Check(mdb_dbi_open(tx.txn, "state", MDB_CREATE, &stateDb));
        MDB_val schema{};
        if (!MetaGet(tx.txn, metaDb, "schema", schema)) {
            int next = 1;
            for (auto const& asset : PlanetLibrary::BuiltIn()->Assets()) {
                PlanetDesign design;
                design.recipe = asset.recipe;
                PutPlanet(tx.txn, next++, design);
            }
            uint32_t version = 1;
            MetaPut(tx.txn, metaDb, "schema", &version, sizeof(version));
        }
        tx.Commit();
    } catch (...) {
        CloseImpl();
        throw;
    }
}

std::vector<PlanetEntry> PlanetRepository::List() const {
    std::vector<PlanetEntry> result;
    if (!env) return result;
    Transaction tx(env, MDB_RDONLY);
    Cursor cursor(tx.txn, planetsDb);
    MDB_val key{}, value{};
    int rc = mdb_cursor_get(cursor.cursor, &key, &value, MDB_FIRST);
    while (rc == MDB_SUCCESS) {
        int id = KeyId(key);
        if (id > 0) {
            try {
                auto bytes = Decompress(value);
                auto design = PlanetDesign::Decode(bytes);
                result.push_back({id, design.recipe, StoredName(tx.txn, namesDb, id, design.recipe)});
            } catch (std::exception const&) {
                // Skip malformed entries, matching the old corrupt-file behavior.
            }
        }
        rc = mdb_cursor_get(cursor.cursor, &key, &value, MDB_NEXT);
    }
    if (rc != MDB_NOTFOUND) Check(rc);
    return result;
}

bool PlanetRepository::Contains(int id) const {
    if (!env || id <= 0) return false;
    Transaction tx(env, MDB_RDONLY);
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()}, value{};
    int rc = mdb_get(tx.txn, planetsDb, &key, &value);
    if (rc == MDB_NOTFOUND) return false;
    Check(rc);
    return true;
}

PlanetDesign PlanetRepository::Load(int id) const {
    if (!env) throw std::runtime_error("Planet repository is not open");
    if (id <= 0) throw std::runtime_error("Invalid planet id");
    Transaction tx(env, MDB_RDONLY);
    return GetPlanet(tx.txn, id);
}

std::string PlanetRepository::DisplayName(int id, PlanetRecipe const& recipe) const {
    if (!env || id <= 0) return Name(recipe, id);
    Transaction tx(env, MDB_RDONLY);
    return StoredName(tx.txn, namesDb, id, recipe);
}

void PlanetRepository::Rename(int id, std::string_view name) const {
    if (!env) throw std::runtime_error("Planet repository is not open");
    if (id <= 0) throw std::runtime_error("Invalid planet id");
    auto cleaned = CleanName(name);
    Transaction tx(env, 0);
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()}, value{};
    int rc = mdb_get(tx.txn, planetsDb, &key, &value);
    if (rc == MDB_NOTFOUND) throw std::runtime_error("Planet not found");
    Check(rc);
    if (cleaned.empty()) {
        rc = mdb_del(tx.txn, namesDb, &key, nullptr);
        if (rc != MDB_NOTFOUND) Check(rc);
    } else {
        MDB_val val{cleaned.size(), cleaned.data()};
        Check(mdb_put(tx.txn, namesDb, &key, &val, 0));
    }
    tx.Commit();
}

int PlanetRepository::NextId() const {
    if (!env) return 1;
    Transaction tx(env, MDB_RDONLY);
    return MaxId(tx.txn) + 1;
}

int PlanetRepository::Create(PlanetDesign const& design) {
    if (!env) throw std::runtime_error("Planet repository is not open");
    Transaction tx(env, 0);
    int id = MaxId(tx.txn) + 1;
    PutPlanet(tx.txn, id, design);
    tx.Commit();
    return id;
}

void PlanetRepository::Save(int id, PlanetDesign const& design) const {
    if (!env) throw std::runtime_error("Planet repository is not open");
    if (id <= 0) throw std::runtime_error("Invalid planet id");
    Transaction tx(env, 0);
    PutPlanet(tx.txn, id, design);
    tx.Commit();
}

void PlanetRepository::Save(int id, PlanetDesign const& design, PlanetEditorMemo const& memo) const {
    if (!env) throw std::runtime_error("Planet repository is not open");
    if (id <= 0) throw std::runtime_error("Invalid planet id");
    Transaction tx(env, 0);
    PutPlanet(tx.txn, id, design);
    PutEditorMemo(tx.txn, id, memo);
    tx.Commit();
}

bool PlanetRepository::LoadEditorMemo(int id, PlanetEditorMemo& memo) const {
    if (!env || id <= 0 || !stateDb) return false;
    Transaction tx(env, MDB_RDONLY);
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()}, value{};
    int rc = mdb_get(tx.txn, stateDb, &key, &value);
    if (rc == MDB_NOTFOUND) return false;
    Check(rc);
    try {
        memo = PlanetEditorMemo::Decode({static_cast<uint8_t const*>(value.mv_data), value.mv_size});
        return true;
    } catch (std::exception const&) {
        return false;
    }
}

void PlanetRepository::SaveEditorMemo(int id, PlanetEditorMemo const& memo) const {
    if (!env) throw std::runtime_error("Planet repository is not open");
    if (id <= 0) throw std::runtime_error("Invalid planet id");
    Transaction tx(env, 0);
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()}, value{};
    int rc = mdb_get(tx.txn, planetsDb, &key, &value);
    if (rc == MDB_NOTFOUND) throw std::runtime_error("Planet not found");
    Check(rc);
    PutEditorMemo(tx.txn, id, memo);
    tx.Commit();
}

bool PlanetRepository::Remove(int id) {
    if (!env || id <= 0) return false;
    Transaction tx(env, 0);
    auto keyBytes = KeyBytes(id);
    MDB_val key{keyBytes.size(), keyBytes.data()};
    int rc = mdb_del(tx.txn, planetsDb, &key, nullptr);
    if (rc == MDB_NOTFOUND) return false;
    Check(rc);
    rc = mdb_del(tx.txn, stateDb, &key, nullptr);
    if (rc != MDB_NOTFOUND) Check(rc);
    tx.Commit();
    return true;
}

std::array<uint8_t, 24> PlanetEditorMemo::Encode() const {
    std::array<uint8_t, 24> bytes{};
    bytes[0] = 'P'; bytes[1] = 'M'; bytes[2] = 'E'; bytes[3] = 'M';
    auto put = [&](size_t offset, auto const& value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    };
    put(4, zoom);
    put(8, centerX);
    put(12, centerY);
    put(16, brushRadius);
    bytes[20] = material;
    bytes[21] = erasing ? 1 : 0;
    bytes[22] = maxRadius;
    return bytes;
}

PlanetEditorMemo PlanetEditorMemo::Decode(std::span<uint8_t const> bytes) {
    if (bytes.size() != 24 || bytes[0] != 'P' || bytes[1] != 'M' || bytes[2] != 'E' || bytes[3] != 'M')
        throw std::runtime_error("Invalid editor state");
    PlanetEditorMemo memo;
    auto get = [&](size_t offset, auto& value) {
        std::memcpy(&value, bytes.data() + offset, sizeof(value));
    };
    get(4, memo.zoom);
    get(8, memo.centerX);
    get(12, memo.centerY);
    get(16, memo.brushRadius);
    memo.material = bytes[20];
    memo.erasing = bytes[21] != 0;
    memo.maxRadius = bytes[22];
    bool validCap = memo.maxRadius == 0;
    for (int i = 0; i < PlanetRepository::tierCount && !validCap; ++i)
        if (int(memo.maxRadius) == PlanetRepository::TierRadiusMax(i)
            || int(memo.maxRadius) == PlanetRepository::tierRadii[i]) validCap = true;
    if (!std::isfinite(memo.zoom) || memo.zoom < 1.f || memo.zoom > 24.f
        || !std::isfinite(memo.centerX) || memo.centerX < 0.f || memo.centerX > float(PlanetDesign::side)
        || !std::isfinite(memo.centerY) || memo.centerY < 0.f || memo.centerY > float(PlanetDesign::side)
        || !std::isfinite(memo.brushRadius) || memo.brushRadius < 0.f || memo.brushRadius > 20.f
        || !(memo.material == PlanetDesign::natural || memo.material < terra::materialCount)
        || bytes[21] > 1 || bytes[23] != 0 || !validCap)
        throw std::runtime_error("Invalid editor state");
    return memo;
}

bool PlanetRecipe::Valid() const {
    return unsigned(type) < std::size(Body::names) && radius >= minRadius && radius <= maxRadius
        && seed >= 1 && seed <= maxSeed && veins >= 0 && veins <= 200 && caves >= 0 && caves <= 200;
}

bool PlanetRecipe::ContainsCell(int x, int y) const {
    float dx = float(x) - Universe::side * .5f + .5f;
    float dy = float(y) - Universe::side * .5f + .5f;
    float limit = float(radius) * sphereLimit;
    return dx * dx + dy * dy <= limit * limit;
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

std::shared_ptr<PlanetLibrary const> PlanetLibrary::BuiltIn() {
    static std::shared_ptr<PlanetLibrary const> result =
        std::make_shared<PlanetLibrary const>(PlanetLibrary::Build());
    return result;
}

PlanetAsset const* PlanetLibrary::Find(uint32_t id) const {
    auto it = std::lower_bound(assets.begin(), assets.end(), id,
        [](PlanetAsset const& asset, uint32_t value) { return asset.id < value; });
    return it != assets.end() && it->id == id ? &*it : nullptr;
}

uint32_t PlanetLibrary::Choose(uint64_t worldSeed, uint32_t bodyIndex, int radius, int type) const {
    int tier = TierForRadius(radius);
    uint32_t hash = MixLibrary(uint32_t(worldSeed) ^ uint32_t(worldSeed >> 32)
        ^ MixLibrary(bodyIndex * 0x9e3779b9u) ^ uint32_t(radius * 0x85ebca6bu)
        ^ uint32_t(type * 0xc2b2ae35u));
    std::vector<uint32_t> candidates;
    for (auto const& asset : assets)
        if (int(asset.tier) == tier && asset.recipe.type == type) candidates.push_back(asset.id);
    if (candidates.empty())
        for (auto const& asset : assets)
            if (int(asset.tier) == tier) candidates.push_back(asset.id);
    if (candidates.empty()) return 0;
    return candidates[hash % candidates.size()];
}

bool PlanetLibrary::HasTier(int tier) const {
    for (auto const& asset : assets)
        if (int(asset.tier) == tier) return true;
    return false;
}

PlanetLibrary PlanetLibrary::Filtered(uint64_t seed, std::array<float, tierCount> const& ratios) const {
    std::vector<bool> take(assets.size(), false);
    auto key = [&](size_t index, int tier) {
        uint64_t h = seed ^ (uint64_t(assets[index].id) * 0x9e3779b97f4a7c15ull)
                   ^ (uint64_t(uint32_t(tier)) << 56);
        h += 0x9e3779b97f4a7c15ull;
        h = (h ^ (h >> 30)) * 0xbf58476d1ce4e5b9ull;
        h = (h ^ (h >> 27)) * 0x94d049bb133111ebull;
        return h ^ (h >> 31);
    };
    for (int tier = 0; tier < tierCount; ++tier) {
        std::vector<size_t> candidates;
        for (size_t i = 0; i < assets.size(); ++i)
            if (int(assets[i].tier) == tier) candidates.push_back(i);
        if (candidates.empty()) continue;
        float ratio = std::clamp(ratios[tier], 0.f, 1.f);
        if (ratio <= 0.f) continue;
        size_t want = ratio >= 1.f ? candidates.size()
            : size_t(std::clamp<long long>(std::llround(double(candidates.size()) * ratio),
                                           1, static_cast<long long>(candidates.size())));
        if (want < candidates.size()) {
            std::sort(candidates.begin(), candidates.end(), [&](size_t a, size_t b) {
                auto ha = key(a, tier), hb = key(b, tier);
                if (ha != hb) return ha < hb;
                return assets[a].id < assets[b].id;
            });
            candidates.resize(want);
        }
        for (auto index : candidates) take[index] = true;
    }
    PlanetLibrary result;
    for (size_t i = 0; i < assets.size(); ++i)
        if (take[i]) result.AddAsset(assets[i]);
    return result;
}

std::shared_ptr<PlanetLibrary const> PlanetLibrary::FromRepository(PlanetRepository& repository,
                                                                   std::filesystem::path const& worldDirectory) {
    repository.Open(worldDirectory);
    auto result = std::make_shared<PlanetLibrary>();
    for (auto const& entry : repository.List()) {
        PlanetDesign design = repository.Load(entry.id);
        PlanetAsset asset;
        asset.id = uint32_t(entry.id);
        asset.tier = uint32_t(PlanetRepository::TierForRadius(design.recipe.radius));
        asset.recipe = design.recipe;
        design.Render(asset.cells);
        result->AddAsset(std::move(asset));
    }
    if (result->Assets().empty()) return BuiltIn();
    return result;
}

void PlanetDesign::Render(Universe::Cells& cells) const {
    recipe.Generate(cells);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            int i = Universe::Index(x, y);
            if (paint[i] != natural && recipe.ContainsCell(x, y)) cells[i] = Cell(paint[i]);
        }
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

std::vector<uint8_t> PlanetDesign::Encode() const {
    if (!recipe.Valid()) throw std::runtime_error("Invalid planet recipe");
    auto header = std::format("TS2PLANET 1 {} {} {} {} {}\n",
                              recipe.type, recipe.radius, recipe.seed, recipe.veins, recipe.caves);
    std::vector<uint8_t> bytes;
    bytes.reserve(header.size() + paint.size());
    bytes.insert(bytes.end(), header.begin(), header.end());
    bytes.insert(bytes.end(), paint.begin(), paint.end());
    return bytes;
}

PlanetDesign PlanetDesign::Decode(std::span<const uint8_t> bytes) {
    constexpr std::string_view magic = "TS2PLANET 1 ";
    if (bytes.size() < magic.size() + 2
        || std::string_view(reinterpret_cast<char const*>(bytes.data()), magic.size()) != magic)
        throw std::runtime_error("Invalid planet blueprint");
    PlanetDesign result;
    size_t pos = magic.size();
    int* fields[]{&result.recipe.type, &result.recipe.radius, &result.recipe.seed,
                  &result.recipe.veins, &result.recipe.caves};
    for (int i = 0; i < int(std::size(fields)); ++i) {
        if (pos >= bytes.size()) throw std::runtime_error("Invalid planet blueprint");
        auto begin = reinterpret_cast<char const*>(bytes.data()) + pos;
        auto end = reinterpret_cast<char const*>(bytes.data()) + bytes.size();
        auto [ptr, ec] = std::from_chars(begin, end, *fields[i]);
        if (ec != std::errc{} || ptr == begin) throw std::runtime_error("Invalid planet blueprint");
        pos = size_t(ptr - reinterpret_cast<char const*>(bytes.data()));
        if (i + 1 < int(std::size(fields))) {
            size_t before = pos;
            while (pos < bytes.size() && (bytes[pos] == ' ' || bytes[pos] == '\t')) ++pos;
            if (pos == before) throw std::runtime_error("Invalid planet blueprint");
        }
    }
    if (pos >= bytes.size() || bytes[pos] != '\n') throw std::runtime_error("Invalid planet blueprint");
    ++pos;
    if (!result.recipe.Valid() || bytes.size() - pos != result.paint.size())
        throw std::runtime_error("Invalid planet blueprint");
    std::memcpy(result.paint.data(), bytes.data() + pos, result.paint.size());
    if (!std::all_of(result.paint.begin(), result.paint.end(), [](uint8_t id) {
            return id == natural || id < terra::materialCount;
        })) throw std::runtime_error("Invalid planet blueprint");
    return result;
}

namespace {
void ClipPaintToSphere(PlanetDesign& design) {
    for (int y = 0; y < PlanetDesign::side; ++y)
        for (int x = 0; x < PlanetDesign::side; ++x) {
            int i = Universe::Index(x, y);
            if (design.paint[i] != PlanetDesign::natural && !design.recipe.ContainsCell(x, y))
                design.paint[i] = PlanetDesign::natural;
        }
}
} // namespace

void PlanetDocument::LoadDesign(PlanetDesign design) {
    ClipPaintToSphere(design);
    saved = std::move(design);
    history.assign(1, saved);
    cursor = 0;
    EndGesture();
}

void PlanetDocument::SaveWith(std::function<void(PlanetDesign const&)> const& writer) {
    EndGesture();
    writer(Current());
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
    if (!recipe.Valid() || recipe == Current().recipe) return;
    auto& design = Edit();
    design.recipe = recipe;
    if (design.recipe.radius != saved.recipe.radius) ClipPaintToSphere(design);
}

void PlanetDocument::ClearPaint(bool blank) {
    EndGesture();
    if (!blank) {
        if (!std::all_of(Current().paint.begin(), Current().paint.end(),
                         [](auto v) { return v == PlanetDesign::natural; }))
            std::fill_n(Edit().paint.begin(), Universe::side * Universe::side, PlanetDesign::natural);
    } else {
        auto recipe = Current().recipe;
        bool differs{};
        for (int y = 0; y < Universe::side && !differs; ++y)
            for (int x = 0; x < Universe::side; ++x) {
                uint8_t want = recipe.ContainsCell(x, y) ? uint8_t(vacuum) : PlanetDesign::natural;
                if (Current().paint[Universe::Index(x, y)] != want) {
                    differs = true;
                    break;
                }
            }
        if (differs) {
            auto& paint = Edit().paint;
            for (int y = 0; y < Universe::side; ++y)
                for (int x = 0; x < Universe::side; ++x)
                    paint[Universe::Index(x, y)] = recipe.ContainsCell(x, y)
                        ? uint8_t(vacuum) : PlanetDesign::natural;
        }
    }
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
