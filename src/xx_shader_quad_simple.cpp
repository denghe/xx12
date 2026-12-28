#include "xx_gamebase.h"
#include "shaders/quad_simple.vs.h"
#include "shaders/quad_simple.ps.h"

namespace xx {
namespace {
    constexpr XY quadSimpleCorners[4] = { { 0,0 }, { 0,1 }, { 1,0 }, { 1,1 } };
    constexpr Shader_QuadSimpleExtra dummySimpleExtra{};

    bool IsZeroSimpleColor(RGBA8 c) {
        return c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0;
    }
}

void Shader_QuadSimple::Init() {
    pipeline.Init(g_shader_quad_simple_vs, g_shader_quad_simple_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::SRV(0, D3D12_SHADER_VISIBILITY_VERTEX, 0),
        DX12Binding::SRV(1, D3D12_SHADER_VISIBILITY_VERTEX, 0),
        DX12Binding::BindlessTextures(0, 1, D3D12_SHADER_VISIBILITY_ALL),
        DX12Binding::BindlessSamplers(0, 1, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,false,0},
        {"POSSCALE",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,offsetof(Shader_QuadData, pos),true,1},
        {"RECT",0,DXGI_FORMAT_R16G16B16A16_UINT,1,offsetof(Shader_QuadData, texRect),true,1},
        {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,1,offsetof(Shader_QuadData, color),true,1},
        {"ROT",0,DXGI_FORMAT_R32_FLOAT,1,offsetof(Shader_QuadData, radians),true,1}
    }, sizeof(XY), sizeof(Shader_QuadData));
    pipeline.UpdateVertices(quadSimpleCorners, 4);
    extras.reserve(256);
}

void Shader_QuadSimple::Begin() {
    assert(!GameBase::instance->shader && !lastTexture && count == 0 && !mappedData);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize);
    DX12BeginBindlessBatch(0);
    bindlessPageId = DX12GetBindlessPageId();
    extras.clear();
}

void Shader_QuadSimple::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
    mappedData = nullptr;
    mappedMeta = nullptr;
    extras.clear();
}

void Shader_QuadSimple::Commit() {
    if (!count) return;
    if (extras.empty()) {
        pipeline.SetBufferData(1, &dummySimpleExtra, sizeof(Shader_QuadSimpleExtra));
    } else {
        pipeline.SetBufferData(1, extras.data(), static_cast<UINT>(extras.size() * sizeof(Shader_QuadSimpleExtra)));
    }
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    mappedData = nullptr;
    mappedMeta = nullptr;
    lastTexture = nullptr;
    lastBindless = {};
    extras.clear();
    count = 0;
}

uint32_t Shader_QuadSimple::AllocExtra(Shader_QuadSimpleExtra const& extra) {
    extras.push_back(extra);
    return static_cast<uint32_t>(extras.size()); // 1-based; 0 means "no extra"
}

Shader_QuadData* Shader_QuadSimple::Alloc(Texture* texture, int32_t num_,
    QuadAnchorMode anchorMode_, Shader_QuadSimpleExtra const* extra_) {
    assert(GameBase::instance->shader == this && texture && num_ > 0 && num_ <= maxNums);
    if (count + num_ > batchCap) {
        if (count) {
            Commit();
            if (batchCap < maxNums) batchCap = std::min(maxNums, batchCap * 2);
        }
        if (num_ > batchCap) batchCap = std::min(maxNums, num_);
    }
    if (!mappedData) {
        mappedData = static_cast<Shader_QuadData*>(pipeline.MapInstances(static_cast<UINT>(batchCap)));
        mappedMeta = static_cast<Shader_QuadMeta*>(pipeline.MapBufferData(0, static_cast<UINT>(batchCap * sizeof(Shader_QuadMeta))));
    }
    if (lastTexture != texture) {
        if (texture->bindlessPage != bindlessPageId || !bindlessPageId) {
            if (!DX12CanReserveBindless(1)) {
                Commit();
                DX12BeginBindlessBatch(1);
                bindlessPageId = DX12GetBindlessPageId();
                mappedData = static_cast<Shader_QuadData*>(pipeline.MapInstances(static_cast<UINT>(batchCap)));
                mappedMeta = static_cast<Shader_QuadMeta*>(pipeline.MapBufferData(0, static_cast<UINT>(batchCap * sizeof(Shader_QuadMeta))));
            }
            lastBindless = DX12RegisterBindlessTexture(*texture);
            texture->bindlessPage = bindlessPageId;
            texture->bindless = lastBindless;
        } else {
            lastBindless = texture->bindless;
        }
        lastTexture = texture;
    }
    uint32_t extraIdx = extra_ ? AllocExtra(*extra_) : 0u;
    Shader_QuadMeta meta{
        Shader_QuadMeta::PackTex(lastBindless.srv, lastBindless.sampler, QuadMode::Normal),
        Shader_QuadMeta::PackExtra(extraIdx, anchorMode_)
    };
    std::fill_n(mappedMeta + count, num_, meta);
    auto out = mappedData + count;
    count += num_;
    return out;
}

void Shader_QuadSimple::Draw(Texture* texture, UVRect rect_, XY pos_, XY anchor_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 addColor_) {
    auto anchorMode = ClassifyQuadAnchor(anchor_);
    if (anchorMode == QuadAnchorMode::Custom || colorMult_ != 1.f || !IsZeroSimpleColor(addColor_)) {
        Shader_QuadSimpleExtra ex;
        ex.anchor = anchor_;
        ex.colorMult = colorMult_;
        ex.addColor = addColor_;
        Alloc(texture, 1, anchorMode, &ex)->Fill(rect_, pos_, scale_, radians_, color_);
        return;
    }
    Alloc(texture, 1, anchorMode)->Fill(rect_, pos_, scale_, radians_, color_);
}

void Shader_QuadSimple::DrawFrame(Frame& frame_, XY pos_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 addColor_) {
    Draw(frame_.tex.pointer, frame_, pos_, frame_.anchor, scale_, radians_, colorMult_, color_, addColor_);
}

}
