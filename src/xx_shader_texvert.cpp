#include "xx_gamebase.h"
#include "shaders/texvert.vs.h"
#include "shaders/texvert.ps.h"

namespace xx {

void Shader_TexVert::Init() {
    pipeline.Init(g_shader_texvert_vs, g_shader_texvert_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(1, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, true, 1},
        {"FRAME", 0, DXGI_FORMAT_R32_SINT, 1, 16, true, 1}
    }, 0, sizeof(Shader_TexVertData));
}

void Shader_TexVert::Begin() {
    assert(!GameBase::instance->shader && !lastTexture && !lastVertTexture && count == 0);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    SetCxy(GameBase::instance->windowSize, GameBase::instance->flipY);
}

void Shader_TexVert::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
}

void Shader_TexVert::Commit() {
    if (!count) return;
    pipeline.UpdateInstances(data.get(), static_cast<UINT>(count));
    BindTexture(0, lastTexture);
    DXBindTexture(1, *lastVertTexture);
    pipeline.Draw(numVerts, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * static_cast<int32_t>(numVerts);
    ++GameBase::instance->drawCall;
    lastTexture = nullptr;
    lastVertTexture = nullptr;
    count = 0;
}

Shader_TexVertData* Shader_TexVert::Alloc(Shared<GLTexture> tex, Shared<GLVertTexture> const& vertTex, int32_t num_) {
    assert(GameBase::instance->shader == this && tex && vertTex && num_ > 0 && num_ <= maxNums);
    auto texture = tex.pointer;
    auto vertexTexture = vertTex.pointer;
    if (count + num_ > maxNums || (lastTexture && lastTexture != texture)
        || (lastVertTexture && lastVertTexture != vertexTexture)) {
        Commit();
    }
    lastTexture = texture;
    lastVertTexture = vertexTexture;
    numVerts = static_cast<uint32_t>(vertexTexture->numVerts);
    assert(vertCap >= numVerts);
    auto out = &data[count];
    count += num_;
    return out;
}

}
