#include "xx_gamebase.h"
#include "shaders/spine38.vs.h"
#include "shaders/spine38.ps.h"

namespace xx {
void Shader_Spine::Init() {
    pipeline.Init(g_shader_spine38_vs, g_shader_spine38_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,false,0},
        {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,16,false,0}
    }, sizeof(Shader_SpineData));
}
void Shader_Spine::Begin() {
    assert(!GameBase::instance->shader && count == 0);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    SetCxy(GameBase::instance->windowSize, GameBase::instance->flipY);
}
void Shader_Spine::End() { assert(GameBase::instance->shader == this); if (count) Commit(); }
void Shader_Spine::Commit() {
    if (!count) return;
    pipeline.UpdateVertices(data.get(), static_cast<UINT>(count));
    BindTexture(0, lastTexture);
    pipeline.Draw(static_cast<UINT>(count));
    GameBase::instance->drawVerts += count; ++GameBase::instance->drawCall;
    lastTexture = nullptr; count = 0;
}
Shader_SpineData* Shader_Spine::Alloc(TextureHandle texture, int32_t num_) {
    assert(texture && num_ > 0 && num_ <= maxNums);
    if (count + num_ > maxNums || (lastTexture && lastTexture != texture)) Commit();
    lastTexture = texture;
    auto out = &data[count]; count += num_; return out;
}
}
