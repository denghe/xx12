#pragma once

#include "geometry.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace cake {

Vec3d CutCenter(Vec3d point);

struct Cut {
    Mesh remaining, bite;
};

// Owned by the modeling worker. Coordinates use a Y-up grid with X contiguous.
class Volume {
    static constexpr double step = 0.02;
    static constexpr double x0 = -1.86, y0 = -0.08;
    static constexpr int nx = 187, ny = 89;
    static constexpr int stride = nx * ny;
    static constexpr int count = stride * nx;

    // Diffusion uses every third sample along each axis of the distance field.
    static constexpr int fluxSpacing = 3;
    static constexpr int fluxWidth = 1 + (nx - 1) / fluxSpacing;
    static constexpr int fluxHeight = 1 + (ny - 1) / fluxSpacing;
    static constexpr int fluxStride = fluxWidth * fluxHeight;
    static constexpr int fluxCount = fluxStride * fluxWidth;
    static constexpr int neighborOffsets[] = {1, -1, fluxWidth, -fluxWidth, fluxStride, -fluxStride};

    struct Edit {
        int index;
        float value;
    };

    // Mold and caramel distances stay fixed. Carving stages a bite and changes to the solid separately.
    std::vector<float> mold, film;
    std::vector<float> solid, scratch;
    std::vector<Edit> edits;

    using LightBands = std::array<float, 3>;
    std::vector<LightBands> flux, incident, weight;
    std::vector<uint8_t> inside;
    std::vector<int> interior;
    using EdgeIndices = std::array<int, 3>; // Outgoing X, Y and Z edges at one grid point.
    std::vector<EdgeIndices> edgeCache;

    void SolveDiffusion(std::vector<float> const& field);
    void CollectInteriorCells(std::vector<float> const& field);
    std::array<double, 3> BoundaryLight(std::vector<float> const& field, int cell) const;
    void InitializeBoundaryLighting(std::vector<float> const& field);
    void IterateDiffusion();
    void ExtendBoundaryFlux();
    Vec3d ReadFlux(Vec3d gridPosition) const;

    int AddEdgeVertex(Mesh& mesh, std::vector<float> const& field, int start, int axis, Vec3d gridStart) const;
    Mesh BuildMesh(std::vector<float> const& field);

public:
    Volume();
    Mesh Initial();

    void Reset() { solid = mold; }

    std::optional<Cut> Carve(Vec3d point, Vec3d along);
};

} // namespace cake
