#pragma once
#include "tiles.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <vector>

namespace terraex {

struct Terrain {
    static constexpr int side = 32, cols = 8, width = side*cols;
    static constexpr xx::XYi landing{187,120};
    struct Chunk {
        std::array<Tile,side*side> cells{};
        std::bitset<side*side> dirty;
        uint64_t revision{};
    };
    std::vector<Chunk> chunks = std::vector<Chunk>(cols*cols);
    static constexpr bool Inside(int x, int y) { return unsigned(x) < width && unsigned(y) < width; }
    static constexpr int Id(int x, int y) { return y/side*cols + x/side; }
    static constexpr int Index(int x, int y) { return y%side*side + x%side; }
    Tile const& Get(int x, int y) const { return chunks[Id(x,y)].cells[Index(x,y)]; }
    bool Solid(int x, int y) const { return Inside(x,y) && Get(x,y).Solid(); }
    void Generate();
    void Set(int x, int y, Material type);
    bool Damage(int x, int y, int amount); // true only on the breaking hit
    int Refresh(); // finish one batch before the next geometric query
    uint8_t Mask(int x, int y) const;

    // A circle visits each candidate once, even on a chunk boundary.
    template<class F> void Contacts(xx::XY center, float radius, F&& visit) const {
        int x0 = std::max(0,int(std::ceil(center.x-radius))-1);
        int y0 = std::max(0,int(std::ceil(center.y-radius))-1);
        int x1 = std::min(width-1,int(std::floor(center.x+radius)));
        int y1 = std::min(width-1,int(std::floor(center.y+radius)));
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            auto& tile = Get(x,y);
            Contact hit;
            if (tile.Solid() && shapes[tile.mask].Intersect(center-xx::XY{x,y},radius,hit)) {
                hit.point += xx::XY{x,y};
                visit(x,y,hit);
            }
        }
    }

private:
    std::vector<xx::XYi> pending;
    void RefreshCell(int x, int y);
    void Mark(int x, int y);
};

} // namespace terraex
