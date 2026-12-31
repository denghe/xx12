#include "demo.h"
#include <bit>
#include <stdexcept>
#include "LandVS.h"
#include "ShadowVS.h"
#include "WaterVS.h"
#include "SprayVS.h"
#include "ScreenVS.h"
#include "SandPS.h"
#include "SolidPS.h"
#include "RockPS.h"
#include "ShadowPS.h"
#include "WaterPS.h"
#include "SprayPS.h"
#include "FocusPS.h"
#include "FastWaterVS.h"
#include "FastWaterPS.h"
#include "MaterialPS.h"
#include "FastSandPS.h"
#include "FastRockPS.h"
#include "FastSolidPS.h"

namespace water {
using namespace DirectX;
using namespace xx;

void Camera::set(View v) {
    preset = v;
    V3 offset;
    switch (v) {
    case View::Reef:
        target = {-4.42f, -.125f, 1.24f};
        offset = {-1.35f, 1.58f, 2.29f};
        break;
    case View::Bay:
        target = {0, .06f, .34f};
        offset = {.36f, 11.24f, 10.31f};
        break;
    case View::Inlet:
        target = {-.06f, -.035f, .12f};
        offset = {.32f, 1.62f, 2.42f};
        break;
    }
    yaw = atan2(offset.x, offset.z);
    distance = std::hypot(offset.x, offset.y, offset.z);
    pitchAngle = asin(offset.y / distance);
    zoom = 1.;
    update();
}
void Camera::orbit(float dx, float dy) {
    yaw -= dx * .006;
    pitchAngle = std::clamp(pitchAngle + dy * .005, preset == View::Bay ? .74 : .46, 1.43);
    update();
}
void Camera::wheel(double delta) {
    zoom = std::clamp(zoom * pow(.90, delta), .48, preset == View::Bay ? 1.1 : 1.65);
    update();
}
void Camera::update() {
    double r = distance * zoom;
    eye = {target.x + float(sin(yaw) * cos(pitchAngle) * r), target.y + float(sin(pitchAngle) * r),
           target.z + float(cos(yaw) * cos(pitchAngle) * r)};
}
XMMATRIX Camera::view() const {
    return XMMatrixLookAtRH(XMLoadFloat3(&eye), XMLoadFloat3(&target), XMVectorSet(0, 1, 0, 0));
}
XMMATRIX Camera::projection() {
    return XMMatrixPerspectiveFovRH(XMConvertToRadians(32.1f), 1280.f / 720, .05f, 52);
}
bool Camera::pick(V2 p, double level, V2& result, Matrix const& transform) const {
    // Transform the ray instead of flattening the world-space hit point.
    auto inv = XMMatrixInverse(nullptr, XMLoadFloat4x4(&transform));
    auto ray = XMVectorSet((p.x / 640 - 1) / XMVectorGetX(projection().r[0]),
                           (1 - p.y / 360) / XMVectorGetY(projection().r[1]), -1, 0);
    V3 dir, origin;
    XMStoreFloat3(&dir, XMVector3TransformNormal(ray, XMMatrixInverse(nullptr, view()) * inv));
    XMStoreFloat3(&origin, XMVector3TransformCoord(XMLoadFloat3(&eye), inv));
    if (!std::isfinite(dir.y) || abs(dir.y) < 1e-7) return false;
    double t = (level - origin.y) / dir.y;
    if (t < 0) return false;
    result = {float(origin.x + dir.x * t), float(origin.z + dir.z * t)};
    return true;
}

namespace {
using B = DX12Binding;
using Pipeline = DX12Pipeline;
constexpr auto all = D3D12_SHADER_VISIBILITY_ALL;
constexpr auto rgba16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
struct Scene {
    Matrix viewProjection, view, projection, lightProjection;
    V3 camera;
    float time;
    V2 viewport;
    float waveTime, night;
    V2 buoy, wake;
    V2 splashOrigin;
    float splashAge, heave;
    float level, bedExtent;
    uint32_t storm, tableau;
    uint32_t diving;
    V3 sunDirection;
    V3 sunColor;
    float sunEnergy;
    V3 rimColor;
    float rimEnergy;
    V3 ambientColor;
    float shadowDistance;
    Matrix model, normalMatrix;
};
static_assert(sizeof(Scene) == 528 && offsetof(Scene, diving) == 336);

struct Vertex {
    V3 pos, normal, tint;
    float deform;
};
struct Mesh {
    DX12Buffer vertices, indices;
    UINT count{};
    void upload(std::vector<Vertex> const& v, std::vector<uint32_t> const& i) {
        count = UINT(i.size());
        if (!v.empty()) {
            UINT bytes = UINT(v.size() * sizeof(Vertex));
            vertices.Init(bytes);
            vertices.Upload(v.data(), bytes);
        }
        indices.Init(count * sizeof(uint32_t));
        indices.Upload(i.data(), count * sizeof(uint32_t));
    }
    void draw(Pipeline& p, Scene const& s) const {
        p.SetConstants(0, &s, sizeof(s));
        if (vertices) p.SetVertexBuffer(vertices, sizeof(Vertex));
        p.SetIndexBuffer(indices, DXGI_FORMAT_R32_UINT);
        p.Bind();
        p.DrawIndexed(count);
    }
};
std::vector<uint32_t> gridIndices(int n) {
    std::vector<uint32_t> indices;
    indices.reserve((n - 1) * (n - 1) * 6);
    for (int i = 1; i < n; i++)
        for (int j = 1; j < n; j++) {
            int b = i * n + j;
            for (int k : {b - n - 1, b - 1, b, b - n - 1, b, b - n}) indices.push_back(k);
        }
    return indices;
}
void terrain(Mesh& mesh, Shore const& shore) {
    auto indices = gridIndices(grid);
    std::vector<Vertex> v;
    for (auto p : shore.land) v.push_back({p, {}, {}, 1});
    for (size_t i = 0; i < indices.size(); i += 3) {
        auto a = XMLoadFloat3(&v[indices[i]].pos);
        auto b = XMLoadFloat3(&v[indices[i + 1]].pos);
        auto c = XMLoadFloat3(&v[indices[i + 2]].pos);
        auto normal = XMVector3Normalize(XMVector3Cross(c - a, b - a));
        for (int j = 0; j < 3; j++) {
            auto& n = v[indices[i + j]].normal;
            XMStoreFloat3(&n, XMLoadFloat3(&n) + normal);
        }
    }
    for (auto& vertex : v) XMStoreFloat3(&vertex.normal, XMVector3Normalize(XMLoadFloat3(&vertex.normal)));
    mesh.upload(v, indices);
}

// Bake static sphere transforms once. The two batches reproduce the segment
// and ring counts of the rock and grain SphereMeshes respectively.
template <class Items> void spheres(Mesh& mesh, Items const& items, bool inlet) {
    constexpr bool grains = std::is_same_v<typename Items::value_type, Grain>;
    constexpr int segments = grains ? 6 : 12, rows = grains ? 3 : 7;
    std::vector<Vertex> v;
    std::vector<uint32_t> indices;
    v.reserve(items.size() * (rows + 1) * segments);
    indices.reserve(items.size() * rows * segments * 6);
    for (auto const& item : items) {
        auto rot = XMMatrixRotationRollPitchYaw(grains ? (inlet ? .28f : .2f) : 0.f, item.yaw,
                                                grains ? (inlet ? .13f : .14f) : 0.f);
        auto scale = XMMatrixScalingFromVector(XMLoadFloat3(&item.scale));
        auto transform = grains ? rot * scale : scale * rot;
        auto normal = XMMatrixTranspose(XMMatrixInverse(nullptr, transform));
        V3 tint{};
        if constexpr (grains) tint = item.color;
        auto start = uint32_t(v.size());
        for (int j = 0; j <= rows; j++) {
            float angle = XM_PI * j / rows;
            for (int k = 0; k < segments; k++) {
                float phi = XM_2PI * k / segments;
                auto p = XMVectorSet(sin(phi) * sin(angle), cos(angle), cos(phi) * sin(angle), 0);
                Vertex out{{}, {}, tint, 0};
                XMStoreFloat3(&out.pos, XMVector3TransformNormal(p, transform) + XMLoadFloat3(&item.center));
                XMStoreFloat3(&out.normal, XMVector3Normalize(XMVector3TransformNormal(p, normal)));
                v.push_back(out);
                if (!j) continue;
                auto b = start + j * segments + k, c = start + j * segments + (k + 1) % segments;
                if (j != 1)
                    for (auto id : {b - segments, c - segments, b}) indices.push_back(id);
                if (j != rows)
                    for (auto id : {b, c - segments, c}) indices.push_back(id);
            }
        }
    }
    mesh.upload(v, indices);
}
void initLand(Pipeline& p, DX12Bytecode vs, DX12Bytecode ps) {
    p.Init(vs, ps, {B::CBV(0, all), B::Texture(0, all), B::Sampler(0, all), B::Texture(4), B::Sampler(1),
                   B::Texture(1), B::Sampler(4)},
           {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, false},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, false},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, false},
            {"TEXCOORD", 0, DXGI_FORMAT_R32_FLOAT, 0, 36, false}},
           sizeof(Vertex));
}
void initWater(Pipeline& p, DX12Bytecode vs, DX12Bytecode ps) {
    p.Init(vs, ps,
           {B::CBV(0, all), B::Texture(0, all), B::Texture(1, all), B::Texture(2), B::Texture(3),
            B::Sampler(0, all), B::Sampler(1, all)});
}
void beginDepth(DX12Texture const& target, RGBA8 clear) {
    DX12BindRenderTarget(target);
    DX12Clear(clear);
    if (!DX12DepthTestBegin()) throw std::runtime_error("Depth target unavailable");
}
} // namespace

struct Renderer::Impl {
    struct Geometry {
        Mesh terrain, rocks, grains;
    } land[2];
    Mesh abyss, surface;
    Pipeline sand, rock, solid, shadow, water, spray, focus;
    DX12Texture multisample;
    Texture below, frame, shadowMap;
    Scene scene{};
    struct Focus {
        uint32_t board;
        float centerY;
    } lens{};
    UINT samples = 4;
    RenderMode mode{};
    int outputWidth{}, outputHeight{};
    Texture material;
    Pipeline bake;
    bool fast() const { return mode != RenderMode::Quality; }
    void transparent(Coast const& coast);
};
Renderer::Renderer() : impl(std::make_unique<Impl>()) {
}
Renderer::~Renderer() = default;

void Renderer::setup(Coast const& coast, RenderMode mode) {
    auto& r = *impl;
    r.mode = mode;
    initWater(r.water, r.fast() ? DX12Bytecode(shaderFastWaterVS) : DX12Bytecode(shaderWaterVS),
              r.fast() ? DX12Bytecode(shaderFastWaterPS) : DX12Bytecode(shaderWaterPS));
    initWater(r.spray, shaderSprayVS, shaderSprayPS);
    r.surface.upload({}, gridIndices(322));
    if (r.fast()) {
        r.material.texture.Init(512, 512, DXGI_FORMAT_R8G8B8A8_UNORM, true);
        r.material.SetParm(TextureFilter::Linear, TextureWrap::Repeat);
        r.bake.Init(shaderScreenVS, shaderMaterialPS, {});
        DX12BindRenderTarget(r.material.texture);
        DX12SetBlend(opaque);
        r.bake.Bind();
        r.bake.Draw(3);
        DX12BindBackBuffer();
        DX12SetBlend({});
        if (mode == RenderMode::Overlay) return;
    }
    initLand(r.sand, shaderLandVS, r.fast() ? DX12Bytecode(shaderFastSandPS) : DX12Bytecode(shaderSandPS));
    initLand(r.rock, shaderLandVS, r.fast() ? DX12Bytecode(shaderFastRockPS) : DX12Bytecode(shaderRockPS));
    initLand(r.solid, shaderLandVS, r.fast() ? DX12Bytecode(shaderFastSolidPS) : DX12Bytecode(shaderSolidPS));
    initLand(r.shadow, shaderShadowVS, shaderShadowPS);
    r.focus.Init(shaderScreenVS, shaderFocusPS,
                 {B::CBV(0, D3D12_SHADER_VISIBILITY_PIXEL), B::Texture(0), B::Texture(1), B::Sampler(0)});
    for (int i = 0; i < 2; i++) {
        auto& shore = coast.swash.shores[i];
        terrain(r.land[i].terrain, shore);
        spheres(r.land[i].rocks, shore.rocks, i != 0);
        spheres(r.land[i].grains, shore.grains, i != 0);
    }
    if (r.fast()) {
        r.shadowMap.texture.Init(1024, 1024, DXGI_FORMAT_R32_FLOAT, true, 1, {255, 255, 255, 255});
        r.shadowMap.SetParm(TextureFilter::Nearest);
        return;
    }
    std::vector<Vertex> bottom;
    for (float x : {-45.f, 45.f})
        for (float z : {-45.f, 45.f}) bottom.push_back({{x, -.661f, z}, {0, 1, 0}, color(0x075757), 0});
    r.abyss.upload(bottom, gridIndices(2));
    r.shadowMap.texture.Init(2048, 2048, DXGI_FORMAT_R32_FLOAT, true, 1, {255, 255, 255, 255});
    r.shadowMap.SetParm(TextureFilter::Nearest);
    auto supports = [](DXGI_FORMAT format, UINT samples) {
        D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS support{format, samples};
        return SUCCEEDED(DX12GetDevice()->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &support,
                                                              sizeof(support))) &&
               support.NumQualityLevels;
    };
    while (!supports(rgba16, r.samples) || !supports(DXGI_FORMAT_D32_FLOAT, r.samples)) {
        if (r.samples == 2) throw std::runtime_error("This GPU lacks 2x MSAA for the water render targets");
        r.samples = 2;
    }
}
void Renderer::resize(int width, int height) {
    auto& r = *impl;
    if (r.outputWidth == width && r.outputHeight == height) return;
    r.outputWidth = width;
    r.outputHeight = height;
    if (r.mode == RenderMode::Performance && width > 1920) {
        height = std::max(1, int(std::round(double(height) * 1920 / width)));
        width = 1920;
    }
    r.scene.viewport = {float(width), float(height)};
    if (r.mode == RenderMode::Overlay) return;
    if (r.fast()) {
        r.frame.texture.Init(width, height, DXGI_FORMAT_R8G8B8A8_UNORM, true, 1, {14, 45, 52, 255},
                             std::min(4, std::bit_width(unsigned(std::max(width, height)))));
        r.frame.SetParm(TextureFilter::Linear);
        return;
    }
    r.multisample.Init(width, height, rgba16, true, r.samples, {14, 45, 52, 255});
    r.below.texture.Init(width, height, rgba16);
    r.below.SetParm(TextureFilter::Linear);
    r.frame.texture.Init(width, height, rgba16, true, 1, {},
                         std::min(4, std::bit_width(unsigned(std::max(width, height)))));
    r.frame.SetParm(TextureFilter::Linear);
}
void Renderer::updateWater(Coast const& coast, XMMATRIX view, XMMATRIX proj, double time) {
    auto& s = impl->scene;
    auto model = XMLoadFloat4x4(&coast.transform);
    s.model = coast.transform;
    XMStoreFloat4x4(&s.normalMatrix, XMMatrixTranspose(XMMatrixInverse(nullptr, model)));
    XMStoreFloat4x4(&s.viewProjection, model * view * proj);
    XMStoreFloat4x4(&s.view, view);
    XMStoreFloat4x4(&s.projection, proj);
    XMStoreFloat3(&s.camera, XMMatrixInverse(nullptr, view).r[3]);
    s.time = float(fmod(time, 3600.));
    s.waveTime = float(coast.swash.seconds);
    s.night = float(coast.nightBlend);
    s.buoy = coast.buoy;
    s.wake = coast.wake;
    s.splashOrigin = coast.splashOrigin;
    s.splashAge = float(coast.splashAge);
    s.heave = coast.swash.heave();
    s.level = float(coast.level);
    s.bedExtent = coast.swash.shores[coast.inlet].extent;
    s.storm = coast.storm();
    s.tableau = coast.inlet;
    s.diving = coast.diving;
}

void Renderer::update(Coast const& coast, Camera const& cam, double time, double lightBlend) {
    updateWater(coast, cam.view(), cam.projection(), time);
    auto& s = impl->scene;
    s.camera = cam.eye;
    auto model = XMLoadFloat4x4(&s.model);
    float a = XMConvertToRadians(coast.inlet ? 54.f : 42.f), b = XMConvertToRadians(coast.inlet ? -112.f : -126.f);
    s.sunDirection = {sin(b) * cos(a), sin(a), cos(b) * cos(a)};
    auto light = XMLoadFloat3(&s.sunDirection);
    auto origin = model.r[3];
    float radius = 0;
    for (int i = 0; i < 3; i++) radius = std::max(radius, XMVectorGetX(XMVector3Length(model.r[i])));
    auto lightView = XMMatrixLookAtRH(origin + light * (10.f * radius), origin, XMVectorSet(0, 1, 0, 0));
    XMStoreFloat4x4(&s.lightProjection,
                    lightView * XMMatrixOrthographicRH(14 * radius, 14 * radius, .1f * radius, 20 * radius));
    s.shadowDistance = cam.preset == View::Bay ? 31.f : 12.f;
    auto warm = color(0xffe6c1), cool = color(0x90b5fc);
    XMStoreFloat3(&s.sunColor, XMVectorLerp(XMLoadFloat3(&warm), XMLoadFloat3(&cool), float(lightBlend)));
    if (s.storm) s.sunColor = color(0xc1d9ee);
    s.sunEnergy = float(s.storm ? .48 - lightBlend * .22 : (.69 - lightBlend * .39) * (coast.inlet ? 1.08 : .91));
    s.rimColor = color(s.storm ? 0xcbdffc : 0xffdf9e);
    s.rimEnergy = float(.145 - .09 * lightBlend);
    s.ambientColor = color(0xd0e6f4);
    impl->lens = {!coast.inlet, .52f};
}

void Renderer::Impl::transparent(Coast const& coast) {
    auto& r = *this;
    auto& s = scene;
    auto& swash = coast.swash;
    DX12SetDepth(true, false, D3D12_COMPARISON_FUNC_LESS_EQUAL);
    DX12BindTexture(2, swash.shores[coast.inlet].chart);
    r.surface.draw(r.water, s);
    if (coast.showSpray()) {
        if (r.fast()) DX12BindTexture(1, swash.launches);
        DX12SetBlend({BlendFactor::SrcAlpha, BlendFactor::OneMinusSrcAlpha});
        r.spray.SetConstants(0, &s, sizeof(s));
        r.spray.Bind();
        r.spray.Draw(18, launchWidth * res);
    }
}

void Renderer::drawWater(Coast const& coast) const {
    auto& r = *impl;
    if (!r.fast()) throw std::logic_error("drawWater requires Fast, Performance or Overlay");
    DX12SetRasterizer();
    DX12SetBlend({BlendFactor::One, BlendFactor::OneMinusSrcAlpha});
    DX12BindTexture(0, coast.swash.field(coast.inlet));
    DX12BindTexture(1, r.material);
    r.transparent(coast);
    DX12UnbindShaderResources();
    DX12SetBlend(opaque);
    DX12DepthTestEnd();
}

void Renderer::draw(Coast const& coast, Toolbar const& toolbar, int x, int y) const {
    auto& r = *impl;
    auto& s = r.scene;
    if (r.mode == RenderMode::Overlay) throw std::logic_error("Use drawWater in Overlay mode");
    auto& g = r.land[coast.inlet];
    auto& swash = coast.swash;
    auto bindFlow = [&]() {
        DX12BindTexture(0, swash.field(coast.inlet));
        DX12BindTexture(1, swash.launches);
    };
    DX12SetBlend(opaque);
    beginDepth(r.shadowMap.texture, {255, 255, 255, 255});
    bindFlow();
    g.terrain.draw(r.shadow, s);
    g.rocks.draw(r.shadow, s);
    if (coast.inlet) g.grains.draw(r.shadow, s);

    DX12SetRasterizer(D3D12_CULL_MODE_NONE, false, !r.fast());
    beginDepth(r.fast() ? r.frame.texture : r.multisample, {14, 45, 52, 255});
    bindFlow();
    DX12BindTexture(4, r.shadowMap);
    if (r.fast())
        DX12BindTexture(1, r.material);
    else
        r.abyss.draw(r.solid, s);
    g.terrain.draw(r.sand, s);
    g.rocks.draw(r.rock, s);
    g.grains.draw(r.solid, s);

    if (r.fast()) {
        drawWater(coast);
    } else {
        // Preserve the original colour + depth resolve for full refraction.
        DX12Resolve(r.below.texture, r.multisample);
        DX12BindTexture(3, r.below);
        r.transparent(coast);
        DX12Resolve(r.frame.texture, r.multisample);
    }
    DX12BindBackBuffer();
    DX12SetRasterizer();
    DX12SetBlend(opaque);
    r.frame.TryGenerateMipmap(4);
    DX12Viewport(r.outputWidth, r.outputHeight, x, y);
    DX12BindTexture(0, r.frame);
    DX12BindTexture(1, toolbar.texture);
    r.focus.SetConstants(0, &r.lens, sizeof(r.lens));
    r.focus.Bind();
    r.focus.Draw(3);
    DX12UnbindShaderResources();
    DX12SetBlend({});
    int w, h;
    DX12GetRenderTargetSize(w, h);
    DX12Viewport(w, h);
}
} // namespace water
