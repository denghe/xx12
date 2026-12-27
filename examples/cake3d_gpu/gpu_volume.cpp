#include "gpu_volume.h"
#include "grid.h"
#include "xx_time.h"
#include "GenerateVolume.h"
#include "ResetCut.h"
#include "Carve.h"
#include "InitLight.h"
#include "Diffuse.h"
#include "ExtendLight.h"
#include "ResetMesh.h"
#include "BuildMesh.h"
#include "FinalizeMesh.h"
#include "PickVolume.h"
#include "PickSpoon.h"
#include "PickBite.h"
#include <cstdio>
#include <stdexcept>

namespace cake {
using namespace grid;
namespace {
constexpr unsigned Groups(unsigned n, unsigned threads) { return (n + threads - 1) / threads; }
static_assert(fw % 2 == 1 && fs % 2 == 0); // adjacent pairs never straddle Z planes
static_assert(bodyCapacity % 3 == 0 && biteCapacity % 3 == 0);
struct RayConstants {
    Float3 origin;
    unsigned triangleCount;
    Float3 direction;
    unsigned pad{};
};
} // namespace

Float3 CutCenter(Float3 point) {
    if (std::hypot(point.x, point.z) > 1.18f) {
        point.x *= .927f;
        point.z *= .927f;
    }
    point.y = Clamp(point.y + .02f, .26f, puddingHeight - .055f);
    return point;
}

void GpuMesh::Init(unsigned capacity) {
    vertices.Init(capacity * sizeof(Vertex), true);
    arguments.Init(sizeof(D3D12_DRAW_ARGUMENTS) + 5 * sizeof(uint32_t), true);
}

void GpuVolume::Init(bool enableProfile) {
    profile = enableProfile;
    if (profile) {
        DXGI_ADAPTER_DESC1 adapter{};
        if (SUCCEEDED(xx::DX12GetAdapter()->GetDesc1(&adapter)))
            std::fprintf(stderr, "GPU: %ls\n", adapter.Description);
        times.Init(3);
    }
    for (auto& v : versions) {
        v.solid.Init(volumeCount * 4, true);
        v.body.Init(bodyCapacity);
        v.bite.Init(biteCapacity);
    }
    material.Init(volumeCount * 8, true);
    scratch.Init(volumeCount * 4, true);
    status.Init(sizeof(VolumeStatus), true);
    flux.Init(fluxCount * 12, true);
    coefficients.Init(fluxCount * 24, true);
    pickResult.Init(sizeof(PickResult), true);
    generate.Init(shaderGenerateVolume);
    resetCut.Init(shaderResetCut);
    carve.Init(shaderCarve);
    initLight.Init(shaderInitLight);
    diffuse.Init(shaderDiffuse);
    extendLight.Init(shaderExtendLight);
    resetMesh.Init(shaderResetMesh);
    build.Init(shaderBuildMesh);
    finalize.Init(shaderFinalizeMesh);
    pickVolume.Init(shaderPickVolume);
    pickSpoon.Init(shaderPickSpoon);
    pickBite.Init(shaderPickBite);
    Reset();
}

void GpuVolume::Build(xx::DX12Buffer const& field, GpuMesh& mesh, unsigned capacity, bool bite) {
    initLight.Dispatch(Groups(fluxCount, 128), 1, {field, material}, {flux, coefficients});
    for (int i = 0; i < 22; ++i) {
        for (uint32_t parity : {0u, 1u}) {
            diffuse.Dispatch(Groups(fluxCount, 256), 1, {}, {flux, coefficients}, &parity, sizeof(parity));
        }
    }
    extendLight.Dispatch(Groups(fluxCount, 128), 1, {}, {flux, coefficients});
    uint32_t params[] = {capacity, unsigned(bite)};
    resetMesh.Dispatch(1, 1, {}, {mesh.arguments});
    build.Dispatch(Groups(cellCount, 256), 1, {field, material}, {mesh.vertices, mesh.arguments, flux},
                   params, sizeof(params));
    finalize.Dispatch(1, 1, {}, {mesh.arguments, status}, params, sizeof(params));
}

void GpuVolume::Reset() {
    // All commands share the direct queue. Old writes precede the new reset;
    // discard the previous fence ticket so it cannot publish a stale version.
    CancelPick();
    statusReadback.Discard();
    current = 0;
    pending = false;
    loading = true;
    BeginCommands();
    generate.Dispatch(Groups(volumeCount, 256), 1, {}, {material, versions[0].solid});
    if (profile) times.Write(1);
    Build(versions[0].solid, versions[0].body, bodyCapacity, false);
    FinishCommands();
}

void GpuVolume::BeginCut(Float3 point, Float3 along) {
    SubmitCut(point, along, bodyCapacity, biteCapacity);
}

void GpuVolume::SubmitCut(Float3 point, Float3 along, unsigned bodyLimit, unsigned biteLimit) {
    if (pending || loading || bodyLimit > bodyCapacity || biteLimit > biteCapacity)
        throw std::logic_error("Invalid GPU cut request");
    struct CutConstants {
        Float3 center;
        float pad;
        Float3 along;
        float pad2;
    } cut{CutCenter(point), 0, xx::Normalize3({along.x, 0, along.z}), 0};
    auto& next = versions[1 - current];
    BeginCommands();
    carve.Dispatch(Groups(volumeCount, 256), 1, {versions[current].solid}, {status, next.solid, scratch},
                   &cut, sizeof(cut));
    if (profile) times.Write(1);
    Build(next.solid, next.body, bodyLimit, false);
    Build(scratch, next.bite, biteLimit, true);
    FinishCommands();
    pending = true;
}

void GpuVolume::BeginCommands() {
    if (profile) {
        recordStart = xx::NowSteadyEpochMicroseconds();
        times.Write(0);
    }
    resetCut.Dispatch(1, 1, {}, {status});
}

void GpuVolume::FinishCommands() {
    if (profile) {
        times.Write(2);
        times.Resolve();
    }
    statusReadback.Copy(status, sizeof(VolumeStatus));
    if (profile) recordMicros = xx::NowSteadyEpochMicroseconds() - recordStart;
}

bool GpuVolume::TryStatus(VolumeStatus& result) {
    if (!statusReadback.TryRead(&result, sizeof(result))) return false;
    if (profile) {
        UINT64 ticks[3];
        if (!times.TryRead(ticks)) throw std::runtime_error("Missing GPU timing");
        double ms = 1000.0 / times.Frequency();
        std::fprintf(stderr, "%s: samples=%u body=%u bite=%u triangles overflow=%u "
                     "GPU field=%.3f light+mesh=%.3f total=%.3f ms CPU record=%.3f ms\n", loading ? "initial" : "cut",
                     result.samples, result.bodyVertices / 3, result.biteVertices / 3, result.overflow,
                     (ticks[1] - ticks[0]) * ms, (ticks[2] - ticks[1]) * ms, (ticks[2] - ticks[0]) * ms,
                     double(recordMicros) * .001);
    }
    return true;
}

bool GpuVolume::TryFinishLoading() {
    if (!loading) return true;
    if (!TryStatus(initial)) return false;
    if (initial.overflow || !initial.bodyVertices) throw std::runtime_error("Invalid initial GPU mesh");
    loading = false;
    return true;
}

bool GpuVolume::TryTakeCut(VolumeStatus& result) {
    if (!pending || !TryStatus(result)) return false;
    if (result.Accepted()) current = 1 - current;
    pending = false;
    return true;
}

void GpuVolume::SetSpoon(xx::DX12Buffer vertices, xx::DX12Buffer indices, unsigned count) {
    spoonVertices = vertices;
    spoonIndices = indices;
    spoonTriangles = count / 3;
}

void GpuVolume::Pick(Ray ray, Transform spoon, std::optional<Transform> bite) {
    auto local = [&](Transform const& t) {
        return RayConstants{t.rotation.Inverse(ray.origin - t.position), spoonTriangles,
                            t.rotation.Inverse(ray.direction)};
    };
    auto params = local({});
    pickVolume.Dispatch(1, 1, {versions[current].solid}, {pickResult}, &params, sizeof(params));
    params = local(spoon);
    pickSpoon.Dispatch(Groups(spoonTriangles, 128), 1, {spoonVertices, spoonIndices}, {pickResult},
                       &params, sizeof(params));
    if (bite) {
        params = local(*bite);
        pickBite.Dispatch(Groups(biteCapacity / 3, 128), 1, {Bite().vertices, Bite().arguments}, {pickResult},
                          &params, sizeof(params));
    }
    pickReadback.Copy(pickResult, sizeof(PickResult));
}

bool GpuVolume::TryPick(PickResult& result) {
    return pickReadback.TryRead(&result, sizeof(result));
}
} // namespace cake
