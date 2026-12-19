#include "xx_gamebase.h"
#include "shaders/quad_gray.vs.h"
#include "shaders/quad_gray.ps.h"

namespace xx {

namespace {
constexpr XY corners[4] = { {0, 0}, {0, 1}, {1, 0}, {1, 1} };
}

void Shader_QuadGray::Init() {
    pipeline.Init(g_shader_quad_gray_vs, g_shader_quad_gray_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, false, 0},
        {"POSANCHOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadData, pos), true, 1},
        {"SCALE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadData, scale), true, 1},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, offsetof(Shader_QuadData, color), true, 1},
        {"RECT", 0, DXGI_FORMAT_R16G16B16A16_UINT, 1, offsetof(Shader_QuadData, texRect), true, 1}
    }, sizeof(XY), sizeof(Shader_QuadData));
    pipeline.UpdateVertices(corners, 4);
}

void Shader_QuadGray::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize, GameBase::instance->flipY);
}

void Shader_QuadGray::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
}

void Shader_QuadGray::Commit() {
    if (!count) return;
    pipeline.UpdateInstances(data.get(), static_cast<UINT>(count));
    BindTexture(0, lastTexture);
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    lastTexture = nullptr;
    count = 0;
}

Shader_QuadData* Shader_QuadGray::Alloc(TextureHandle tex, int32_t num) {
    assert(GameBase::instance->shader == this && tex && num > 0 && num <= maxNums);
    if (count + num > maxNums || (lastTexture && lastTexture != tex)) Commit();
    lastTexture = tex;
    auto out = &data[count];
    count += num;
    return out;
}

void Shader_QuadGray::Draw(TextureHandle t, UVRect r, XY p, XY a, XY s, float rad, float cp, RGBA8 c) {
    Alloc(t, 1)->Fill(r, p, a, s, rad, cp, c);
}

void Shader_QuadGray::DrawFrame(Frame& f, XY p, XY s, float r, float cp, RGBA8 c) {
    Alloc(f.tex.pointer, 1)->Fill(f, p, f.anchor, s, r, cp, c);
}

}
