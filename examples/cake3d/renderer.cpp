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
#include "FoodVS.h"
#include "FruitVS.h"
#include "GlowVS.h"
#include "ShadowPS.h"
#include "FoodPS.h"
#include "ChinaPS.h"
#include "PoolPS.h"
#include "SilverPS.h"
#include "FruitPS.h"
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

XMVECTOR LoadVector(Vec3d p, float w = 0) {
    return xx::LoadFloat3(ToFloat3(p), w);
}
xx::Float4x4 StoreMatrix(FXMMATRIX m) {
    xx::Float4x4 out;
    XMStoreFloat4x4(&out, m);
    return out;
}
xx::Float4x4 StoreMatrix(Transform t) {
    return StoreMatrix(XMMATRIX(LoadVector(t.rotation.x), LoadVector(t.rotation.y), LoadVector(t.rotation.z),
                                LoadVector(t.position, 1)));
}

struct alignas(16) SceneConstants {
    xx::Float4x4 viewProjection, shadeMatrix, mirrorMatrix;
    xx::Float3 cameraPosition;
    float capture{};
    xx::Float3 root;
    float now{};
    xx::Float3 bowlPos;
    float ripple{};
    xx::Float3 handleAxis;
    float settle{};
    xx::Float3 fruit;
    float focus = ScreenConstants::defaultFocus;
    xx::Float4 sway[PuddingState::layerCount]{};
    xx::Float4 press;
    xx::Float3 push;
    float mainPass{};
    xx::Float4 pieceJiggle;
    xx::Float3 pivot;
    float warp{};
    XMFLOAT2 viewportBottomLeft{};
};
struct ObjectConstants {
    xx::Float4x4 modelMatrix = StoreMatrix(Transform{});
    float piece{}, hasFruit{}, type{}, pad{};
};
using CubeCameras = std::array<SceneConstants, 6>;

static_assert(sizeof(SceneConstants) == 496);
static_assert(sizeof(ObjectConstants) == 80);
static_assert(sizeof(ScreenConstants) == 64);
static_assert(offsetof(SceneConstants, sway) == 272 && offsetof(SceneConstants, press) == 416);
static_assert(offsetof(SceneConstants, pieceJiggle) == 448 && offsetof(SceneConstants, viewportBottomLeft) == 480);
static_assert(offsetof(ObjectConstants, piece) == 64);
static_assert(offsetof(ScreenConstants, dock) == 16 && offsetof(ScreenConstants, tools) == 32);

struct MeshBuffer {
    DX12Buffer vertices, indices;
    UINT count{};
    void Upload(Mesh const& mesh) {
        count = UINT(mesh.indices.size());
        if (!count) return;
        auto bytes = UINT(mesh.vertices.size() * sizeof(Vertex));
        vertices.Init(bytes);
        vertices.Upload(mesh.vertices.data(), bytes);
        auto indexBytes = UINT(mesh.indices.size() * sizeof(uint32_t));
        indices.Init(indexBytes);
        indices.Upload(mesh.indices.data(), indexBytes);
    }
    void Draw(Pipeline& pipeline, SceneConstants const& scene, ObjectConstants const& obj) const {
        if (!count) return;
        pipeline.SetConstants(0, &scene, sizeof(scene));
        pipeline.SetConstants(1, &obj, sizeof(obj));
        pipeline.SetVertexBuffer(vertices, sizeof(Vertex));
        pipeline.SetIndexBuffer(indices, DXGI_FORMAT_R32_UINT);
        pipeline.Bind();
        pipeline.DrawIndexed(count);
    }
};

void InitMeshPipeline(Pipeline& p, DX12Bytecode vs, DX12Bytecode ps) {
    p.Init(vs, ps,
           {Binding::CBV(0, D3D12_SHADER_VISIBILITY_ALL), Binding::CBV(1, D3D12_SHADER_VISIBILITY_ALL),
            Binding::Texture(0), Binding::Sampler(0), Binding::Texture(1), Binding::Sampler(1), Binding::Texture(2),
            Binding::Sampler(2), Binding::Texture(3), Binding::Texture(4)},
           {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), false},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal), false},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, u), false},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, color), false}},
           sizeof(Vertex));
}

void InitScreenPipeline(Pipeline& p, DX12Bytecode ps) {
    p.Init(shaderScreenVS, ps,
           {Binding::CBV(0, D3D12_SHADER_VISIBILITY_PIXEL), Binding::Texture(0), Binding::Sampler(0),
            Binding::Texture(1), Binding::Sampler(1)});
}

D3D12_SAMPLER_DESC MakeSampler(bool wrap = false, bool nearest = false) {
    D3D12_SAMPLER_DESC d{};
    d.Filter = nearest ? D3D12_FILTER_MIN_MAG_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    d.AddressU = d.AddressV = d.AddressW =
        wrap ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    d.MaxAnisotropy = 1;
    d.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    d.MaxLOD = D3D12_FLOAT32_MAX;
    return d;
}

void InitTarget(Texture& tex, UINT w, UINT h, UINT levels, DXGI_FORMAT format = rgba16) {
    tex.texture.Init(w, h, format, true, 1, {0, 0, 0, 0}, std::min(levels, UINT(std::bit_width(std::max(w, h)))));
    tex.sampler = MakeSampler();
}

void BeginPass(DX12Texture const& target, bool shadow = false) {
    DX12BindRenderTarget(target);
    DX12Clear(shadow ? RGBA8{255, 255, 255, 255} : RGBA8{0, 0, 0, 0});
    if (!DX12DepthTestBegin()) throw std::runtime_error("3D depth buffer unavailable");
    DX12SetDepth(true, true, D3D12_COMPARISON_FUNC_LESS_EQUAL);
    DX12SetRasterizer(D3D12_CULL_MODE_NONE, true);
    DX12SetBlend(opaque);
}

void FinishPass(Texture& tex) {
    DX12BindBackBuffer();
    tex.TryGenerateMipmap(tex.texture.GetDesc().MipLevels);
}

void DrawFullscreen(Pipeline& p, ScreenConstants const& data, Texture const& source, DX12Texture const& other) {
    DX12SetBlend(opaque);
    DX12SetRasterizer();
    DX12BindTexture(0, source);
    DX12BindTexture(1, other, MakeSampler(false, true));
    p.SetConstants(0, &data, sizeof(data));
    p.Bind();
    p.Draw(3);
}

enum class Pass { Room, Shadow, Mirror, Silver, Main };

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
    Texture noise, shadow, room, silverRoom, mirror, frame, photo;
    ScreenConstants lens;
    SceneConstants mainScene, shadowScene, mirrorScene;
    CubeCameras roomCameras, silverCameras;
    ObjectConstants world, tray, spoonObject, puddingObject, pieceObject;
    ObjectConstants garnish[5];
    bool render{}, bakeRoom{}, updateSilver{}, hasBite{}, hasFruit{}, first = true;

    void Init(SceneAssets& assets);
    void Prepare(Simulation const& sim, bool refreshReflection);
    void PrepareDeformation(PuddingState const& pudding, BiteState const& bite);
    void PrepareObjects(Simulation const& sim, Transform const& spoonTransform);
    void Submit(Pass pass, SceneConstants const& scene);
    void Capture(Pass pass, Texture& target, CubeCameras const& faces);
};

void Pipelines::Init() {
    InitMeshPipeline(depth, shaderMeshVS, shaderShadowPS);
    InitMeshPipeline(puddingDepth, shaderFoodVS, shaderShadowPS);
    InitMeshPipeline(pudding, shaderFoodVS, shaderFoodPS);
    InitMeshPipeline(porcelain, shaderMeshVS, shaderChinaPS);
    InitMeshPipeline(caramel, shaderMeshVS, shaderPoolPS);
    InitMeshPipeline(silver, shaderMeshVS, shaderSilverPS);
    InitMeshPipeline(garnish, shaderFruitVS, shaderFruitPS);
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
    for (int z = 0; z < 64; ++z)
        for (int row = 0; row < 66; ++row) {
            auto src = assets.noise.data() + (z * 64 + (row + 63) % 64) * 256;
            std::memcpy(pixels.data() + (z * 66 + row) * 256, src, 256);
        }
    assets.noise.clear();
    noise.texture.Init(64, 66 * 64, rgba8);
    noise.texture.Upload(pixels.data(), 256);
    noise.sampler = MakeSampler(true);
    shadow.texture.Init(1024, 1024, DXGI_FORMAT_R32_FLOAT, true, 1, {255, 255, 255, 255});
    shadow.sampler = MakeSampler(false, true);
    InitTarget(room, 3 * cubeFaceSize, 2 * cubeFaceSize, 9);
    InitTarget(silverRoom, 3 * cubeFaceSize, 2 * cubeFaceSize, 9);
    Vec3d sun{-7.4, 6.04, -2.96};
    mainScene.shadeMatrix = StoreMatrix(XMMatrixLookAtRH(LoadVector(sun), XMVectorZero(), LoadVector(up)) *
                                        XMMatrixOrthographicRH(9.72f, 9.72f, 1, 19));
}

namespace {
void BuildCubeCameras(SceneConstants const& base, CubeCameras& faces, Vec3d p, float nearPlane) {
    constexpr Vec3d directions[] = {{1, 0, 0}, {-1, 0, 0}, up, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    auto projection = XMMatrixPerspectiveFovRH(XM_PIDIV2, 1, nearPlane, 64);
    for (int i = 0; i < int(faces.size()); ++i) {
        Vec3d d = directions[i], v = d.y == 0 ? up : Vec3d{0, 0, -d.y};
        auto& s = faces[i];
        s = base;
        s.cameraPosition = ToFloat3(p);
        s.capture = 1;
        s.mainPass = 0;
        s.viewportBottomLeft = {float(cubeFaceSize * (i % 3)), float(cubeFaceSize * (i / 3 + 1))};
        s.viewProjection = StoreMatrix(XMMatrixLookToRH(LoadVector(p), LoadVector(d), LoadVector(v)) * projection);
    }
}
} // namespace

void Renderer::Impl::PrepareDeformation(PuddingState const& pudding, BiteState const& bite) {
    mainScene.ripple = float(pudding.ripple);
    mainScene.settle = float(pudding.settle);
    mainScene.press = xx::StoreFloat4(LoadVector(pudding.pressPosition, float(pudding.pressure)));
    mainScene.push = ToFloat3(pudding.push);
    mainScene.pieceJiggle = xx::StoreFloat4(LoadVector(bite.jiggle, float(bite.stretch)));
    mainScene.pivot = ToFloat3(bite.pivot);
    mainScene.warp = float(pudding.warp);
    for (int i = 1; i <= PuddingState::topLayer; ++i) {
        auto offset = pudding.offsets[i];
        double compression = pudding.compression * (.81 + .19 * i / PuddingState::topLayer);
        mainScene.sway[i] = {float(offset.x), float(compression), float(offset.z), float(pudding.shear)};
    }
}

void Renderer::Impl::PrepareObjects(Simulation const& sim, Transform const& spoonTransform) {
    Transform origin{sim.tray.position};
    Transform cut = origin * sim.bite.transform,
              decoration = (sim.garnish.onBite ? cut : origin) * sim.garnish.transform;
    mainScene.root = ToFloat3(origin.position);
    mainScene.bowlPos = ToFloat3(spoonTransform.position);
    mainScene.handleAxis = ToFloat3(spoonTransform.rotation.x);
    mainScene.fruit = ToFloat3(decoration.position + up * .161);
    tray.modelMatrix = StoreMatrix(origin);
    spoonObject.modelMatrix = StoreMatrix(spoonTransform);
    puddingObject = {tray.modelMatrix, 0, float(sim.garnish.visible && !sim.garnish.onBite)};
    pieceObject = {StoreMatrix(cut), 1, float(sim.garnish.visible && sim.garnish.onBite)};
    auto garnishMatrix = StoreMatrix(decoration);
    for (int i = 0; i < 5; ++i)
        garnish[i] = {garnishMatrix, 0, 0, float(i)};
    hasBite = bool(sim.bite.mesh);
    hasFruit = sim.garnish.visible;
    meshes.Update(sim);
}

void Renderer::Impl::Prepare(Simulation const& sim, bool refreshReflection) {
    auto const& c = sim.camera;
    auto projection =
        XMMatrixPerspectiveFovRH(float(2 * atan(.5 * c.span / Camera::distance)), float(c.aspect), 1, 65);
    mainScene.viewProjection =
        StoreMatrix(XMMatrixLookAtRH(LoadVector(c.eye), LoadVector(c.lookAt), LoadVector(up)) * projection);
    mainScene.cameraPosition = ToFloat3(c.eye);
    mainScene.now = float(sim.time);
    mainScene.mainPass = 1;
    Transform spoonTransform = Transform{sim.tray.position} * sim.spoon.pose.ToTransform();
    PrepareDeformation(sim.pudding, sim.bite);
    PrepareObjects(sim, spoonTransform);

    auto mirrorPoint = [&](Vec3d p) {
        p.y = 2 * (sim.tray.position.y + .038) - p.y;
        return p;
    };
    Vec3d eye = mirrorPoint(c.eye);
    mainScene.mirrorMatrix = StoreMatrix(
        XMMatrixLookAtRH(LoadVector(eye), LoadVector(mirrorPoint(c.lookAt)), LoadVector(-up)) * projection);
    mirrorScene = mainScene;
    mirrorScene.mainPass = 0;
    mirrorScene.viewportBottomLeft.y = float(mirror.texture.GetDesc().Height);
    mirrorScene.cameraPosition = ToFloat3(eye);
    mirrorScene.viewProjection = mainScene.mirrorMatrix;
    shadowScene = mainScene;
    shadowScene.mainPass = 0;
    shadowScene.viewProjection = mainScene.shadeMatrix;
    bakeRoom = first;
    if (first) BuildCubeCameras(mainScene, roomCameras, {0, 1.05, 0}, .06f);
    updateSilver = first || refreshReflection;
    if (updateSilver) {
        BuildCubeCameras(mainScene, silverCameras, spoonTransform.position + up * .22, .065f);
    }
    first = false;
    lens.aperture = float(.031 * std::min(1.12, 5.24 / c.span));
}

void Renderer::Impl::Submit(Pass pass, SceneConstants const& scene) {
    bool zOnly = pass == Pass::Shadow;
    bool studio = pass == Pass::Room;
    bool environment = pass == Pass::Silver;
    bool main = pass == Pass::Main;
    if (!zOnly) {
        DX12BindTexture(0, noise);
        if (!studio) {
            DX12BindTexture(1, shadow);
            DX12BindTexture(2, room);
            if (main || environment) DX12BindTexture(3, mirror);
            if (!environment) DX12BindTexture(4, silverRoom);
        }
    }
    if (!studio) {
        meshes.pudding.Draw(zOnly ? pipelines.puddingDepth : pipelines.pudding, scene, puddingObject);
        if (hasBite && !environment)
            meshes.bite.Draw(zOnly ? pipelines.depth : pipelines.pudding, scene, pieceObject);
        if (hasFruit && !(environment && pieceObject.hasFruit)) {
            auto& material = zOnly ? pipelines.depth : pipelines.garnish;
            meshes.berries.Draw(material, scene, garnish[0]);
            meshes.leaves.Draw(material, scene, garnish[1]);
            meshes.calyx.Draw(material, scene, garnish[2]);
            meshes.sugar.Draw(material, scene, garnish[3]);
            meshes.gold.Draw(material, scene, garnish[4]);
        }
        if (!environment) meshes.spoon.Draw(zOnly ? pipelines.depth : pipelines.silver, scene, spoonObject);
        if (zOnly || pass == Pass::Mirror) return;
        meshes.caramel.Draw(pipelines.caramel, scene, tray);
        meshes.plate.Draw(pipelines.porcelain, scene, tray);
    }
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

void Renderer::Impl::Capture(Pass pass, Texture& target, CubeCameras const& faces) {
    BeginPass(target.texture);
    for (int i = 0; i < int(faces.size()); ++i) {
        DX12Viewport(cubeFaceSize, cubeFaceSize, (i % 3) * cubeFaceSize, (i / 3) * cubeFaceSize);
        Submit(pass, faces[i]);
    }
    FinishPass(target);
}

Renderer::Renderer() : impl(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;
void Renderer::Init(SceneAssets& assets) {
    impl->Init(assets);
}

void Renderer::Resize(int w, int h) {
    auto& p = *impl;
    double pix = std::min(1.18, sqrt(3100000. / (double(w) * h)));
    UINT ww = std::max(1u, UINT(w * pix)), hh = std::max(1u, UINT(h * pix));
    InitTarget(p.frame, ww, hh, 5);
    InitTarget(p.mirror, UINT(round(ww * .58)), UINT(round(hh * .58)), 4);
    // Run the lens filter at the canvas resolution before browser-style resampling.
    InitTarget(p.photo, ww, hh, 6, rgba8);
    p.lens.size = {float(ww), float(hh)};
    p.mainScene.viewportBottomLeft.y = float(hh);
    DX12ClearTarget(p.photo.texture, std::array<float, 4>{}.data());
}

void Renderer::Update(Simulation const& sim, FrameChanges changes) {
    impl->render = changes.redraw;
    if (changes.redraw) impl->Prepare(sim, changes.refreshReflection);
}

void Renderer::Draw(Hud const& hud) const {
    auto& p = *impl;
    if (p.render) {
        if (p.bakeRoom) p.Capture(Pass::Room, p.room, p.roomCameras);
        BeginPass(p.shadow.texture, true);
        p.Submit(Pass::Shadow, p.shadowScene);
        BeginPass(p.mirror.texture);
        p.Submit(Pass::Mirror, p.mirrorScene);
        FinishPass(p.mirror);
        if (p.updateSilver) p.Capture(Pass::Silver, p.silverRoom, p.silverCameras);
        BeginPass(p.frame.texture);
        p.Submit(Pass::Main, p.mainScene);
        FinishPass(p.frame);

        DX12BindRenderTarget(p.photo.texture);
        DrawFullscreen(p.pipelines.post, p.lens, p.frame, p.frame.texture);
        FinishPass(p.photo);
    }
    DX12BindBackBuffer();
    DrawFullscreen(p.pipelines.overlay, hud.screen, p.photo, hud.texture);
    DX12UnbindShaderResources();
    DX12SetBlend({});
}
} // namespace cake
