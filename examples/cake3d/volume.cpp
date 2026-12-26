#include "volume.h"
#include "tables.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace cake {
using std::max;
using std::min;

namespace {
float SmoothMax(float a, float b, float k) {
    float v = max(0.0f, k - std::abs(a - b));
    return max(a, b) + v * v * 0.25f / k;
}

struct CaramelRun {
    float angle, length, width;
};

float CaramelRunDistance(float angle, float y, float hem) {
    constexpr CaramelRun runs[] = {
        {-2.78f, 0.11f, 0.051f},   {-2.38f, 0.36f, 0.082f},   {-1.85f, 0.21f, 0.12f},   {-1.57f, 0.41f, 0.08f},
        {-1.26f, 0.18f, 0.068f},   {-0.939f, 0.50f, 0.067f},  {-0.91f, 0.13f, 0.12f},   {-0.60f, 0.24f, 0.057f},
        {-0.505f, 0.175f, 0.066f}, {-0.264f, 0.043f, 0.061f}, {0.132f, 0.746f, 0.072f}, {0.17f, 0.104f, 0.120f},
        {0.48f, 0.325f, 0.068f},   {0.73f, 0.09f, 0.066f},    {1.055f, 0.46f, 0.087f},  {1.35f, 0.15f, 0.095f},
        {1.72f, 0.85f, 0.072f},    {2.12f, 0.32f, 0.096f},    {2.58f, 0.19f, 0.058f},   {2.85f, 0.47f, 0.094f}};

    float distance = hem - y;
    for (auto const& run : runs) {
        float angleDelta = angle - run.angle;
        if (std::abs(angleDelta) > 0.45f) {
            continue;
        }
        float t = Clamp((hem - y) / run.length);
        float radius = run.width
                       * (0.72f + 0.22f * std::cos(6.2f * t) + 0.65f * Square(Square(1 - t)) * (1 - t)
                          + 0.185f * std::exp(-Square(t - 0.976f) * 61));
        float dx =
            (angleDelta - 0.014f * std::sin(run.angle * 17 + t * 4) * t + 0.018f * t * std::cos(run.angle * 5))
            * 1.46f;
        float dy = max(0.0f, hem - run.length - y);
        distance = -SmoothMax(-distance, radius - std::sqrt(dx * dx + dy * dy), 0.056f);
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
            float x = x0 + i * step, z = x0 + k * step;
            float angle = std::atan2(x, z);
            float radius = std::sqrt(x * x + z * z);
            float flute = std::cos(14 * angle + 0.07f + std::sin(3 * angle) * 0.04f);
            float fluteOffset =
                0.083f * flute - 0.019f * std::cos(28 * angle + 0.14f) + 0.006f * std::sin(6 * angle);
            float top = puddingHeight + 0.0037f * std::sin(x * 5 + z * 4) * std::cos(z * 6)
                        + 0.0023f * std::sin(x * 9 + z * 11) + 0.002f * std::sin(z * 16 + x * 5);
            float hem = 1.468f + 0.021f * std::sin(angle * 14 + 3.6f) + 0.028f * std::sin(angle * 5)
                        + 0.02f * std::sin(8 * angle - 1.2f) + 0.008f * std::sin(33 * angle);
            float delta = 0.002f * std::sin(x * 14 + z * 22);
            for (int j = 0, index = i + k * stride; j < ny; ++j, index += nx) {
                if (radius > 1.80f) {
                    mold[index] = 0.05f;
                    continue;
                }
                float y = y0 + j * step;
                float heightRatio = y / puddingHeight;
                float caramelDistance = radius < 1.15f ? hem - y : CaramelRunDistance(angle, y, hem);
                float bulge = 0.016f * SmoothStep(0.017f, -0.023f, caramelDistance)
                              + 0.013f * SmoothStep(0, -0.074f, caramelDistance);
                float side = radius
                             - (1.648f - 0.266f * heightRatio + fluteOffset * (1.025f - heightRatio * 0.13f)
                                + 0.009f * std::sin(y * 3 + 3 * angle) + delta * std::sin(y * 9) + bulge);
                float base = 0.012f - y;
                float wall = SmoothMax(side, base, 0.135f);
                float edge = SmoothMax(y - top, wall, 0.208f);
                float distance = SmoothMax(edge, base, 0.036f);
                mold[index] = distance;
                film[index] = min(max(caramelDistance, -distance - 0.040f), top - y - 0.036f);
            }
        }
    }
    Reset();
    return BuildMesh(solid);
}

// Finite-volume diffusion with a different transport length in each color band.
// Each sweep reads its earlier updates in a fixed order.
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
                if (field[fluxSpacing * (k * stride + j * nx + i)] > 0.017f) {
                    continue;
                }
                int cell = k * fluxStride + j * fluxWidth + i;
                inside[cell] = 1;
                interior.push_back(cell);
            }
        }
    }
}

Volume::LightBands Volume::BoundaryLight(std::vector<float> const& field, int cell) const {
    // Map this coarse cell back to the full-resolution distance field.
    int i = cell % fluxWidth;
    int j = (cell % fluxStride) / fluxWidth;
    int k = cell / fluxStride;
    int index = fluxSpacing * (k * stride + j * nx + i);
    float x = i * fluxSpacing * step + x0;
    float y = j * fluxSpacing * step + y0;
    float z = k * fluxSpacing * step + x0;

    auto gradient = [&](int offset) { return field[index + 2 * offset] - field[index - 2 * offset]; };
    Float3 normal{gradient(1), gradient(nx), gradient(stride)};
    normal = normal * (1 / std::sqrt(xx::LengthSquared3(normal) + 1e-8f));
    float key = max(0.0f, xx::Dot3(normal, {-0.807f, 0.54f, -0.244f}));
    float soft = max(0.0f, xx::Dot3(normal, {0.46f, 0.52f, 0.72f}));
    float fill = max(0.0f, xx::Dot3(normal, {0.75f, 0.42f, -0.51f}));
    float base = 0.21f + 0.15f * normal.y + 0.10f * max(0.0f, -normal.y);

    // March toward the key light only on surfaces exposed by a cut.
    float visibility = 1;
    if (mold[index] < -0.048f) {
        // At a half-cell boundary choose the higher index, including for negative offsets.
        auto nearest = [](float x) { return int(std::floor(x + 0.5f)); };
        for (int sample = 1; sample <= 6; ++sample) {
            if (y + 0.056f * sample > 0.04f + puddingHeight) {
                break;
            }
            int sampleIndex = index + nearest(normal.x * 3 - 4.1f * sample)
                              + nearest(normal.y * 3 + 2.8f * sample) * nx
                              + nearest(normal.z * 3 - 1.2f * sample) * stride;
            if (sampleIndex >= 0 && sampleIndex < count && field[sampleIndex] < -0.025f) {
                visibility = 0.13f;
                break;
            }
        }
    }

    float occlusion = (0.57f + 0.43f * SmoothStep(0, 0.38f, y)) * (0.96f + 0.04f * std::cos(14 * std::atan2(x, z)))
                      * (0.89f + 0.11f * SmoothStep(-0.24f, -0.04f, mold[index]));
    float skin = SmoothStep(0.03f, -0.045f, film[index]);
    float honey = 1 - 0.30f * skin;
    float transmission = 1 - 0.84f * skin;
    float radiance = key * 1.51f * visibility + soft * 0.235f + base;

    return {
        occlusion * (radiance + fill * 0.82f + 0.16f) * honey,
        occlusion * (radiance * 0.955f + fill * 0.55f + 0.11f) * (0.33f * honey + 0.67f * transmission),
        occlusion * (radiance * 0.89f + fill * 0.3f + 0.05f) * transmission,
    };
}

void Volume::InitializeBoundaryLighting(std::vector<float> const& field) {
    constexpr float diffusionLength[] = {0.187f, 0.118f, 0.070f};
    for (int cell : interior) {
        int exposedFaces = 6;
        for (int offset : neighborOffsets) {
            exposedFaces -= inside[cell + offset];
        }

        LightBands light{};
        if (exposedFaces > 0) {
            light = BoundaryLight(field, cell);
        }
        for (size_t band = 0; band < light.size(); ++band) {
            float ratio = fluxSpacing * step / diffusionLength[band];
            float boundaryWeight = 0.84f * ratio;
            weight[cell][band] = 1 / (6 - exposedFaces + exposedFaces * boundaryWeight + ratio * ratio);
            incident[cell][band] = light[band] * exposedFaces * boundaryWeight;
            flux[cell][band] = light[band] * 0.5f;
        }
    }
}

void Volume::IterateDiffusion() {
    for (int iteration = 0; iteration < 22; ++iteration) {
        for (int cell : interior) {
            auto& bands = flux[cell];
            for (size_t band = 0; band < bands.size(); ++band) {
                float neighborSum = 0;
                for (int offset : neighborOffsets) {
                    neighborSum += flux[cell + offset][band];
                }
                float target = (neighborSum + incident[cell][band]) * weight[cell][band];
                bands[band] = bands[band] + 1.24f * (target - bands[band]);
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
        Float3 sum{};
        int neighbors = 0;
        for (int offset : neighborOffsets) {
            int neighbor = cell + offset;
            if (inside[neighbor] == 0) {
                continue;
            }
            auto [red, green, blue] = flux[neighbor];
            sum += Float3{red, green, blue};
            ++neighbors;
        }
        if (neighbors == 0) {
            continue;
        }
        flux[cell] = {sum.x / neighbors, sum.y / neighbors, sum.z / neighbors};
    }
}

Float3 Volume::ReadFlux(Float3 gridPosition) const {
    gridPosition = gridPosition * (1.0f / fluxSpacing);
    int i = int(gridPosition.x);
    int j = int(gridPosition.y);
    int k = int(gridPosition.z);
    float tx = gridPosition.x - i;
    float ty = gridPosition.y - j;
    float tz = gridPosition.z - k;
    auto at = [&](int cell) {
        auto [red, green, blue] = flux[cell];
        return Float3{red, green, blue};
    };
    auto plane = [&](int cell) {
        return Lerp(Lerp(at(cell), at(cell + 1), tx), Lerp(at(cell + fluxWidth), at(cell + fluxWidth + 1), tx), ty);
    };
    int cell = i + j * fluxWidth + k * fluxStride;
    return Lerp(plane(cell), plane(cell + fluxStride), tz);
}

int Volume::AddEdgeVertex(Mesh& mesh, std::vector<float> const& field, int start, int axis,
                          Float3 gridStart) const {
    constexpr int shifts[] = {1, nx, stride};
    constexpr Float3 axes[] = {{1, 0, 0}, worldUp, {0, 0, 1}};
    int end = start + shifts[axis];
    float t = field[start] / (field[start] - field[end]);
    Float3 gridPosition = gridStart + axes[axis] * t;
    auto gradient = [&](int offset) {
        return (1 - t) * (field[start + offset] - field[start - offset])
               + t * (field[end + offset] - field[end - offset]);
    };
    Float3 normal{gradient(1), gradient(nx), gradient(stride)};
    normal = normal * (1 / std::sqrt(xx::LengthSquared3(normal) + 1e-12f));

    int vertexIndex = int(mesh.vertices.size());
    float depth = -(mold[start] * (1 - t) + mold[end] * t);
    float caramelDistance = film[start] * (1 - t) + film[end] * t;
    Float3 position = Float3{x0, y0, x0} + gridPosition * step;
    Float3 light = ReadFlux(gridPosition - normal * 0.10f);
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
    constexpr Float3 cornerPosition[] = {{},        {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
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
                        Float3 cellOrigin{float(i), float(j), float(k)};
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

Float3 CutCenter(Float3 point) {
    if (std::hypot(point.x, point.z) > 1.18f) {
        point.x *= 0.927f;
        point.z *= 0.927f;
    }
    point.y = Clamp(point.y + 0.02f, 0.26f, puddingHeight - 0.055f);
    return point;
}

std::optional<Cut> Volume::Carve(Float3 point, Float3 along) {
    auto [cx, cy, cz] = CutCenter(point);
    constexpr float rx = 0.55f, ry = 0.51f, rz = 0.428f;
    std::fill(scratch.begin(), scratch.end(), 0.75f);

    // The cutter extends up to the top of the grid, but has a bounded footprint in X and Z.
    auto first = [](float center, float origin) {
        return max(1, int(std::floor((center - 0.74f - origin) / step)));
    };
    auto last = [](float center) { return min(nx - 2, int(std::ceil((center + 0.74f - x0) / step))); };
    int minX = first(cx, x0), maxX = last(cx);
    int minY = first(cy, y0);
    int minZ = first(cz, x0), maxZ = last(cz);
    float opening = SmoothStep(0.62f, 1.02f, cy);

    // Keep the volume unchanged until the cut has passed the minimum-size test.
    // This also preserves the worker's state when a repeated scoop is rejected.
    edits.clear();
    int cutSamples = 0;
    for (int k = minZ; k <= maxZ; ++k) {
        for (int i = minX; i <= maxX; ++i) {
            float x = x0 + i * step - cx;
            float z = x0 + k * step - cz;
            float localX = (x * along.x + z * along.z) / rx;
            float localZ = (z * along.x - x * along.z) / rz;
            for (int j = minY, index = i + k * stride + j * nx; j <= ny - 2; ++j, index += nx) {
                float y = y0 + j * step - cy;
                float localY = (y - 0.069f * localX) / ry;
                float flare = opening * SmoothStep(-0.15f, 0.96f, localY);
                if (localY > 0) {
                    localY *= 1 - 0.755f * opening;
                }
                float tear = 0.0039f * std::sin(x * 41 + z * 21) * std::sin(y * 37 - z * 27)
                             + 0.006f * std::sin(z * 25 + x * 13 + y * 11) * std::sin(x * 23 - y * 15);
                float cutX = localX * (1 - 0.031f * flare) - 0.093f * flare;
                float cutZ = localZ * (1.0f + 0.045f * flare);
                float cutter = (std::sqrt(cutX * cutX + cutZ * cutZ + localY * localY) - 1) * rz + tear;
                if (cutter > 0.14f) {
                    continue;
                }
                float previous = solid[index];
                scratch[index] = SmoothMax(previous, cutter, 0.027f);
                float next = SmoothMax(previous, -cutter, 0.032f);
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
