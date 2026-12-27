#include "renderer.h"
#include "baked_scene.h"
#include "gpu_volume.h"
#include "hud.h"
#include "simulation.h"
#include "xx_dx12.h"
#include "xx_math3d.h"
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <vector>

#include "MeshVS.h"
#include "PuddingVS.h"
#include "GarnishVS.h"
#include "GlowVS.h"
#include "ShadowPS.h"
#include "PuddingPS.h"
#include "PorcelainPS.h"
#include "CaramelPS.h"
#include "SilverPS.h"
#include "GarnishPS.h"
#include "WoodPS.h"
#include "LinenPS.h"
#include "SkyPS.h"
#include "NeedlesPS.h"
#include "BranchPS.h"
#include "HollyPS.h"
#include "BulbPS.h"
#include "GlowPS.h"
#include "ScreenVS.h"
#include "PostPS.h"
#include "OverlayPS.h"

namespace cake {
using namespace xx;
using namespace DirectX;

namespace {
using Binding = DX12Binding;
using Pipeline = DX12Pipeline;
constexpr auto rgba16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
constexpr auto rgba8 = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr BlendState opaque{BlendFactor::One, BlendFactor::Zero};
constexpr BlendState additive{BlendFactor::One, BlendFactor::One};
constexpr int cubeFaceSize = 256;

xx::Float4x4 StoreMatrix(FXMMATRIX matrix) {
    xx::Float4x4 result;
    XMStoreFloat4x4(&result, matrix);
    return result;
}

xx::Float4x4 StoreMatrix(Transform transform) {
    return StoreMatrix(XMMATRIX(xx::LoadFloat3(transform.rotation.x), xx::LoadFloat3(transform.rotation.y),
                                xx::LoadFloat3(transform.rotation.z), xx::LoadFloat3(transform.position, 1)));
}

struct alignas(16) SceneConstants {
    xx::Float4x4 viewProjection, shadowMatrix, mirrorMatrix;
    xx::Float3 cameraPosition;
    uint32_t environmentPass{};
    xx::Float3 trayPosition;
    float now{};
    xx::Float3 bowlPosition;
    float ripple{};
    xx::Float3 handleAxis;
    float settle{};
    xx::Float3 garnishPosition;
    float focus = ScreenConstants::defaultFocus;
    xx::Float4 sway[PuddingState::layerCount]{};
    xx::Float4 press;
    xx::Float3 push;
    uint32_t mainPass{};
    xx::Float4 biteJiggle;
    xx::Float3 pivot;
    float warp{};
    XMFLOAT2 viewportBottomLeft{};
};

// Values are part of the Object constant buffer contract with scene.hlsl.
enum class GarnishKind : uint32_t { Berry = 0, Mint = 1, Calyx = 2, Sugar = 3, Gold = 4 };

struct ObjectConstants {
    xx::Float4x4 modelMatrix = StoreMatrix(Transform{});
    uint32_t isBite{}, hasGarnish{};
    GarnishKind garnishKind{};
    uint32_t padding{};
};

struct GarnishObjects {
    ObjectConstants berries, leaves, calyx, sugar, gold;
};

static_assert(sizeof(SceneConstants) == 496);
static_assert(sizeof(ObjectConstants) == 80);
static_assert(sizeof(ScreenConstants) == 64);
static_assert(offsetof(SceneConstants, sway) == 272 && offsetof(SceneConstants, press) == 416);
static_assert(offsetof(SceneConstants, biteJiggle) == 448 && offsetof(SceneConstants, viewportBottomLeft) == 480);
static_assert(offsetof(ObjectConstants, isBite) == 64 && offsetof(ObjectConstants, garnishKind) == 72);
static_assert(offsetof(ScreenConstants, dock) == 16 && offsetof(ScreenConstants, tools) == 32);

struct MeshBuffer {
    DX12Buffer vertices, indices;
    UINT count{};

    void Bind(Pipeline& pipeline, SceneConstants const& scene, ObjectConstants const& obj) const {
        pipeline.SetConstants(0, &scene, sizeof(scene));
        pipeline.SetConstants(1, &obj, sizeof(obj));
        pipeline.SetVertexBuffer(vertices, sizeof(Vertex));
        pipeline.SetIndexBuffer(indices, DXGI_FORMAT_R32_UINT);
        pipeline.Bind();
    }

    void Draw(Pipeline& pipeline, SceneConstants const& scene, ObjectConstants const& obj) const {
        if (!count) return;
        Bind(pipeline, scene, obj);
        pipeline.DrawIndexed(count);
    }
};

struct IndexRange {
    UINT first, count;
};
using VisibleRanges = std::vector<IndexRange>;

struct ChunkedMesh : MeshBuffer {
    UINT chunkSize{};
    std::vector<BoundingBox> bounds;

    void Collect(VisibleRanges& ranges, FXMMATRIX clip, float minDepth) const {
        // Transposed view-projection rows give clip x, y, z, w. DirectXCollision
        // expects outward normals. For distant foliage, match the EyeDepth cutoff in scene.hlsl.
        auto const& w = clip.r[3];
        auto left = XMVectorNegate(XMVectorAdd(w, clip.r[0])), right = XMVectorSubtract(clip.r[0], w);
        auto bottom = XMVectorNegate(XMVectorAdd(w, clip.r[1])), top = XMVectorSubtract(clip.r[1], w);
        auto nearPlane = minDepth > 0 ? XMVectorSubtract(XMVectorSet(0, 0, 0, minDepth), w)
                                      : XMVectorNegate(clip.r[2]);
        auto farPlane = XMVectorSubtract(clip.r[2], w);
        ranges.clear();
        UINT first = 0;
        for (auto const& box : bounds) {
            if (box.ContainedBy(left, right, bottom, top, nearPlane, farPlane) != DISJOINT) {
                UINT length = std::min(chunkSize, count - first);
                if (!ranges.empty() && ranges.back().first + ranges.back().count == first)
                    ranges.back().count += length;
                else
                    ranges.push_back({first, length});
            }
            first += chunkSize;
        }
    }

    void Draw(Pipeline& pipeline, SceneConstants const& scene, ObjectConstants const& obj,
              VisibleRanges const& ranges) const {
        if (ranges.empty()) return;
        Bind(pipeline, scene, obj);
        for (auto range : ranges) pipeline.DrawIndexed(range.count, 1, range.first);
    }
};

void InitMeshPipeline(Pipeline& pipeline, DX12Bytecode vs, DX12Bytecode ps) {
    pipeline.Init(vs, ps,
                  {Binding::CBV(0, D3D12_SHADER_VISIBILITY_ALL), Binding::CBV(1, D3D12_SHADER_VISIBILITY_ALL),
                   Binding::Texture(0), Binding::Sampler(0), Binding::Texture(1), Binding::Sampler(1),
                   Binding::Texture(2), Binding::Sampler(2), Binding::Texture(3), Binding::Texture(4)},
                  {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), false},
                   {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal), false},
                   {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, u), false},
                   {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, color), false}},
                  sizeof(Vertex));
}

void InitScreenPipeline(Pipeline& pipeline, DX12Bytecode ps) {
    pipeline.Init(shaderScreenVS, ps,
                  {Binding::CBV(0, D3D12_SHADER_VISIBILITY_PIXEL), Binding::Texture(0), Binding::Sampler(0),
                   Binding::Texture(1), Binding::Sampler(1)});
}

enum class SamplerPreset { LinearClamp, LinearWrap, PointClamp };

D3D12_SAMPLER_DESC MakeSampler(SamplerPreset preset = SamplerPreset::LinearClamp) {
    D3D12_SAMPLER_DESC sampler{};
    sampler.Filter =
        preset == SamplerPreset::PointClamp ? D3D12_FILTER_MIN_MAG_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    auto address =
        preset == SamplerPreset::LinearWrap ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = address;
    sampler.MaxAnisotropy = 1;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    return sampler;
}

void InitTarget(Texture& target, UINT width, UINT height, UINT levels, DXGI_FORMAT format = rgba16) {
    target.texture.Init(width, height, format, true, 1, {0, 0, 0, 0},
                        std::min(levels, UINT(std::bit_width(std::max(width, height)))));
    target.sampler = MakeSampler();
}

void BeginPass(DX12Texture const& target, RGBA8 clear = {0, 0, 0, 0}) {
    DX12BindRenderTarget(target);
    DX12Clear(clear);
    if (!DX12DepthTestBegin()) {
        throw std::runtime_error("3D depth buffer unavailable");
    }
    DX12SetDepth(true, true, D3D12_COMPARISON_FUNC_LESS_EQUAL);
    DX12SetRasterizer(D3D12_CULL_MODE_NONE, true);
    DX12SetBlend(opaque);
}

void FinishPass(Texture& target) {
    DX12BindBackBuffer();
    target.TryGenerateMipmap(target.texture.GetDesc().MipLevels);
}

void DrawFullscreen(Pipeline& pipeline, ScreenConstants const& data, Texture const& source,
                    DX12Texture const& secondary) {
    DX12SetBlend(opaque);
    DX12SetRasterizer();
    DX12BindTexture(0, source);
    DX12BindTexture(1, secondary, MakeSampler(SamplerPreset::PointClamp));
    pipeline.SetConstants(0, &data, sizeof(data));
    pipeline.Bind();
    pipeline.Draw(3);
}

enum class Pass { RoomEnvironment, Shadow, PlanarReflection, SpoonEnvironment, Main };

struct Pipelines {
    Pipeline depth, puddingDepth, pudding, porcelain, caramel, silver, garnish;
    Pipeline wood, linen, sky, needles, branches, holly, bulbs, glow;
    Pipeline post, overlay;

    void Init();
};

struct MeshBuffers {
    MeshBuffer plate, caramel, spoon;
    MeshBuffer leaves, berries, calyx, sugar, gold;
    MeshBuffer desk, linen, sky, glows;
    ChunkedMesh needles, branches, holly, bulbs;
};

struct BackgroundView {
    SceneConstants scene;
    VisibleRanges branches, needles, holly, bulbs;

    void Cull(MeshBuffers const& meshes) {
        auto clip = XMMatrixTranspose(XMLoadFloat4x4(&scene.viewProjection));
        // Only apply the shader's distance test well outside its 8-unit boundary.
        bool distant = xx::LengthSquared3(scene.cameraPosition) > Square(8.01f);
        meshes.branches.Collect(branches, clip, distant ? 8.04f : 0);
        meshes.needles.Collect(needles, clip, distant ? 7.96f : 0);
        meshes.holly.Collect(holly, clip, distant ? 8.04f : 0);
        meshes.bulbs.Collect(bulbs, clip, distant ? 10.27f : 0);
    }
};
using CubeCameras = std::array<BackgroundView, 6>;
} // namespace

struct Renderer::Impl {
    GpuVolume* volume{};
    Pipelines pipelines;
    MeshBuffers meshes;
    Texture noiseMap, shadowMap;
    Texture roomAtlas, spoonAtlas, mirrorTexture;
    Texture hdrFrame, postFrame;
    ScreenConstants lens;
    BackgroundView mainView;
    SceneConstants shadowScene, mirrorScene;
    CubeCameras roomCameras, spoonCameras;
    ObjectConstants world, tray, spoonObject, puddingObject, biteObject;
    GarnishObjects garnish;

    bool redraw{}, bakeRoomAtlas{}, refreshSpoonAtlas{};
    bool hasBite{}, hasGarnish{}, firstFrame = true;

    void Init(GpuVolume& gpu);
    void Prepare(Simulation const& sim, bool refreshReflection);
    void PrepareDeformation(PuddingState const& pudding, BiteState const& bite);
    void PrepareObjects(Simulation const& sim, Transform const& spoonWorld);

    void BindSceneTextures(Pass pass);
    void SubmitPudding(Pass pass, SceneConstants const& scene);
    void SubmitGarnish(Pass pass, SceneConstants const& scene);
    void SubmitSpoon(Pass pass, SceneConstants const& scene);
    void SubmitTableware(SceneConstants const& scene);
    void SubmitBackground(BackgroundView const& view);
    void SubmitForeground(Pass pass, SceneConstants const& scene);

    void DrawEnvironment(Pass pass, Texture& target, CubeCameras const& faces);
    void DrawShadowMap();
    void DrawPlanarReflection();
    void DrawMainScene();
    void DrawPostProcess();
    void DrawOverlay(Hud const& hud);
};

void Pipelines::Init() {
    InitMeshPipeline(depth, shaderMeshVS, shaderShadowPS);
    InitMeshPipeline(puddingDepth, shaderPuddingVS, shaderShadowPS);
    InitMeshPipeline(pudding, shaderPuddingVS, shaderPuddingPS);
    InitMeshPipeline(porcelain, shaderMeshVS, shaderPorcelainPS);
    InitMeshPipeline(caramel, shaderMeshVS, shaderCaramelPS);
    InitMeshPipeline(silver, shaderMeshVS, shaderSilverPS);
    InitMeshPipeline(garnish, shaderGarnishVS, shaderGarnishPS);
    InitMeshPipeline(wood, shaderMeshVS, shaderWoodPS);
    InitMeshPipeline(linen, shaderMeshVS, shaderLinenPS);
    InitMeshPipeline(sky, shaderMeshVS, shaderSkyPS);
    InitMeshPipeline(needles, shaderMeshVS, shaderNeedlesPS);
    InitMeshPipeline(branches, shaderMeshVS, shaderBranchPS);
    InitMeshPipeline(holly, shaderMeshVS, shaderHollyPS);
    InitMeshPipeline(bulbs, shaderMeshVS, shaderBulbPS);
    InitMeshPipeline(glow, shaderGlowVS, shaderGlowPS);
    InitScreenPipeline(post, shaderPostPS);
    InitScreenPipeline(overlay, shaderOverlayPS);
}

void Renderer::Impl::Init(GpuVolume& gpu) {
    volume = &gpu;
    pipelines.Init();
    auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(101), MAKEINTRESOURCEW(10));
    auto bytes = resource ? SizeofResource(nullptr, resource) : 0;
    auto data = resource ? static_cast<uint8_t const*>(LockResource(LoadResource(nullptr, resource))) : nullptr;
    if (!data) throw std::runtime_error("Missing baked scene");
    std::span<uint8_t const> blob(data, bytes);
    auto read = [&](UINT size) {
        if (!size || size > blob.size()) throw std::runtime_error("Truncated baked scene");
        auto start = blob.data();
        blob = blob.subspan(size);
        return start;
    };
    noiseMap.texture.Init(64, 66 * 64, rgba8);
    noiseMap.texture.Upload(read(64 * 66 * 64 * 4), 256);
    noiseMap.sampler = MakeSampler(SamplerPreset::LinearWrap);
    auto upload = [&](DX12Buffer& buffer, UINT stride) {
        UINT size;
        std::memcpy(&size, read(sizeof(size)), sizeof(size));
        if (size % stride) throw std::runtime_error("Invalid baked scene stride");
        auto src = read(size);
        buffer.Init(size);
        buffer.Upload(src, size);
        return size / stride;
    };
    ForEachProp(meshes, [&](MeshBuffer& mesh) {
        upload(mesh.vertices, sizeof(Vertex));
        mesh.count = upload(mesh.indices, sizeof(uint32_t));
    });
    ForEachChunkedProp(meshes, [&](ChunkedMesh& mesh, UINT chunkSize) {
        mesh.chunkSize = chunkSize;
        UINT chunks = (mesh.count + chunkSize - 1) / chunkSize;
        UINT size = chunks * UINT(sizeof(BoundingBox));
        auto boxes = read(size);
        mesh.bounds.resize(chunks);
        std::memcpy(mesh.bounds.data(), boxes, size);
    });
    if (!blob.empty()) throw std::runtime_error("Unexpected baked scene data");
    gpu.SetSpoon(meshes.spoon.vertices, meshes.spoon.indices, meshes.spoon.count);
    shadowMap.texture.Init(1024, 1024, DXGI_FORMAT_R32_FLOAT, true, 1, {255, 255, 255, 255});
    shadowMap.sampler = MakeSampler(SamplerPreset::PointClamp);
    InitTarget(roomAtlas, 3 * cubeFaceSize, 2 * cubeFaceSize, 9);
    // SilverPS samples at most log2(1 + 0.188^2 * 116) < 3, including trilinear filtering.
    InitTarget(spoonAtlas, 3 * cubeFaceSize, 2 * cubeFaceSize, 4);
    Float3 sun{-7.4f, 6.04f, -2.96f};
    mainView.scene.shadowMatrix =
        StoreMatrix(XMMatrixLookAtRH(xx::LoadFloat3(sun), XMVectorZero(), xx::LoadFloat3(worldUp))
                    * XMMatrixOrthographicRH(9.72f, 9.72f, 1, 19));
}

namespace {
void BuildCubeCameras(SceneConstants const& base, CubeCameras& faces, Float3 position, float nearPlane,
                      MeshBuffers const& meshes) {
    constexpr Float3 directions[] = {{1, 0, 0}, {-1, 0, 0}, worldUp, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    auto projection = XMMatrixPerspectiveFovRH(XM_PIDIV2, 1, nearPlane, 64);
    for (int i = 0; i < int(faces.size()); ++i) {
        Float3 direction = directions[i];
        Float3 faceUp = direction.y == 0 ? worldUp : Float3{0, 0, -direction.y};
        auto& face = faces[i].scene;
        face = base;
        face.cameraPosition = position;
        face.environmentPass = 1;
        face.mainPass = 0;
        face.viewportBottomLeft = {float(cubeFaceSize * (i % 3)), float(cubeFaceSize * (i / 3 + 1))};
        face.viewProjection = StoreMatrix(
            XMMatrixLookToRH(xx::LoadFloat3(position), xx::LoadFloat3(direction), xx::LoadFloat3(faceUp))
            * projection);
        faces[i].Cull(meshes);
    }
}
} // namespace

void Renderer::Impl::PrepareDeformation(PuddingState const& pudding, BiteState const& bite) {
    auto& mainScene = mainView.scene;
    mainScene.ripple = pudding.ripple;
    mainScene.settle = pudding.settle;
    mainScene.press = xx::StoreFloat4(xx::LoadFloat3(pudding.pressPosition, pudding.pressure));
    mainScene.push = pudding.push;
    mainScene.biteJiggle = xx::StoreFloat4(xx::LoadFloat3(bite.jiggle, bite.stretch));
    mainScene.pivot = bite.pivot;
    mainScene.warp = pudding.warp;
    for (int i = 1; i <= PuddingState::topLayer; ++i) {
        auto offset = pudding.offsets[i];
        float compression = pudding.compression * (0.81f + 0.19f * i / PuddingState::topLayer);
        mainScene.sway[i] = {offset.x, compression, offset.z, pudding.shear};
    }
}

void Renderer::Impl::PrepareObjects(Simulation const& sim, Transform const& spoonWorld) {
    auto& mainScene = mainView.scene;
    Transform trayWorld{sim.tray.position};
    Transform biteWorld = trayWorld * sim.bite.transform;
    auto const& garnishParent = sim.garnish.onBite ? biteWorld : trayWorld;
    Transform garnishWorld = garnishParent * sim.garnish.transform;

    mainScene.trayPosition = trayWorld.position;
    mainScene.bowlPosition = spoonWorld.position;
    mainScene.handleAxis = spoonWorld.rotation.x;
    mainScene.garnishPosition = garnishWorld.position + worldUp * 0.161f;

    tray.modelMatrix = StoreMatrix(trayWorld);
    spoonObject.modelMatrix = StoreMatrix(spoonWorld);
    puddingObject = {
        .modelMatrix = tray.modelMatrix,
        .hasGarnish = sim.garnish.visible && !sim.garnish.onBite,
    };
    biteObject = {
        .modelMatrix = StoreMatrix(biteWorld),
        .isBite = 1,
        .hasGarnish = sim.garnish.visible && sim.garnish.onBite,
    };
    auto garnishMatrix = StoreMatrix(garnishWorld);
    garnish = {
        .berries = {.modelMatrix = garnishMatrix, .garnishKind = GarnishKind::Berry},
        .leaves = {.modelMatrix = garnishMatrix, .garnishKind = GarnishKind::Mint},
        .calyx = {.modelMatrix = garnishMatrix, .garnishKind = GarnishKind::Calyx},
        .sugar = {.modelMatrix = garnishMatrix, .garnishKind = GarnishKind::Sugar},
        .gold = {.modelMatrix = garnishMatrix, .garnishKind = GarnishKind::Gold},
    };

    hasBite = sim.bite.visible;
    hasGarnish = sim.garnish.visible;
}

void Renderer::Impl::Prepare(Simulation const& sim, bool refreshReflection) {
    auto& mainScene = mainView.scene;
    auto const& camera = sim.camera;
    auto projection =
        XMMatrixPerspectiveFovRH(2 * std::atan(0.5f * camera.span / Camera::distance), camera.aspect, 1, 65);
    auto viewProjection = StoreMatrix(
        XMMatrixLookAtRH(xx::LoadFloat3(camera.eye), xx::LoadFloat3(camera.lookAt), xx::LoadFloat3(worldUp))
        * projection);
    mainScene.cameraPosition = camera.eye;
    if (firstFrame || std::memcmp(&mainScene.viewProjection, &viewProjection, sizeof(viewProjection)) != 0) {
        mainScene.viewProjection = viewProjection;
        mainView.Cull(meshes);
    }
    mainScene.now = float(sim.ticks) / Simulation::Clock::hz;
    mainScene.mainPass = 1;

    Transform spoonWorld = Transform{sim.tray.position} * sim.spoon.pose.ToTransform();
    PrepareDeformation(sim.pudding, sim.bite);
    PrepareObjects(sim, spoonWorld);

    auto mirrorPoint = [&](Float3 worldPoint) {
        worldPoint.y = 2 * (sim.tray.position.y + 0.038f) - worldPoint.y;
        return worldPoint;
    };
    Float3 mirrorEye = mirrorPoint(camera.eye);
    mainScene.mirrorMatrix =
        StoreMatrix(XMMatrixLookAtRH(xx::LoadFloat3(mirrorEye), xx::LoadFloat3(mirrorPoint(camera.lookAt)),
                                     xx::LoadFloat3(-worldUp))
                    * projection);
    mirrorScene = mainScene;
    mirrorScene.mainPass = 0;
    mirrorScene.viewportBottomLeft.y = float(mirrorTexture.texture.GetDesc().Height);
    mirrorScene.cameraPosition = mirrorEye;
    mirrorScene.viewProjection = mainScene.mirrorMatrix;

    shadowScene = mainScene;
    shadowScene.mainPass = 0;
    shadowScene.viewProjection = mainScene.shadowMatrix;

    bakeRoomAtlas = firstFrame;
    if (firstFrame) {
        BuildCubeCameras(mainScene, roomCameras, {0, 1.05f, 0}, 0.06f, meshes);
    }
    refreshSpoonAtlas = firstFrame || refreshReflection;
    if (refreshSpoonAtlas) {
        BuildCubeCameras(mainScene, spoonCameras, spoonWorld.position + worldUp * 0.22f, 0.065f, meshes);
    }
    firstFrame = false;
    lens.aperture = 0.031f * std::min(1.12f, 5.24f / camera.span);
}

void Renderer::Impl::BindSceneTextures(Pass pass) {
    DX12BindTexture(0, noiseMap);
    if (pass == Pass::RoomEnvironment) {
        return;
    }

    // Avoid sampling a reflection target while writing that same pass.
    DX12BindTexture(1, shadowMap);
    DX12BindTexture(2, roomAtlas);
    if (pass == Pass::Main || pass == Pass::SpoonEnvironment) {
        DX12BindTexture(3, mirrorTexture);
    }
    if (pass != Pass::SpoonEnvironment) {
        DX12BindTexture(4, spoonAtlas);
    }
}

void Renderer::Impl::SubmitPudding(Pass pass, SceneConstants const& scene) {
    auto submit = [&](Pipeline& pipeline, GpuMesh const& mesh, ObjectConstants const& object) {
        pipeline.SetConstants(0, &scene, sizeof(scene));
        pipeline.SetConstants(1, &object, sizeof(object));
        pipeline.SetVertexBuffer(mesh.vertices, sizeof(Vertex));
        pipeline.Bind();
        pipeline.DrawIndirect(mesh.arguments);
    };
    bool shadow = pass == Pass::Shadow;
    if (!shadow) DX12SetRasterizer(D3D12_CULL_MODE_BACK, true);
    submit(shadow ? pipelines.puddingDepth : pipelines.pudding, volume->Body(), puddingObject);
    if (!shadow) DX12SetRasterizer(D3D12_CULL_MODE_NONE, true);
    if (hasBite && pass != Pass::SpoonEnvironment)
        submit(shadow ? pipelines.depth : pipelines.pudding, volume->Bite(), biteObject);
}

void Renderer::Impl::SubmitGarnish(Pass pass, SceneConstants const& scene) {
    if (!hasGarnish) {
        return;
    }
    if (pass == Pass::SpoonEnvironment && biteObject.hasGarnish != 0) {
        return;
    }
    auto& material = pass == Pass::Shadow ? pipelines.depth : pipelines.garnish;
    meshes.berries.Draw(material, scene, garnish.berries);
    meshes.leaves.Draw(material, scene, garnish.leaves);
    meshes.calyx.Draw(material, scene, garnish.calyx);
    meshes.sugar.Draw(material, scene, garnish.sugar);
    meshes.gold.Draw(material, scene, garnish.gold);
}

void Renderer::Impl::SubmitSpoon(Pass pass, SceneConstants const& scene) {
    if (pass == Pass::SpoonEnvironment) {
        return;
    }
    meshes.spoon.Draw(pass == Pass::Shadow ? pipelines.depth : pipelines.silver, scene, spoonObject);
}

void Renderer::Impl::SubmitTableware(SceneConstants const& scene) {
    meshes.caramel.Draw(pipelines.caramel, scene, tray);
    meshes.plate.Draw(pipelines.porcelain, scene, tray);
}

void Renderer::Impl::SubmitBackground(BackgroundView const& view) {
    auto const& scene = view.scene;
    meshes.branches.Draw(pipelines.branches, scene, world, view.branches);
    meshes.needles.Draw(pipelines.needles, scene, world, view.needles);
    meshes.holly.Draw(pipelines.holly, scene, world, view.holly);
    meshes.bulbs.Draw(pipelines.bulbs, scene, world, view.bulbs);
    meshes.linen.Draw(pipelines.linen, scene, world);
    meshes.desk.Draw(pipelines.wood, scene, world);
    meshes.sky.Draw(pipelines.sky, scene, world);

    DX12SetBlend(additive);
    DX12SetDepth(true, false, D3D12_COMPARISON_FUNC_LESS_EQUAL);
    meshes.glows.Draw(pipelines.glow, scene, world);
    DX12SetBlend(opaque);
    DX12SetDepth(true, true, D3D12_COMPARISON_FUNC_LESS_EQUAL);
}

void Renderer::Impl::SubmitForeground(Pass pass, SceneConstants const& scene) {
    // The spoon's own environment excludes the spoon and everything it carries.
    SubmitPudding(pass, scene);
    SubmitGarnish(pass, scene);
    SubmitSpoon(pass, scene);
    if (pass == Pass::Shadow || pass == Pass::PlanarReflection) {
        return;
    }

    SubmitTableware(scene);
}

void Renderer::Impl::DrawEnvironment(Pass pass, Texture& target, CubeCameras const& faces) {
    BeginPass(target.texture);
    BindSceneTextures(pass);
    for (int i = 0; i < int(faces.size()); ++i) {
        DX12Viewport(cubeFaceSize, cubeFaceSize, (i % 3) * cubeFaceSize, (i / 3) * cubeFaceSize);
        if (pass == Pass::SpoonEnvironment) SubmitForeground(pass, faces[i].scene);
        SubmitBackground(faces[i]);
    }
    FinishPass(target);
}

void Renderer::Impl::DrawShadowMap() {
    BeginPass(shadowMap.texture, {255, 255, 255, 255});
    SubmitForeground(Pass::Shadow, shadowScene);
}

void Renderer::Impl::DrawPlanarReflection() {
    BeginPass(mirrorTexture.texture);
    BindSceneTextures(Pass::PlanarReflection);
    SubmitForeground(Pass::PlanarReflection, mirrorScene);
    FinishPass(mirrorTexture);
}

void Renderer::Impl::DrawMainScene() {
    BeginPass(hdrFrame.texture);
    BindSceneTextures(Pass::Main);
    SubmitForeground(Pass::Main, mainView.scene);
    SubmitBackground(mainView);
    FinishPass(hdrFrame);
}

void Renderer::Impl::DrawPostProcess() {
    DX12BindRenderTarget(postFrame.texture);
    DrawFullscreen(pipelines.post, lens, hdrFrame, hdrFrame.texture);
    FinishPass(postFrame);
}

void Renderer::Impl::DrawOverlay(Hud const& hud) {
    DX12BindBackBuffer();
    DrawFullscreen(pipelines.overlay, hud.screen, postFrame, hud.texture);
    DX12UnbindShaderResources();
    DX12SetBlend({});
}

Renderer::Renderer() : impl(std::make_unique<Impl>()) {}

Renderer::~Renderer() = default;

void Renderer::Init(GpuVolume& gpu) {
    impl->Init(gpu);
}

void Renderer::Resize(int width, int height) {
    auto& renderer = *impl;
    float renderScale = std::min(1.18f, std::sqrt(3100000.0f / (float(width) * height)));
    UINT renderWidth = std::max(1u, UINT(width * renderScale));
    UINT renderHeight = std::max(1u, UINT(height * renderScale));
    InitTarget(renderer.hdrFrame, renderWidth, renderHeight, 5);
    InitTarget(renderer.mirrorTexture, UINT(std::round(renderWidth * 0.58f)),
               UINT(std::round(renderHeight * 0.58f)), 4);
    // Run the lens filter at scene resolution; the overlay pass resamples to window size.
    InitTarget(renderer.postFrame, renderWidth, renderHeight, 6, rgba8);
    renderer.lens.size = {float(renderWidth), float(renderHeight)};
    renderer.mainView.scene.viewportBottomLeft.y = float(renderHeight);
    DX12ClearTarget(renderer.postFrame.texture, std::array<float, 4>{}.data());
}

void Renderer::Update(Simulation const& sim, FrameChanges changes) {
    impl->redraw = changes.redraw || impl->firstFrame;
    if (impl->redraw) {
        impl->Prepare(sim, changes.refreshReflection);
    }
}

void Renderer::Draw(Hud const& hud) const {
    auto& renderer = *impl;
    if (renderer.redraw) {
        if (renderer.bakeRoomAtlas) {
            renderer.DrawEnvironment(Pass::RoomEnvironment, renderer.roomAtlas, renderer.roomCameras);
        }
        renderer.DrawShadowMap();
        renderer.DrawPlanarReflection();
        if (renderer.refreshSpoonAtlas) {
            renderer.DrawEnvironment(Pass::SpoonEnvironment, renderer.spoonAtlas, renderer.spoonCameras);
        }
        renderer.DrawMainScene();
        renderer.DrawPostProcess();
    }
    renderer.DrawOverlay(hud);
}
} // namespace cake
