#include "renderer.h"
#include <DirectXMath.h>
#include <bit>
#include <stdexcept>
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
using Mat = XMFLOAT4X4;
constexpr auto rgba16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
constexpr auto rgba8 = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr BlendState opaque{BlendFactor::One, BlendFactor::Zero};
constexpr BlendState additive{BlendFactor::One, BlendFactor::One};

XMVECTOR vector(Vec p, float w = 0) {
    return XMVectorSet(float(p.x), float(p.y), float(p.z), w);
}
Mat matrix(FXMMATRIX m) {
    Mat out;
    XMStoreFloat4x4(&out, m);
    return out;
}
Mat matrix(Transform t) {
    return matrix(XMMATRIX(vector(t.r.x), vector(t.r.y), vector(t.r.z), vector(t.p, 1)));
}

struct alignas(16) Scene {
    Mat view, shade, mirror;
    Float3 eye;
    float capture{};
    Float3 root;
    float now{};
    Float3 bowl;
    float ripple{};
    Float3 axis;
    float settle{};
    Float3 fruit;
    float focus = 11.055f;
    XMFLOAT4 sway[9]{};
    Float3 press;
    float pressure{};
    Float3 push;
    float mainPass{};
    Float3 jiggle;
    float jiggleW{};
    Float3 pivot;
    float warp{};
    XMFLOAT2 viewportBottomLeft{};
};
struct Object {
    Mat model = matrix(Transform{});
    float piece{}, hasFruit{}, type{}, pad{};
};
static_assert(sizeof(Scene) == 496 && sizeof(Object) == 80 && sizeof(Screen) == 64);

struct Buffer {
    DX12Buffer vertices, indices;
    UINT count{};
    void upload(Mesh const& mesh) {
        count = UINT(mesh.indices.size());
        if (!count) return;
        auto bytes = UINT(mesh.vertices.size() * sizeof(Vertex));
        vertices.Init(bytes);
        vertices.Upload(mesh.vertices.data(), bytes);
        indices.Init(count * 4);
        indices.Upload(mesh.indices.data(), count * 4);
    }
    void draw(Pipeline& pipeline, Scene const& scene, Object const& obj) const {
        if (!count) return;
        pipeline.SetConstants(0, &scene, sizeof(scene));
        pipeline.SetConstants(1, &obj, sizeof(obj));
        pipeline.SetVertexBuffer(vertices, sizeof(Vertex));
        pipeline.SetIndexBuffer(indices, DXGI_FORMAT_R32_UINT);
        pipeline.Bind();
        pipeline.DrawIndexed(count);
    }
};

void meshPipeline(Pipeline& p, DX12Bytecode vs, DX12Bytecode ps) {
    p.Init(vs, ps,
           {Binding::CBV(0, D3D12_SHADER_VISIBILITY_ALL), Binding::CBV(1, D3D12_SHADER_VISIBILITY_ALL),
            Binding::Texture(0), Binding::Sampler(0), Binding::Texture(1), Binding::Sampler(1), Binding::Texture(2),
            Binding::Sampler(2), Binding::Texture(3), Binding::Texture(4)},
           {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, false},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, false},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, false},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 32, false}},
           sizeof(Vertex));
}

void screenPipeline(Pipeline& p, DX12Bytecode ps) {
    p.Init(shaderScreenVS, ps,
           {Binding::CBV(0, D3D12_SHADER_VISIBILITY_PIXEL), Binding::Texture(0), Binding::Sampler(0),
            Binding::Texture(1), Binding::Sampler(1)});
}

D3D12_SAMPLER_DESC sampler(bool wrap = false, bool nearest = false) {
    D3D12_SAMPLER_DESC d{};
    d.Filter = nearest ? D3D12_FILTER_MIN_MAG_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    d.AddressU = d.AddressV = d.AddressW =
        wrap ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    d.MaxAnisotropy = 1;
    d.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    d.MaxLOD = D3D12_FLOAT32_MAX;
    return d;
}

void target(Texture& tex, UINT w, UINT h, UINT levels, DXGI_FORMAT format = rgba16) {
    tex.texture.Init(w, h, format, true, 1, {0, 0, 0, 0}, std::min(levels, UINT(std::bit_width(std::max(w, h)))));
    tex.sampler = sampler();
}

void beginPass(DX12Texture const& target, bool shadow = false) {
    DX12BindRenderTarget(target);
    DX12Clear(shadow ? RGBA8{255, 255, 255, 255} : RGBA8{0, 0, 0, 0});
    if (!DX12DepthTestBegin()) throw std::runtime_error("3D depth buffer unavailable");
    DX12SetDepth(true, true, D3D12_COMPARISON_FUNC_LESS_EQUAL);
    DX12SetRasterizer(D3D12_CULL_MODE_NONE, true);
    DX12SetBlend(opaque);
}

void finish(Texture& tex) {
    DX12BindBackBuffer();
    tex.TryGenerateMipmap(tex.texture.GetDesc().MipLevels);
}

void fullscreen(Pipeline& p, Screen const& data, Texture const& source, DX12Texture const& other) {
    DX12SetBlend(opaque);
    DX12SetRasterizer();
    DX12BindTexture(0, source);
    DX12BindTexture(1, other, sampler(false, true));
    p.SetConstants(0, &data, sizeof(data));
    p.Bind();
    p.Draw(3);
}

enum class Pass { Room, Shadow, Mirror, Silver, Main };
} // namespace

struct Renderer::Impl {
    Pipeline depth, foodDepth, food, china, pool, silver, fruit, wood, cloth, sky, forest, branch, holly, bulb,
        glow, post, overlay;
    Buffer plate, syrup, spoon, leaves, berries, calyx, sugar, gold, desk, linen, dome, needles, branches, red,
        bulbs, glows;
    Buffer gel, bite;
    std::weak_ptr<Mesh const> uploadedGel, uploadedBite;
    Texture noise, shadow, room, silverRoom, mirror, frame, photo;
    Screen lens;
    Scene camera, light, reflection, roomCameras[6], silverCameras[6];
    Object world, tray, bowl, body, piece;
    Object garnish[5];
    bool render{}, bakeRoom{}, updateSilver{}, hasBite{}, hasFruit{}, first = true;

    void init(Set& set);
    void prepare(Simulation& sim);
    void submit(Pass pass, Scene const& scene);
    void capture(Pass pass, Texture& target, Scene const* faces);
};

void Renderer::Impl::init(Set& set) {
    meshPipeline(depth, shaderMeshVS, shaderShadowPS);
    meshPipeline(foodDepth, shaderFoodVS, shaderShadowPS);
    meshPipeline(food, shaderFoodVS, shaderFoodPS);
    meshPipeline(china, shaderMeshVS, shaderChinaPS);
    meshPipeline(pool, shaderMeshVS, shaderPoolPS);
    meshPipeline(silver, shaderMeshVS, shaderSilverPS);
    meshPipeline(fruit, shaderFruitVS, shaderFruitPS);
    meshPipeline(wood, shaderMeshVS, shaderWoodPS);
    meshPipeline(cloth, shaderMeshVS, shaderLinenPS);
    meshPipeline(sky, shaderMeshVS, shaderSkyPS);
    meshPipeline(forest, shaderMeshVS, shaderNeedlesPS);
    meshPipeline(branch, shaderMeshVS, shaderBranchPS);
    meshPipeline(holly, shaderMeshVS, shaderHollyPS);
    meshPipeline(bulb, shaderMeshVS, shaderBulbPS);
    meshPipeline(glow, shaderGlowVS, shaderGlowPS);
    screenPipeline(post, shaderPostPS);
    screenPipeline(overlay, shaderOverlayPS);

    // Bake the static scene once. Keep CPU triangles only for ray picking.
    auto upload = [](Buffer& dst, Mesh& src) {
        dst.upload(src);
        src = {};
    };
    upload(plate, set.plate);
    upload(syrup, set.pool);
    spoon.upload(set.spoon);
    upload(leaves, set.leaves);
    upload(berries, set.berries);
    upload(calyx, set.calyx);
    upload(sugar, set.sugar);
    upload(gold, set.gold);
    upload(desk, set.desk);
    upload(linen, set.linen);
    upload(dome, set.sky);
    upload(needles, set.needles);
    upload(branches, set.branches);
    upload(red, set.holly);
    upload(bulbs, set.bulbs);
    upload(glows, set.glows);

    std::vector<uint8_t> pixels(64 * 66 * 64 * 4);
    for (int z = 0; z < 64; ++z)
        for (int row = 0; row < 66; ++row) {
            auto src = set.noise.data() + (z * 64 + (row + 63) % 64) * 256;
            std::memcpy(pixels.data() + (z * 66 + row) * 256, src, 256);
        }
    set.noise.clear();
    noise.texture.Init(64, 66 * 64, rgba8);
    noise.texture.Upload(pixels.data(), 256);
    noise.sampler = sampler(true);
    shadow.texture.Init(1024, 1024, DXGI_FORMAT_R32_FLOAT, true, 1, {255, 255, 255, 255});
    shadow.sampler = sampler(false, true);
    target(room, 768, 512, 9);
    target(silverRoom, 768, 512, 9);
    Vec sun{-7.4, 6.04, -2.96};
    camera.shade = matrix(XMMatrixLookAtRH(vector(sun), XMVectorZero(), vector(up)) *
                          XMMatrixOrthographicRH(9.72f, 9.72f, 1, 19));
}

namespace {
void cubeCameras(Scene const& base, Scene* faces, Vec p, float nearPlane) {
    constexpr Vec directions[] = {{1, 0, 0}, {-1, 0, 0}, up, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    auto projection = XMMatrixPerspectiveFovRH(XM_PIDIV2, 1, nearPlane, 64);
    for (int i = 0; i < 6; ++i) {
        Vec d = directions[i], v = d.y == 0 ? up : Vec{0, 0, -d.y};
        auto& s = faces[i];
        s = base;
        s.eye = p;
        s.capture = 1;
        s.mainPass = 0;
        s.viewportBottomLeft = {256.f * (i % 3), 256.f * (i / 3 + 1)};
        s.view = matrix(XMMatrixLookToRH(vector(p), vector(d), vector(v)) * projection);
    }
}
} // namespace

void Renderer::Impl::prepare(Simulation& sim) {
    auto const& c = sim.camera;
    auto projection = XMMatrixPerspectiveFovRH(float(2 * atan(.5 * c.span / 11.8)), float(c.aspect), 1, 65);
    camera.view = matrix(XMMatrixLookAtRH(vector(c.eye), vector(c.look), vector(up)) * projection);
    camera.eye = c.eye;
    camera.root = sim.tray;
    camera.now = float(sim.time);
    camera.ripple = float(sim.ripple);
    camera.settle = float(sim.settle);
    camera.press = sim.press;
    camera.pressure = float(sim.pressure);
    camera.push = sim.push;
    camera.jiggle = sim.jiggle;
    camera.jiggleW = float(sim.jiggleW);
    camera.pivot = sim.pivot;
    camera.warp = float(sim.warp);
    camera.mainPass = 1;
    for (int i = 1; i <= 8; ++i) {
        camera.sway[i] = {float(sim.pos[i].x), float(sim.compression * (.81 + .19 * i / 8)), float(sim.pos[i].z),
                          float(sim.shear)};
    }

    Transform origin{sim.tray}, spoonTransform = origin * sim.spoon.transform();
    Transform cut = origin * sim.morsel, decoration = (sim.fruitOnBite ? cut : origin) * sim.garnish;
    camera.bowl = spoonTransform.p;
    camera.axis = spoonTransform.r.x;
    camera.fruit = decoration.p + up * .161;
    tray.model = matrix(origin);
    bowl.model = matrix(spoonTransform);
    body = {tray.model, 0, float(sim.fruitVisible && !sim.fruitOnBite)};
    piece = {matrix(cut), 1, float(sim.fruitVisible && sim.fruitOnBite)};
    for (int i = 0; i < 5; ++i)
        garnish[i] = {matrix(decoration), 0, 0, float(i)};
    hasBite = bool(sim.bite);
    hasFruit = sim.fruitVisible;
    if (uploadedGel.lock() != sim.gel) {
        gel.upload(*sim.gel);
        uploadedGel = sim.gel;
    }
    if (hasBite && uploadedBite.lock() != sim.bite) {
        bite.upload(*sim.bite);
        uploadedBite = sim.bite;
    }

    auto mirrorPoint = [&](Vec p) {
        p.y = 2 * (sim.tray.y + .038) - p.y;
        return p;
    };
    Vec eye = mirrorPoint(c.eye);
    camera.mirror = matrix(XMMatrixLookAtRH(vector(eye), vector(mirrorPoint(c.look)), vector(-up)) * projection);
    reflection = camera;
    reflection.mainPass = 0;
    reflection.viewportBottomLeft.y = float(mirror.texture.GetDesc().Height);
    reflection.eye = eye;
    reflection.view = camera.mirror;
    light = camera;
    light.mainPass = 0;
    light.view = camera.shade;
    bakeRoom = first;
    if (first) cubeCameras(camera, roomCameras, {0, 1.05, 0}, .06f);
    updateSilver = first || (sim.dirtyEnv && sim.phase != Phase::Press);
    if (updateSilver) {
        cubeCameras(camera, silverCameras, spoonTransform.p + up * .22, .065f);
        sim.dirtyEnv = false;
    }
    first = false;
    lens.aperture = float(.031 * std::min(1.12, 5.24 / c.span));
}

void Renderer::Impl::submit(Pass pass, Scene const& scene) {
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
        gel.draw(zOnly ? foodDepth : food, scene, body);
        if (hasBite && !environment) bite.draw(zOnly ? depth : food, scene, piece);
        if (hasFruit && !(environment && piece.hasFruit)) {
            auto& material = zOnly ? depth : fruit;
            berries.draw(material, scene, garnish[0]);
            leaves.draw(material, scene, garnish[1]);
            calyx.draw(material, scene, garnish[2]);
            sugar.draw(material, scene, garnish[3]);
            gold.draw(material, scene, garnish[4]);
        }
        if (!environment) spoon.draw(zOnly ? depth : silver, scene, bowl);
        if (zOnly || pass == Pass::Mirror) return;
        syrup.draw(pool, scene, tray);
        plate.draw(china, scene, tray);
    }
    branches.draw(branch, scene, world);
    needles.draw(forest, scene, world);
    red.draw(holly, scene, world);
    bulbs.draw(bulb, scene, world);
    linen.draw(cloth, scene, world);
    desk.draw(wood, scene, world);
    dome.draw(sky, scene, world);
    DX12SetBlend(additive);
    DX12SetDepth(true, false, D3D12_COMPARISON_FUNC_LESS_EQUAL);
    glows.draw(glow, scene, world);
    DX12SetBlend(opaque);
    DX12SetDepth(true, true, D3D12_COMPARISON_FUNC_LESS_EQUAL);
}

void Renderer::Impl::capture(Pass pass, Texture& target, Scene const* faces) {
    beginPass(target.texture);
    for (int i = 0; i < 6; ++i) {
        DX12Viewport(256, 256, (i % 3) * 256, (i / 3) * 256);
        submit(pass, faces[i]);
    }
    finish(target);
}

Renderer::Renderer() : impl(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;
void Renderer::init(Set& set) {
    impl->init(set);
}

void Renderer::resize(int w, int h) {
    auto& p = *impl;
    double pix = std::min(1.18, sqrt(3100000. / (double(w) * h)));
    UINT ww = std::max(1u, UINT(w * pix)), hh = std::max(1u, UINT(h * pix));
    target(p.frame, ww, hh, 5);
    target(p.mirror, UINT(round(ww * .58)), UINT(round(hh * .58)), 4);
    // Run the lens filter at the canvas resolution before browser-style resampling.
    target(p.photo, ww, hh, 6, rgba8);
    p.lens.width = float(ww);
    p.lens.height = float(hh);
    p.camera.viewportBottomLeft.y = float(hh);
    DX12ClearTarget(p.photo.texture, std::array<float, 4>{}.data());
}

void Renderer::update(Simulation& sim, bool changed) {
    impl->render = changed;
    if (changed) impl->prepare(sim);
}

void Renderer::draw(Hud const& hud) const {
    auto& p = *impl;
    if (p.render) {
        if (p.bakeRoom) p.capture(Pass::Room, p.room, p.roomCameras);
        beginPass(p.shadow.texture, true);
        p.submit(Pass::Shadow, p.light);
        beginPass(p.mirror.texture);
        p.submit(Pass::Mirror, p.reflection);
        finish(p.mirror);
        if (p.updateSilver) p.capture(Pass::Silver, p.silverRoom, p.silverCameras);
        beginPass(p.frame.texture);
        p.submit(Pass::Main, p.camera);
        finish(p.frame);

        DX12BindRenderTarget(p.photo.texture);
        fullscreen(p.post, p.lens, p.frame, p.frame.texture);
        finish(p.photo);
    }
    DX12BindBackBuffer();
    fullscreen(p.overlay, hud.screen, p.photo, hud.texture);
    DX12UnbindShaderResources();
    DX12SetBlend({});
}
} // namespace cake
