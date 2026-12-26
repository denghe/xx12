#include "renderer.h"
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

XMVECTOR LoadVector(Vec3d position, float w = 0) {
    return xx::LoadFloat3(ToFloat3(position), w);
}

xx::Float4x4 StoreMatrix(FXMMATRIX matrix) {
    xx::Float4x4 result;
    XMStoreFloat4x4(&result, matrix);
    return result;
}

xx::Float4x4 StoreMatrix(Transform transform) {
    return StoreMatrix(XMMATRIX(LoadVector(transform.rotation.x), LoadVector(transform.rotation.y),
                                LoadVector(transform.rotation.z), LoadVector(transform.position, 1)));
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

using CubeCameras = std::array<SceneConstants, 6>;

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

    void Upload(Mesh const& mesh) {
        count = UINT(mesh.indices.size());
        if (count == 0) {
            return;
        }
        auto bytes = UINT(mesh.vertices.size() * sizeof(Vertex));
        vertices.Init(bytes);
        vertices.Upload(mesh.vertices.data(), bytes);
        auto indexBytes = UINT(mesh.indices.size() * sizeof(uint32_t));
        indices.Init(indexBytes);
        indices.Upload(mesh.indices.data(), indexBytes);
    }

    void Draw(Pipeline& pipeline, SceneConstants const& scene, ObjectConstants const& obj) const {
        if (count == 0) {
            return;
        }
        pipeline.SetConstants(0, &scene, sizeof(scene));
        pipeline.SetConstants(1, &obj, sizeof(obj));
        pipeline.SetVertexBuffer(vertices, sizeof(Vertex));
        pipeline.SetIndexBuffer(indices, DXGI_FORMAT_R32_UINT);
        pipeline.Bind();
        pipeline.DrawIndexed(count);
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
    MeshBuffer desk, linen, sky, needles, branches, holly, bulbs, glows;
    MeshBuffer pudding, bite;
    std::weak_ptr<Mesh const> uploadedPudding, uploadedBite;

    void Init(SceneAssets& assets);
    void Update(Simulation const& sim);
};
} // namespace

struct Renderer::Impl {
    Pipelines pipelines;
    MeshBuffers meshes;
    Texture noiseMap, shadowMap;
    Texture roomAtlas, spoonAtlas, mirrorTexture;
    Texture hdrFrame, postFrame;
    ScreenConstants lens;
    SceneConstants mainScene, shadowScene, mirrorScene;
    CubeCameras roomCameras, spoonCameras;
    ObjectConstants world, tray, spoonObject, puddingObject, biteObject;
    GarnishObjects garnish;

    bool redraw{}, bakeRoomAtlas{}, refreshSpoonAtlas{};
    bool hasBite{}, hasGarnish{}, firstFrame = true;

    void Init(SceneAssets& assets);
    void Prepare(Simulation const& sim, bool refreshReflection);
    void PrepareDeformation(PuddingState const& pudding, BiteState const& bite);
    void PrepareObjects(Simulation const& sim, Transform const& spoonWorld);

    void BindSceneTextures(Pass pass);
    void SubmitPudding(Pass pass, SceneConstants const& scene);
    void SubmitGarnish(Pass pass, SceneConstants const& scene);
    void SubmitSpoon(Pass pass, SceneConstants const& scene);
    void SubmitTableware(SceneConstants const& scene);
    void SubmitBackground(SceneConstants const& scene);
    void Submit(Pass pass, SceneConstants const& scene);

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

void MeshBuffers::Init(SceneAssets& assets) {
    // Bake the static scene once. Keep CPU triangles only for ray picking.
    auto uploadAndRelease = [](MeshBuffer& destination, Mesh& src) {
        destination.Upload(src);
        src = {};
    };
    uploadAndRelease(plate, assets.plate);
    uploadAndRelease(caramel, assets.caramel);
    spoon.Upload(assets.spoon);
    uploadAndRelease(leaves, assets.leaves);
    uploadAndRelease(berries, assets.berries);
    uploadAndRelease(calyx, assets.calyx);
    uploadAndRelease(sugar, assets.sugar);
    uploadAndRelease(gold, assets.gold);
    uploadAndRelease(desk, assets.desk);
    uploadAndRelease(linen, assets.linen);
    uploadAndRelease(sky, assets.sky);
    uploadAndRelease(needles, assets.needles);
    uploadAndRelease(branches, assets.branches);
    uploadAndRelease(holly, assets.holly);
    uploadAndRelease(bulbs, assets.bulbs);
    uploadAndRelease(glows, assets.glows);
}

void MeshBuffers::Update(Simulation const& sim) {
    if (uploadedPudding.lock() != sim.pudding.mesh) {
        pudding.Upload(*sim.pudding.mesh);
        uploadedPudding = sim.pudding.mesh;
    }
    if (sim.bite.mesh && uploadedBite.lock() != sim.bite.mesh) {
        bite.Upload(*sim.bite.mesh);
        uploadedBite = sim.bite.mesh;
    }
}

void Renderer::Impl::Init(SceneAssets& assets) {
    pipelines.Init();
    meshes.Init(assets);

    std::vector<uint8_t> pixels(64 * 66 * 64 * 4);
    for (int z = 0; z < 64; ++z) {
        for (int row = 0; row < 66; ++row) {
            auto src = assets.noise.data() + (z * 64 + (row + 63) % 64) * 256;
            std::memcpy(pixels.data() + (z * 66 + row) * 256, src, 256);
        }
    }
    assets.noise.clear();
    noiseMap.texture.Init(64, 66 * 64, rgba8);
    noiseMap.texture.Upload(pixels.data(), 256);
    noiseMap.sampler = MakeSampler(SamplerPreset::LinearWrap);
    shadowMap.texture.Init(1024, 1024, DXGI_FORMAT_R32_FLOAT, true, 1, {255, 255, 255, 255});
    shadowMap.sampler = MakeSampler(SamplerPreset::PointClamp);
    InitTarget(roomAtlas, 3 * cubeFaceSize, 2 * cubeFaceSize, 9);
    InitTarget(spoonAtlas, 3 * cubeFaceSize, 2 * cubeFaceSize, 9);
    Vec3d sun{-7.4, 6.04, -2.96};
    mainScene.shadowMatrix = StoreMatrix(XMMatrixLookAtRH(LoadVector(sun), XMVectorZero(), LoadVector(worldUp))
                                         * XMMatrixOrthographicRH(9.72f, 9.72f, 1, 19));
}

namespace {
void BuildCubeCameras(SceneConstants const& base, CubeCameras& faces, Vec3d position, float nearPlane) {
    constexpr Vec3d directions[] = {{1, 0, 0}, {-1, 0, 0}, worldUp, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    auto projection = XMMatrixPerspectiveFovRH(XM_PIDIV2, 1, nearPlane, 64);
    for (int i = 0; i < int(faces.size()); ++i) {
        Vec3d direction = directions[i];
        Vec3d faceUp = direction.y == 0 ? worldUp : Vec3d{0, 0, -direction.y};
        auto& face = faces[i];
        face = base;
        face.cameraPosition = ToFloat3(position);
        face.environmentPass = 1;
        face.mainPass = 0;
        face.viewportBottomLeft = {float(cubeFaceSize * (i % 3)), float(cubeFaceSize * (i / 3 + 1))};
        face.viewProjection = StoreMatrix(
            XMMatrixLookToRH(LoadVector(position), LoadVector(direction), LoadVector(faceUp)) * projection);
    }
}
} // namespace

void Renderer::Impl::PrepareDeformation(PuddingState const& pudding, BiteState const& bite) {
    mainScene.ripple = float(pudding.ripple);
    mainScene.settle = float(pudding.settle);
    mainScene.press = xx::StoreFloat4(LoadVector(pudding.pressPosition, float(pudding.pressure)));
    mainScene.push = ToFloat3(pudding.push);
    mainScene.biteJiggle = xx::StoreFloat4(LoadVector(bite.jiggle, float(bite.stretch)));
    mainScene.pivot = ToFloat3(bite.pivot);
    mainScene.warp = float(pudding.warp);
    for (int i = 1; i <= PuddingState::topLayer; ++i) {
        auto offset = pudding.offsets[i];
        double compression = pudding.compression * (0.81 + 0.19 * i / PuddingState::topLayer);
        mainScene.sway[i] = {float(offset.x), float(compression), float(offset.z), float(pudding.shear)};
    }
}

void Renderer::Impl::PrepareObjects(Simulation const& sim, Transform const& spoonWorld) {
    Transform trayWorld{sim.tray.position};
    Transform biteWorld = trayWorld * sim.bite.transform;
    auto const& garnishParent = sim.garnish.onBite ? biteWorld : trayWorld;
    Transform garnishWorld = garnishParent * sim.garnish.transform;

    mainScene.trayPosition = ToFloat3(trayWorld.position);
    mainScene.bowlPosition = ToFloat3(spoonWorld.position);
    mainScene.handleAxis = ToFloat3(spoonWorld.rotation.x);
    mainScene.garnishPosition = ToFloat3(garnishWorld.position + worldUp * 0.161);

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

    hasBite = bool(sim.bite.mesh);
    hasGarnish = sim.garnish.visible;
    meshes.Update(sim);
}

void Renderer::Impl::Prepare(Simulation const& sim, bool refreshReflection) {
    auto const& camera = sim.camera;
    auto projection = XMMatrixPerspectiveFovRH(float(2 * atan(0.5 * camera.span / Camera::distance)),
                                               float(camera.aspect), 1, 65);
    mainScene.viewProjection = StoreMatrix(
        XMMatrixLookAtRH(LoadVector(camera.eye), LoadVector(camera.lookAt), LoadVector(worldUp)) * projection);
    mainScene.cameraPosition = ToFloat3(camera.eye);
    mainScene.now = float(sim.time);
    mainScene.mainPass = 1;

    Transform spoonWorld = Transform{sim.tray.position} * sim.spoon.pose.ToTransform();
    PrepareDeformation(sim.pudding, sim.bite);
    PrepareObjects(sim, spoonWorld);

    auto mirrorPoint = [&](Vec3d worldPoint) {
        worldPoint.y = 2 * (sim.tray.position.y + 0.038) - worldPoint.y;
        return worldPoint;
    };
    Vec3d mirrorEye = mirrorPoint(camera.eye);
    mainScene.mirrorMatrix = StoreMatrix(
        XMMatrixLookAtRH(LoadVector(mirrorEye), LoadVector(mirrorPoint(camera.lookAt)), LoadVector(-worldUp))
        * projection);
    mirrorScene = mainScene;
    mirrorScene.mainPass = 0;
    mirrorScene.viewportBottomLeft.y = float(mirrorTexture.texture.GetDesc().Height);
    mirrorScene.cameraPosition = ToFloat3(mirrorEye);
    mirrorScene.viewProjection = mainScene.mirrorMatrix;

    shadowScene = mainScene;
    shadowScene.mainPass = 0;
    shadowScene.viewProjection = mainScene.shadowMatrix;

    bakeRoomAtlas = firstFrame;
    if (firstFrame) {
        BuildCubeCameras(mainScene, roomCameras, {0, 1.05, 0}, 0.06f);
    }
    refreshSpoonAtlas = firstFrame || refreshReflection;
    if (refreshSpoonAtlas) {
        BuildCubeCameras(mainScene, spoonCameras, spoonWorld.position + worldUp * 0.22, 0.065f);
    }
    firstFrame = false;
    lens.aperture = float(0.031 * std::min(1.12, 5.24 / camera.span));
}

void Renderer::Impl::BindSceneTextures(Pass pass) {
    if (pass == Pass::Shadow) {
        return;
    }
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
    bool isShadowPass = pass == Pass::Shadow;
    meshes.pudding.Draw(isShadowPass ? pipelines.puddingDepth : pipelines.pudding, scene, puddingObject);
    if (!hasBite || pass == Pass::SpoonEnvironment) {
        return;
    }
    meshes.bite.Draw(isShadowPass ? pipelines.depth : pipelines.pudding, scene, biteObject);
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

void Renderer::Impl::SubmitBackground(SceneConstants const& scene) {
    meshes.branches.Draw(pipelines.branches, scene, world);
    meshes.needles.Draw(pipelines.needles, scene, world);
    meshes.holly.Draw(pipelines.holly, scene, world);
    meshes.bulbs.Draw(pipelines.bulbs, scene, world);
    meshes.linen.Draw(pipelines.linen, scene, world);
    meshes.desk.Draw(pipelines.wood, scene, world);
    meshes.sky.Draw(pipelines.sky, scene, world);

    DX12SetBlend(additive);
    DX12SetDepth(true, false, D3D12_COMPARISON_FUNC_LESS_EQUAL);
    meshes.glows.Draw(pipelines.glow, scene, world);
    DX12SetBlend(opaque);
    DX12SetDepth(true, true, D3D12_COMPARISON_FUNC_LESS_EQUAL);
}

void Renderer::Impl::Submit(Pass pass, SceneConstants const& scene) {
    BindSceneTextures(pass);
    if (pass == Pass::RoomEnvironment) {
        SubmitBackground(scene);
        return;
    }

    // The spoon's own environment excludes the spoon and everything it carries.
    SubmitPudding(pass, scene);
    SubmitGarnish(pass, scene);
    SubmitSpoon(pass, scene);
    if (pass == Pass::Shadow || pass == Pass::PlanarReflection) {
        return;
    }

    SubmitTableware(scene);
    SubmitBackground(scene);
}

void Renderer::Impl::DrawEnvironment(Pass pass, Texture& target, CubeCameras const& faces) {
    BeginPass(target.texture);
    for (int i = 0; i < int(faces.size()); ++i) {
        DX12Viewport(cubeFaceSize, cubeFaceSize, (i % 3) * cubeFaceSize, (i / 3) * cubeFaceSize);
        Submit(pass, faces[i]);
    }
    FinishPass(target);
}

void Renderer::Impl::DrawShadowMap() {
    BeginPass(shadowMap.texture, {255, 255, 255, 255});
    Submit(Pass::Shadow, shadowScene);
}

void Renderer::Impl::DrawPlanarReflection() {
    BeginPass(mirrorTexture.texture);
    Submit(Pass::PlanarReflection, mirrorScene);
    FinishPass(mirrorTexture);
}

void Renderer::Impl::DrawMainScene() {
    BeginPass(hdrFrame.texture);
    Submit(Pass::Main, mainScene);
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

void Renderer::Init(SceneAssets& assets) {
    impl->Init(assets);
}

void Renderer::Resize(int width, int height) {
    auto& renderer = *impl;
    double renderScale = std::min(1.18, sqrt(3100000.0 / (double(width) * height)));
    UINT renderWidth = std::max(1u, UINT(width * renderScale));
    UINT renderHeight = std::max(1u, UINT(height * renderScale));
    InitTarget(renderer.hdrFrame, renderWidth, renderHeight, 5);
    InitTarget(renderer.mirrorTexture, UINT(round(renderWidth * 0.58)), UINT(round(renderHeight * 0.58)), 4);
    // Run the lens filter at scene resolution; the overlay pass resamples to window size.
    InitTarget(renderer.postFrame, renderWidth, renderHeight, 6, rgba8);
    renderer.lens.size = {float(renderWidth), float(renderHeight)};
    renderer.mainScene.viewportBottomLeft.y = float(renderHeight);
    DX12ClearTarget(renderer.postFrame.texture, std::array<float, 4>{}.data());
}

void Renderer::Update(Simulation const& sim, FrameChanges changes) {
    impl->redraw = changes.redraw;
    if (changes.redraw) {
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
