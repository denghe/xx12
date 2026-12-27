#pragma once

#include "geometry.h"
#include "xx_dx12.h"
#include <optional>

namespace cake {

struct GpuMesh {
    xx::DX12Buffer vertices, arguments;
    void Init(unsigned capacity);
};

struct VolumeStatus {
    uint32_t samples, overflow, bodyVertices, biteVertices;
    Float3 pivot;
    uint32_t reserved;

    bool Accepted() const { return !overflow && samples >= 15 && biteVertices > 0; }
};

struct PickResult {
    Float3 position;
    uint32_t hit;
    Float3 normal;
    uint32_t spoon;
};
static_assert(sizeof(VolumeStatus) == 32 && sizeof(PickResult) == 32);

Float3 CutCenter(Float3 point);

class GpuVolume {
public:
    void Init(bool profile);
    void SetSpoon(xx::DX12Buffer vertices, xx::DX12Buffer indices, unsigned count);
    void Reset();
    bool TryFinishLoading();
    void BeginCut(Float3 point, Float3 along);
    bool TryTakeCut(VolumeStatus& result);
    void Pick(Ray ray, Transform spoon, std::optional<Transform> bite);
    bool TryPick(PickResult& result);
    void CancelPick() { pickReadback.Discard(); }
    GpuMesh const& Body() const { return versions[current].body; }
    GpuMesh const& Bite() const { return versions[current].bite; }

private:
    friend struct GpuTests;
    struct Version {
        xx::DX12Buffer solid;
        GpuMesh body, bite;
    } versions[2];
    int current{};
    bool loading{}, pending{}, profile{};
    VolumeStatus initial{};
    xx::DX12Buffer material, scratch, status, flux, coefficients, pickResult;
    xx::DX12Buffer spoonVertices, spoonIndices;
    unsigned spoonTriangles{};
    xx::DX12BufferReadback statusReadback, pickReadback;
    xx::DX12Compute generate, resetCut, carve, initLight, diffuse, extendLight;
    xx::DX12Compute resetMesh, build, finalize, pickVolume, pickSpoon, pickBite;
    xx::DX12Timestamps times;
    int64_t recordStart{}, recordMicros{};
    void Build(xx::DX12Buffer const& field, GpuMesh& mesh, unsigned capacity, bool bite);
    void SubmitCut(Float3 point, Float3 along, unsigned bodyLimit, unsigned biteLimit);
    void BeginCommands();
    void FinishCommands();
    bool TryStatus(VolumeStatus& result);
};

} // namespace cake
