#include "../cake3d/geometry.h"
#include "baked_scene.h"
#include "gpu_scene_recipe.h"
#include <cstring>
#include <fstream>
#include <vector>

using namespace cake::recipe;

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    SceneRecipe rec;
    recording = &rec;
    cake::SceneAssets scene;
    recording = nullptr;

    // Finalize the branch primitive stream. These counts mirror the GPU
    // generator in gpu_scene.hlsl; the checks below fail the build if they drift.
    uint32_t vertices = 0, indices = 0;
    for (auto& branch : rec.branches) {
        branch.vertexOffset = vertices;
        branch.indexOffset = indices;
        if (branch.kind == Cylinder) {
            bool tapered = branch.b[3] > 0;
            vertices += tapered ? 30u : 22u;
            indices += tapered ? 72u : 54u;
        } else if (branch.kind == BranchSphere) {
            vertices += 42u;
            indices += 144u;
        } else {
            vertices += 2106u;
            indices += 10500u;
        }
    }
    if (vertices != scene.branches.vertices.size() || indices != scene.branches.indices.size()) return 4;
    if (rec.shootFirstNeedle * 4 != scene.needles.vertices.size() ||
        rec.shootFirstNeedle * 6 != scene.needles.indices.size())
        return 5;
    if (rec.holly.size() * 247 != scene.holly.vertices.size() ||
        rec.holly.size() * 1188 != scene.holly.indices.size())
        return 6;
    if (rec.bulbs.size() * 117 != scene.bulbs.vertices.size() ||
        rec.bulbs.size() * 504 != scene.bulbs.indices.size() ||
        rec.bulbs.size() * 4 != scene.glows.vertices.size() ||
        rec.bulbs.size() * 6 != scene.glows.indices.size())
        return 7;
    if (rec.sugar.size() * 60 != scene.sugar.vertices.size() ||
        rec.sugar.size() * 60 != scene.sugar.indices.size())
        return 8;
    if (rec.gold.size() * 108 != scene.gold.vertices.size() ||
        rec.gold.size() * 108 != scene.gold.indices.size())
        return 9;
    if (rec.berries.size() * 2565 != scene.berries.vertices.size() ||
        rec.berries.size() * 14448 != scene.berries.indices.size())
        return 10;

    SceneBlobHeader header{};
    header.magic = sceneMagic;
    header.version = sceneVersion;
    int prop = 0;
    ForEachProp(scene, [&](cake::Mesh const& mesh) {
        if (prop < PropCount) {
            header.vertexCount[prop] = uint32_t(mesh.vertices.size());
            header.indexCount[prop] = uint32_t(mesh.indices.size());
        }
        ++prop;
    });
    if (prop != PropCount) return 11;

    std::vector<DirectX::BoundingBox> boxes;
    uint32_t boxProp = 0;
    ForEachChunkedProp(scene, [&](cake::Mesh const& mesh, uint32_t chunkSize) {
        using namespace DirectX;
        uint32_t count = 0;
        for (size_t first = 0; first < mesh.indices.size(); first += chunkSize) {
            auto position = [&](size_t i) { return xx::LoadFloat3(mesh.vertices[mesh.indices[i]].position); };
            auto lo = position(first), hi = lo;
            auto end = std::min(first + chunkSize, mesh.indices.size());
            for (size_t i = first + 1; i < end; ++i) {
                auto p = position(i);
                lo = XMVectorMin(lo, p);
                hi = XMVectorMax(hi, p);
            }
            // Keep chunks touching a clip plane despite float roundoff.
            auto pad = XMVectorReplicate(0.0001f);
            BoundingBox box;
            BoundingBox::CreateFromPoints(box, XMVectorSubtract(lo, pad), XMVectorAdd(hi, pad));
            boxes.push_back(box);
            ++count;
        }
        if (boxProp < 4) header.boxCount[boxProp] = count;
        ++boxProp;
    });
    if (boxProp != 4) return 12;

    header.shootCount = uint32_t(rec.shoots.size());
    header.branchCount = uint32_t(rec.branches.size());
    header.cablePointCount = uint32_t(rec.cablePoints.size());
    header.hollyCount = uint32_t(rec.holly.size());
    header.bulbCount = uint32_t(rec.bulbs.size());
    header.sugarCount = uint32_t(rec.sugar.size());
    header.goldCount = uint32_t(rec.gold.size());
    header.berryCount = uint32_t(rec.berries.size());

    std::ofstream data(argv[1], std::ios::binary);
    auto write = [&](void const* ptr, size_t bytes) {
        if (bytes) data.write(static_cast<char const*>(ptr), std::streamsize(bytes));
    };
    write(&header, sizeof(header));
    write(boxes.data(), boxes.size() * sizeof(boxes.front()));
    write(rec.shoots.data(), rec.shoots.size() * sizeof(rec.shoots.front()));
    write(rec.branches.data(), rec.branches.size() * sizeof(rec.branches.front()));
    write(rec.cablePoints.data(), rec.cablePoints.size() * sizeof(rec.cablePoints.front()));
    write(rec.holly.data(), rec.holly.size() * sizeof(rec.holly.front()));
    write(rec.bulbs.data(), rec.bulbs.size() * sizeof(rec.bulbs.front()));
    write(rec.sugar.data(), rec.sugar.size() * sizeof(rec.sugar.front()));
    write(rec.gold.data(), rec.gold.size() * sizeof(rec.gold.front()));
    write(rec.berries.data(), rec.berries.size() * sizeof(rec.berries.front()));
    data.close();
    if (!data) return 2;
    std::ofstream rc(argv[2]);
    rc << "101 RCDATA \"" << argv[1] << "\"\n";
    rc.close();
    return rc ? 0 : 3;
}
