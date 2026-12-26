#pragma once

#include "geometry.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace cake {

Vec3d CutCenter(Vec3d p);
struct Cut {
    Mesh remaining, piece;
};

// Owned by the modeling worker. Coordinates use a Y-up grid with X contiguous.
class Volume {
    static constexpr double step = .02, x0 = -1.86, y0 = -.08;
    static constexpr int nx = 187, ny = 89, stride = nx * ny, count = stride * nx;
    // Diffusion uses every third sample along each axis of the distance field.
    static constexpr int fluxSpacing = 3;
    static constexpr int fluxWidth = 1 + (nx - 1) / fluxSpacing, fluxHeight = 1 + (ny - 1) / fluxSpacing;
    static constexpr int fluxStride = fluxWidth * fluxHeight, fluxCount = fluxStride * fluxWidth;

    std::vector<float> mold, film, solid, scratch;
    struct Edit {
        int index;
        float value;
    };
    std::vector<Edit> edits;
    std::vector<float> flux, incident, weight;
    std::vector<int> interior, edgeCache;
    std::vector<uint8_t> inside;

    void SolveDiffusion(std::vector<float> const& field);
    Vec3d ReadFlux(Vec3d p) const;
    Mesh BuildMesh(std::vector<float> const& field);

  public:
    Volume();
    Mesh Initial();
    void Reset() { solid = mold; }
    std::optional<Cut> Carve(Vec3d p, Vec3d along);
};

} // namespace cake
