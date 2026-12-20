#include "xx_gamebase.h"
#include "shaders/quad.vs.h"
#include "shaders/quad.ps.h"

namespace xx {
namespace {
    constexpr XY quadCorners[4] = { { 0,0 }, { 0,1 }, { 1,0 }, { 1,1 } };
}

void Shader_QuadData::Fill(UVRect rect_, XY pos_, XY anchor_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 addColor_) {
    pos = pos_; anchor = anchor_; scale = scale_; radians = radians_; colorMult = colorMult_; color = color_; addColor = addColor_; texRect = rect_;
}

void Shader_Quad::Init() {
    pipeline.Init(g_shader_quad_vs, g_shader_quad_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::SRV(0, D3D12_SHADER_VISIBILITY_VERTEX, 0),
        DX12Binding::BindlessTextures(0, 1, D3D12_SHADER_VISIBILITY_ALL),
        DX12Binding::BindlessSamplers(0, 1, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,false,0},
        {"POSANCHOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,offsetof(Shader_QuadData, pos),true,1},
        {"SCALE",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,offsetof(Shader_QuadData, scale),true,1},
        {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,1,offsetof(Shader_QuadData, color),true,1},
        {"COLOR",1,DXGI_FORMAT_R8G8B8A8_UNORM,1,offsetof(Shader_QuadData, addColor),true,1},
        {"RECT",0,DXGI_FORMAT_R16G16B16A16_UINT,1,offsetof(Shader_QuadData, texRect),true,1}
    }, sizeof(XY), sizeof(Shader_QuadData));
    pipeline.UpdateVertices(quadCorners, 4);
}

void Shader_Quad::Begin() {
    assert(!GameBase::instance->shader && !lastTexture && count == 0 && !mappedData);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize);
    DX12BeginBindlessBatch(0);
    bindlessPageId = DX12GetBindlessPageId();
}
void Shader_Quad::End() { assert(GameBase::instance->shader == this); if (count) Commit(); mappedData = nullptr; mappedTex = nullptr; }
void Shader_Quad::Commit() {
    if (!count) return;
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    mappedData = nullptr;
    mappedTex = nullptr;
    lastTexture = nullptr;
    lastBindless = {};
    count = 0;
}
Shader_QuadData* Shader_Quad::Alloc(Texture* texture, int32_t num_) {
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
        mappedTex = static_cast<DX12BindlessIndices*>(pipeline.MapBufferData(0, static_cast<UINT>(batchCap * sizeof(DX12BindlessIndices))));
    }
    if (lastTexture != texture) {
        if (texture->bindlessPage != bindlessPageId || !bindlessPageId) {
            if (!DX12CanReserveBindless(1)) {
                Commit();
                DX12BeginBindlessBatch(1);
                bindlessPageId = DX12GetBindlessPageId();
                mappedData = static_cast<Shader_QuadData*>(pipeline.MapInstances(static_cast<UINT>(batchCap)));
                mappedTex = static_cast<DX12BindlessIndices*>(pipeline.MapBufferData(0, static_cast<UINT>(batchCap * sizeof(DX12BindlessIndices))));
            }
            lastBindless = DX12RegisterBindlessTexture(*texture);
            texture->bindlessPage = bindlessPageId;
            texture->bindless = lastBindless;
        } else {
            lastBindless = texture->bindless;
        }
        lastTexture = texture;
    }
    std::fill_n(mappedTex + count, num_, lastBindless);
    auto out = mappedData + count;
    count += num_;
    return out;
}
void Shader_Quad::Draw(Texture* texture, UVRect rect_, XY pos_, XY anchor_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 addColor_) {
    Alloc(texture, 1)->Fill(rect_, pos_, anchor_, scale_, radians_, colorMult_, color_, addColor_);
}
void Shader_Quad::DrawFrame(Frame& frame, XY pos_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 addColor_) {
    Alloc(frame.tex.pointer, 1)->Fill(frame, pos_, frame.anchor, scale_, radians_, colorMult_, color_, addColor_);
}

}
