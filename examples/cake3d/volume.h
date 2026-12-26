#pragma once
#include "geometry.h"

namespace cake {
Vec cutCenter(Vec p);
struct Cut {
    Mesh remaining, piece;
};

// Owned by the modeling worker. Coordinates use a Y-up grid with X contiguous.
class Volume {
    static constexpr double step = .02, x0 = -1.86, y0 = -.08;
    static constexpr int nx = 187, ny = 89, stride = nx * ny, count = stride * nx;
    static constexpr int g = 3, gn = 1 + (nx - 1) / g, gy = 1 + (ny - 1) / g, gs = gn * gy, nc = gs * gn;
    std::vector<float> mold, film, solid, scratch;
    struct Edit {
        int index;
        float value;
    };
    std::vector<Edit> edits;
    std::vector<float> flux, incident, weight;
    std::vector<int> interior, edgeCache;
    std::vector<uint8_t> inside;
    void scatter(std::vector<float> const& field);
    Vec readFlux(Vec p) const;
    Mesh meshField(std::vector<float> const& field);

  public:
    Volume();
    Mesh initial();
    void reset() { solid = mold; }
    std::optional<Cut> carve(Vec p, Vec along);
};
} // namespace cake
