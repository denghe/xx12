#include "terrain.h"
#include <string_view>

namespace terraex {
namespace {
using enum Material;

// The landing tunnel straddles two chunk boundaries. Only occupancy is authored:
// the upper ledge at row 5 produces masks 6,14,14,14,12 automatically.
constexpr std::string_view tunnel[]{
    "##################..",
    "################....",
    "##############.....",
    "############......",
    "###########.......",
    "##########...#####.",
    "########....#######.",
    "#######....########.",
    "######....#########.",
    "#####....###..####.",
    "####....####...##.",
    "####....#####...#.",
    "#####..#######....",
    "###############..",
    "################..",
    "##################."
};

Material Stratum(int x, int y) {
    int a = x - Terrain::landing.x, b = y - Terrain::landing.y;
    if (a >= 0 && unsigned(b) < std::size(tunnel)) {
        if (unsigned(a) >= tunnel[b].size()) return Space;
        if (tunnel[b][a] == '.') return Cave;
        if ((a == 3 && b == 5) || (a == 4 && b == 4) || (a == 3 && b == 4)) return Crystal;
        if ((a == 14 || a == 15) && b == 7) return Gold;
        if ((a == 8 || a == 9) && b == 13) return Iron;
        return Rock;
    }
    float dx = float(x - 104), dy = float(y - 128);
    float r = std::sqrt(dx * dx + dy * dy);
    if (r < 9) return Bedrock;
    if (r > 103 + 1.4f * std::sin(y * .22f) + 1.8f * std::cos(x * .19f)) return Space;
    // Long intersecting fissures, with smaller mineral seams in between.
    float u = x + 4 * std::sin(y * .17f), v = y + 3 * std::cos(x * .13f);
    if (std::abs(std::sin(u * .17f) + std::cos(v * .21f)) < .22f) return Cave;
    float vein = std::sin(u * .74f + v * .42f) + std::cos(v * .83f - u * .29f);
    if (vein < -1.78f) return Iron;
    if (vein > 1.83f) return std::sin(x * .23f - y * .16f) > 0 ? Gold : Crystal;
    return Rock;
}
} // namespace

uint8_t Terrain::Mask(int x, int y) const {
    return uint8_t(Solid(x, y - 1) * Up | Solid(x + 1, y) * Right | Solid(x, y + 1) * Down | Solid(x - 1, y) * Left);
}

void Terrain::Generate() {
    pending.clear();
    for (auto& c : chunks) {
        c.dirty.reset();
        ++c.revision;
    }
    for (int y = 0; y < width; ++y) for (int x = 0; x < width; ++x) {
        auto m = Stratum(x, y);
        auto variation = unsigned(x * 331 + y * 419 + x * y * 137) % 32;
        Tile tile{};
        tile.type = m;
        tile.light = uint8_t(115 + variation);
        tile.circles = m >= Rock ? AllCircles : 0;
        chunks[Id(x, y)].cells[Index(x, y)] = tile;
    }
    for (int y = 0; y < width; ++y) for (int x = 0; x < width; ++x) RefreshCell(x, y);
}

void Terrain::RefreshCell(int x, int y) {
    auto& t = chunks[Id(x, y)].cells[Index(x, y)];
    t.mask = t.Solid() ? Mask(x, y) : 0;
    auto ground = [&](int a, int b) { return Inside(a, b) && Get(a, b).type != Space; };
    t.backdrop = ground(x, y - 1) * Up | ground(x + 1, y) * Right | ground(x, y + 1) * Down | ground(x - 1, y) * Left;
}

void Terrain::Mark(int x, int y) {
    if (!Inside(x, y)) return;
    auto& bits = chunks[Id(x, y)].dirty;
    if (bits.test(Index(x, y))) return;
    bits.set(Index(x, y));
    pending.emplace_back(x, y);
}

void Terrain::Set(int x, int y, Material type) {
    if (!Inside(x, y)) return;
    auto& chunk = chunks[Id(x, y)];
    auto& t = chunk.cells[Index(x, y)];
    bool occupied = t.Solid(), outside = t.type == Space;
    t.type = type;
    t.damage = {};
    t.circles = type >= Rock ? AllCircles : 0;
    ++chunk.revision;
    if (t.Solid() == occupied && outside == (type == Space)) return;
    Mark(x, y);
    Mark(x - 1, y); Mark(x + 1, y);
    Mark(x, y - 1); Mark(x, y + 1);
}

int Terrain::Damage(int x, int y, int amount, int zone) {
    if (!Solid(x, y) || amount <= 0 || zone < 1 || zone > 9) return 0;
    auto& chunk = chunks[Id(x, y)];
    auto& tile = chunk.cells[Index(x, y)];
    if (tile.type == Bedrock) return 0;
    uint16_t bit = CircleBit(zone);
    if (!(tile.circles & bit)) return 0;
    int health = int(MaxHealth(tile.type)) - tile.damage[zone - 1];
    if (amount < health) {
        tile.damage[zone - 1] += uint8_t(amount);
        return 0;
    }
    if (tile.circles == bit) {
        // Set() observes the solid-to-cave transition while the last circle is still present.
        Set(x, y, Cave);
        return DamageBroke | DamageCleared;
    }
    tile.circles &= uint16_t(~bit);
    tile.damage[zone - 1] = 0;
    ++chunk.revision;
    return DamageBroke;
}

int Terrain::Refresh() {
    int changed = int(pending.size());
    for (auto [x, y] : pending) {
        RefreshCell(x, y);
        auto& chunk = chunks[Id(x, y)];
        chunk.dirty.reset(Index(x, y));
        ++chunk.revision;
    }
    pending.clear();
    return changed;
}

} // namespace terraex
