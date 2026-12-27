#include "../cake3d/geometry.h"
#include "baked_scene.h"
#include <fstream>

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    cake::SceneAssets scene;
    std::ofstream data(argv[1], std::ios::binary);
    // Wrap each row of the 3D noise atlas for bilinear filtering at slice edges.
    for (int z = 0; z < 64; ++z) {
        for (int row = 0; row < 66; ++row) {
            auto src = scene.noise.data() + (z * 64 + (row + 63) % 64) * 256;
            data.write(reinterpret_cast<char const*>(src), 256);
        }
    }
    ForEachProp(scene, [&](cake::Mesh const& mesh) {
        auto write = [&](auto const& items) {
            auto bytes = uint32_t(items.size() * sizeof(items.front()));
            data.write(reinterpret_cast<char const*>(&bytes), sizeof(bytes));
            data.write(reinterpret_cast<char const*>(items.data()), bytes);
        };
        write(mesh.vertices);
        write(mesh.indices);
    });
    ForEachChunkedProp(scene, [&](cake::Mesh const& mesh, uint32_t chunkSize) {
        using namespace DirectX;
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
            data.write(reinterpret_cast<char const*>(&box), sizeof(box));
        }
    });
    data.close();
    if (!data) return 2;
    std::ofstream rc(argv[2]);
    rc << "101 RCDATA \"" << argv[1] << "\"\n";
    rc.close();
    return rc ? 0 : 3;
}
