#include "volume.h"
#include "tables.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace cake {
using std::max;
using std::min;

namespace {
double SmoothMax(double a, double b, double k) {
    double v = max(0.0, k - std::abs(a - b));
    return max(a, b) + v * v * 0.25 / k;
}

struct CaramelRun {
    double angle, length, width;
};

double CaramelRunDistance(double angle, double y, double hem) {
    constexpr CaramelRun runs[] = {
        {-2.78, 0.11, 0.051},   {-2.38, 0.36, 0.082},   {-1.85, 0.21, 0.12},   {-1.57, 0.41, 0.08},
        {-1.26, 0.18, 0.068},   {-0.939, 0.50, 0.067},  {-0.91, 0.13, 0.12},   {-0.60, 0.24, 0.057},
        {-0.505, 0.175, 0.066}, {-0.264, 0.043, 0.061}, {0.132, 0.746, 0.072}, {0.17, 0.104, 0.120},
        {0.48, 0.325, 0.068},   {0.73, 0.09, 0.066},    {1.055, 0.46, 0.087},  {1.35, 0.15, 0.095},
        {1.72, 0.85, 0.072},    {2.12, 0.32, 0.096},    {2.58, 0.19, 0.058},   {2.85, 0.47, 0.094}};

    double distance = hem - y;
    for (auto const& run : runs) {
        double angleDelta = angle - run.angle;
        if (std::abs(angleDelta) > 0.45) {
            continue;
        }
        double t = Clamp((hem - y) / run.length);
        double radius = run.width
                        * (0.72 + 0.22 * cos(6.2 * t) + 0.65 * Square(Square(1 - t)) * (1 - t)
                           + 0.185 * exp(-Square(t - 0.976) * 61));
        double dx = (angleDelta - 0.014 * sin(run.angle * 17 + t * 4) * t + 0.018 * t * cos(run.angle * 5)) * 1.46;
        double dy = max(0.0, hem - run.length - y);
        distance = -SmoothMax(-distance, radius - sqrt(dx * dx + dy * dy), 0.056);
    }
    return distance;
}
} // namespace

Volume::Volume()
    : mold(count), film(count), solid(count), scratch(count), flux(fluxCount), incident(fluxCount),
      weight(fluxCount), inside(fluxCount), edgeCache(2 * stride) {
    interior.reserve(fluxCount);
}

Mesh Volume::Initial() {
    for (int k = 0; k < nx; ++k) {
        for (int i = 0; i < nx; ++i) {
            double x = x0 + i * step, z = x0 + k * step;
            double angle = atan2(x, z);
            double radius = sqrt(x * x + z * z);
            double flute = cos(14 * angle + 0.07 + sin(3 * angle) * 0.04);
            double fluteOffset = 0.083 * flute - 0.019 * cos(28 * angle + 0.14) + 0.006 * sin(6 * angle);
            double top = puddingHeight + 0.0037 * sin(x * 5 + z * 4) * cos(z * 6) + 0.0023 * sin(x * 9 + z * 11)
                         + 0.002 * sin(z * 16 + x * 5);
            double hem = 1.468 + 0.021 * sin(angle * 14 + 3.6) + 0.028 * sin(angle * 5)
                         + 0.02 * sin(8 * angle - 1.2) + 0.008 * sin(33 * angle);
            double delta = 0.002 * sin(x * 14 + z * 22);
            for (int j = 0, index = i + k * stride; j < ny; ++j, index += nx) {
                if (radius > 1.80) {
                    mold[index] = 0.05f;
                    continue;
                }
                double y = y0 + j * step;
                double heightRatio = y / puddingHeight;
                double caramelDistance = radius < 1.15 ? hem - y : CaramelRunDistance(angle, y, hem);
                double bulge = 0.016 * SmoothStep(0.017, -0.023, caramelDistance)
                               + 0.013 * SmoothStep(0, -0.074, caramelDistance);
                double side = radius
                              - (1.648 - 0.266 * heightRatio + fluteOffset * (1.025 - heightRatio * 0.13)
                                 + 0.009 * sin(y * 3 + 3 * angle) + delta * sin(y * 9) + bulge);
                double base = 0.012 - y;
                double wall = SmoothMax(side, base, 0.135);
                double edge = SmoothMax(y - top, wall, 0.208);
                double distance = SmoothMax(edge, base, 0.036);
                mold[index] = float(distance);
                film[index] = float(min(max(caramelDistance, -distance - 0.040), top - y - 0.036));
            }
        }
    }
    Reset();
    return BuildMesh(solid);
}

// Finite-volume diffusion with a different transport length in each color band.
// Each sweep reads earlier cells' rounded results. Accumulate in double and store each update as float.
void Volume::SolveDiffusion(std::vector<float> const& field) {
    CollectInteriorCells(field);
    InitializeBoundaryLighting(field);
    IterateDiffusion();
    ExtendBoundaryFlux();
}

void Volume::CollectInteriorCells(std::vector<float> const& field) {
    std::fill(flux.begin(), flux.end(), LightBands{});
    std::fill(inside.begin(), inside.end(), 0);
    interior.clear();
    for (int k = 1; k < fluxWidth - 1; ++k) {
        for (int j = 1; j < fluxHeight - 1; ++j) {
            for (int i = 1; i < fluxWidth - 1; ++i) {
                if (field[fluxSpacing * (k * stride + j * nx + i)] > 0.017) {
                    continue;
                }
                int cell = k * fluxStride + j * fluxWidth + i;
                inside[cell] = 1;
                interior.push_back(cell);
            }
        }
    }
}

std::array<double, 3> Volume::BoundaryLight(std::vector<float> const& field, int cell) const {
    // Map this coarse cell back to the full-resolution distance field.
    int i = cell % fluxWidth;
    int j = (cell % fluxStride) / fluxWidth;
    int k = cell / fluxStride;
    int index = fluxSpacing * (k * stride + j * nx + i);
    double x = i * fluxSpacing * step + x0;
    double y = j * fluxSpacing * step + y0;
    double z = k * fluxSpacing * step + x0;

    auto gradient = [&](int offset) { return double(field[index + 2 * offset]) - field[index - 2 * offset]; };
    Vec3d normal{gradient(1), gradient(nx), gradient(stride)};
    normal = normal * (1 / sqrt(normal.Dot(normal) + 1e-8));
    double key = max(0.0, normal.Dot({-0.807, 0.54, -0.244}));
    double soft = max(0.0, normal.Dot({0.46, 0.52, 0.72}));
    double fill = max(0.0, normal.Dot({0.75, 0.42, -0.51}));
    double base = 0.21 + 0.15 * normal.y + 0.10 * max(0.0, -normal.y);

    // March toward the key light only on surfaces exposed by a cut.
    double visibility = 1;
    if (mold[index] < -0.048) {
        // At a half-cell boundary choose the higher index, including for negative offsets.
        auto nearest = [](double x) { return int(floor(x + 0.5)); };
        for (int sample = 1; sample <= 6; ++sample) {
            if (y + 0.056 * sample > 0.04 + puddingHeight) {
                break;
            }
            int sampleIndex = index + nearest(normal.x * 3 - 4.1 * sample)
                              + nearest(normal.y * 3 + 2.8 * sample) * nx
                              + nearest(normal.z * 3 - 1.2 * sample) * stride;
            if (sampleIndex >= 0 && sampleIndex < count && field[sampleIndex] < -0.025) {
                visibility = 0.13;
                break;
            }
        }
    }

    double occlusion = (0.57 + 0.43 * SmoothStep(0, 0.38, y)) * (0.96 + 0.04 * cos(14 * atan2(x, z)))
                       * (0.89 + 0.11 * SmoothStep(-0.24, -0.04, mold[index]));
    double skin = SmoothStep(0.03, -0.045, film[index]);
    double honey = 1 - 0.30 * skin;
    double transmission = 1 - 0.84 * skin;
    double radiance = key * 1.51 * visibility + soft * 0.235 + base;

    return {
        occlusion * (radiance + fill * 0.82 + 0.16) * honey,
        occlusion * (radiance * 0.955 + fill * 0.55 + 0.11) * (0.33 * honey + 0.67 * transmission),
        occlusion * (radiance * 0.89 + fill * 0.3 + 0.05) * transmission,
    };
}

void Volume::InitializeBoundaryLighting(std::vector<float> const& field) {
    constexpr double diffusionLength[] = {0.187, 0.118, 0.070};
    for (int cell : interior) {
        int exposedFaces = 6;
        for (int offset : neighborOffsets) {
            exposedFaces -= inside[cell + offset];
        }

        std::array<double, 3> light{};
        if (exposedFaces > 0) {
            light = BoundaryLight(field, cell);
        }
        for (size_t band = 0; band < light.size(); ++band) {
            double ratio = fluxSpacing * step / diffusionLength[band];
            double boundaryWeight = 0.84 * ratio;
            weight[cell][band] = float(1 / (6 - exposedFaces + exposedFaces * boundaryWeight + ratio * ratio));
            incident[cell][band] = float(light[band] * exposedFaces * boundaryWeight);
            flux[cell][band] = float(light[band] * 0.5);
        }
    }
}

void Volume::IterateDiffusion() {
    for (int iteration = 0; iteration < 22; ++iteration) {
        for (int cell : interior) {
            auto& bands = flux[cell];
            for (size_t band = 0; band < bands.size(); ++band) {
                double neighborSum = 0;
                for (int offset : neighborOffsets) {
                    neighborSum += flux[cell + offset][band];
                }
                double target = (neighborSum + incident[cell][band]) * weight[cell][band];
                bands[band] = float(bands[band] + 1.24 * (target - bands[band]));
            }
        }
    }
}

// Extend irradiance one cell beyond the interface for trilinear sampling.
void Volume::ExtendBoundaryFlux() {
    constexpr int margin = fluxStride + fluxWidth + 1;
    for (int cell = margin; cell < fluxCount - margin; ++cell) {
        if (inside[cell] != 0) {
            continue;
        }
        Vec3d sum{};
        int neighbors = 0;
        for (int offset : neighborOffsets) {
            int neighbor = cell + offset;
            if (inside[neighbor] == 0) {
                continue;
            }
            auto [red, green, blue] = flux[neighbor];
            sum += Vec3d{red, green, blue};
            ++neighbors;
        }
        if (neighbors == 0) {
            continue;
        }
        flux[cell] = {float(sum.x / neighbors), float(sum.y / neighbors), float(sum.z / neighbors)};
    }
}

Vec3d Volume::ReadFlux(Vec3d gridPosition) const {
    gridPosition = gridPosition * (1.0 / fluxSpacing);
    int i = int(gridPosition.x);
    int j = int(gridPosition.y);
    int k = int(gridPosition.z);
    double tx = gridPosition.x - i;
    double ty = gridPosition.y - j;
    double tz = gridPosition.z - k;
    auto at = [&](int cell) {
        auto [red, green, blue] = flux[cell];
        return Vec3d{red, green, blue};
    };
    auto plane = [&](int cell) {
        return Lerp(Lerp(at(cell), at(cell + 1), tx), Lerp(at(cell + fluxWidth), at(cell + fluxWidth + 1), tx), ty);
    };
    int cell = i + j * fluxWidth + k * fluxStride;
    return Lerp(plane(cell), plane(cell + fluxStride), tz);
}

int Volume::AddEdgeVertex(Mesh& mesh, std::vector<float> const& field, int start, int axis, Vec3d gridStart) const {
    constexpr int shifts[] = {1, nx, stride};
    constexpr Vec3d axes[] = {{1, 0, 0}, worldUp, {0, 0, 1}};
    int end = start + shifts[axis];
    double t = field[start] / (double(field[start]) - field[end]);
    Vec3d gridPosition = gridStart + axes[axis] * t;
    auto gradient = [&](int offset) {
        return (1 - t) * (double(field[start + offset]) - field[start - offset])
               + t * (double(field[end + offset]) - field[end - offset]);
    };
    Vec3d normal{gradient(1), gradient(nx), gradient(stride)};
    normal = normal * (1 / sqrt(normal.Dot(normal) + 1e-12));

    int vertexIndex = int(mesh.vertices.size());
    double depth = -(mold[start] * (1 - t) + mold[end] * t);
    double caramelDistance = film[start] * (1 - t) + film[end] * t;
    Vec3d position = Vec3d{x0, y0, x0} + gridPosition * step;
    Vec3d light = ReadFlux(gridPosition - normal * 0.10);
    mesh.vertices.push_back(Vertex::Pudding(position, normal, caramelDistance, depth, light));
    return vertexIndex;
}

Mesh Volume::BuildMesh(std::vector<float> const& field) {
    // Edges start at the lower endpoint along their axis, even across adjacent cubes.
    struct Edge {
        int corner, axis;
    };

    constexpr Edge edges[] = {
        {0, 0}, {1, 1}, {3, 0}, {0, 1}, {4, 0}, {5, 1}, {7, 0}, {4, 1}, {0, 2}, {1, 2}, {2, 2}, {3, 2},
    };
    constexpr int cornerOffset[] = {0, 1, 1 + nx, nx, stride, stride + 1, stride + nx + 1, stride + nx};
    constexpr Vec3d cornerPosition[] = {{},        {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                                        {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};

    SolveDiffusion(field);
    Mesh mesh;
    mesh.vertices.reserve(&field == &solid ? 110000 : 12000);
    mesh.indices.reserve(mesh.vertices.capacity() * 6);
    uint32_t edgeVertices[12]{};
    // Only two Z slices are needed to share marching-cubes edge vertices.
    constexpr EdgeIndices emptyEdges{-1, -1, -1};
    std::fill(edgeCache.begin(), edgeCache.end(), emptyEdges);
    for (int k = 1; k < nx - 2; ++k) {
        std::fill_n(edgeCache.begin() + ((k + 1) % 2) * stride, stride, emptyEdges);
        for (int j = 1; j < ny - 2; ++j) {
            for (int i = 1, cellIndex = 1 + j * nx + k * stride; i < nx - 2; ++i, ++cellIndex) {
                int cubeCase = 0;
                for (int corner = 0; corner < 8; ++corner) {
                    cubeCase |= int(field[cellIndex + cornerOffset[corner]] < 0) << corner;
                }
                int edgeMask = tables::edgeTable[cubeCase];
                if (edgeMask == 0) {
                    continue;
                }

                for (int edge = 0; edge < 12; ++edge) {
                    if ((edgeMask & (1 << edge)) == 0) {
                        continue;
                    }
                    auto [corner, axis] = edges[edge];
                    int start = cellIndex + cornerOffset[corner];
                    int& vertexIndex = edgeCache[start % (2 * stride)][axis];
                    if (vertexIndex < 0) {
                        Vec3d cellOrigin{double(i), double(j), double(k)};
                        vertexIndex = AddEdgeVertex(mesh, field, start, axis, cellOrigin + cornerPosition[corner]);
                    }
                    edgeVertices[edge] = vertexIndex;
                }
                auto triangle = tables::triTable + cubeCase * 16;
                for (; *triangle != -1; triangle += 3) {
                    mesh.indices.push_back(edgeVertices[triangle[0]]);
                    mesh.indices.push_back(edgeVertices[triangle[2]]);
                    mesh.indices.push_back(edgeVertices[triangle[1]]);
                }
            }
        }
    }
    mesh.BuildPickBounds();
    return mesh;
}

Vec3d CutCenter(Vec3d point) {
    if (std::hypot(point.x, point.z) > 1.18) {
        point.x *= 0.927;
        point.z *= 0.927;
    }
    point.y = Clamp(point.y + 0.02, 0.26, puddingHeight - 0.055);
    return point;
}

std::optional<Cut> Volume::Carve(Vec3d point, Vec3d along) {
    auto [cx, cy, cz] = CutCenter(point);
    constexpr double rx = 0.55, ry = 0.51, rz = 0.428;
    std::fill(scratch.begin(), scratch.end(), 0.75f);

    // The cutter extends up to the top of the grid, but has a bounded footprint in X and Z.
    auto first = [](double center, double origin) { return max(1, int(floor((center - 0.74 - origin) / step))); };
    auto last = [](double center) { return min(nx - 2, int(ceil((center + 0.74 - x0) / step))); };
    int minX = first(cx, x0), maxX = last(cx);
    int minY = first(cy, y0);
    int minZ = first(cz, x0), maxZ = last(cz);
    double opening = SmoothStep(0.62, 1.02, cy);

    // Keep the volume unchanged until the cut has passed the minimum-size test.
    // This also preserves the worker's state when a repeated scoop is rejected.
    edits.clear();
    int cutSamples = 0;
    for (int k = minZ; k <= maxZ; ++k) {
        for (int i = minX; i <= maxX; ++i) {
            double x = x0 + i * step - cx;
            double z = x0 + k * step - cz;
            double localX = (x * along.x + z * along.z) / rx;
            double localZ = (z * along.x - x * along.z) / rz;
            for (int j = minY, index = i + k * stride + j * nx; j <= ny - 2; ++j, index += nx) {
                double y = y0 + j * step - cy;
                double localY = (y - 0.069 * localX) / ry;
                double flare = opening * SmoothStep(-0.15, 0.96, localY);
                if (localY > 0) {
                    localY *= 1 - 0.755 * opening;
                }
                double tear = 0.0039 * sin(x * 41 + z * 21) * sin(y * 37 - z * 27)
                              + 0.006 * sin(z * 25 + x * 13 + y * 11) * sin(x * 23 - y * 15);
                double cutX = localX * (1 - 0.031 * flare) - 0.093 * flare;
                double cutZ = localZ * (1.0 + 0.045 * flare);
                double cutter = (sqrt(cutX * cutX + cutZ * cutZ + localY * localY) - 1) * rz + tear;
                if (cutter > 0.14) {
                    continue;
                }
                double previous = solid[index];
                scratch[index] = float(SmoothMax(previous, cutter, 0.027));
                float next = float(SmoothMax(previous, -cutter, 0.032));
                if (next != solid[index]) {
                    edits.push_back({index, next});
                }
                if (scratch[index] < 0) {
                    ++cutSamples;
                }
            }
        }
    }
    if (cutSamples < 15) {
        return {};
    }
    Mesh bite = BuildMesh(scratch);
    for (auto [index, value] : edits) {
        solid[index] = value;
    }
    return Cut{BuildMesh(solid), std::move(bite)};
}
} // namespace cake
