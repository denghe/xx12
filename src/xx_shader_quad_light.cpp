#include "xx_gamebase.h"
#include "shaders/quad_light.vs.h"
#include "shaders/quad_light.ps.h"

namespace xx {

namespace {
constexpr XY quadLightCorners[4] = { {0, 0}, {0, 1}, {1, 0}, {1, 1} };
}

void Shader_QuadLight::Init() {
    pipeline.Init(g_shader_quad_light_vs, g_shader_quad_light_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Texture(1, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(1, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, false, 0},
        {"POSANCHOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadData, pos), true, 1},
        {"SCALE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadData, scale), true, 1},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, offsetof(Shader_QuadData, color), true, 1},
        {"RECT", 0, DXGI_FORMAT_R16G16B16A16_UINT, 1, offsetof(Shader_QuadData, texRect), true, 1}
    }, sizeof(XY), sizeof(Shader_QuadData));
    pipeline.UpdateVertices(quadLightCorners, 4);
}

void Shader_QuadLight::Begin() {
    assert(!GameBase::instance->shader && !lastTexture && !lastLightTexture && !count);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize, GameBase::instance->flipY);
}

void Shader_QuadLight::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
}

void Shader_QuadLight::Commit() {
    if (!count) return;
    pipeline.UpdateInstances(data.get(), static_cast<UINT>(count));
    BindTexture(0, lastTexture);
    BindTexture(1, lastLightTexture);
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    lastTexture = lastLightTexture = nullptr;
    count = 0;
}

Shader_QuadData* Shader_QuadLight::Alloc(TextureHandle texture, TextureHandle lightTexture, int32_t num_) {
    assert(GameBase::instance->shader == this && texture && lightTexture && num_ > 0 && num_ <= maxNums);
    if (count + num_ > maxNums || (lastTexture && lastTexture != texture)
        || (lastLightTexture && lastLightTexture != lightTexture)) {
        Commit();
    }
    lastTexture = texture;
    lastLightTexture = lightTexture;
    auto out = &data[count];
    count += num_;
    return out;
}

void Shader_QuadLight::Draw(Shared<GLTexture> tex, Shared<GLTexture> lightTex, RGBA8 color, float colorplus) {
    Alloc(tex.pointer, lightTex.pointer, 1)->Fill(tex->Rect(), 0, 0.5f, 1.f, 0, colorplus, color);
}

}
