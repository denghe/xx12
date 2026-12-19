#include "xx_gamebase.h"
#include "shaders/quad_ex.vs.h"
#include "shaders/quad_ex.ps.h"

namespace xx {

namespace {
constexpr XY quadExCorners[4] = { {0, 0}, {0, 1}, {1, 0}, {1, 1} };
}

void Shader_QuadExData::Fill(UVRect rect, XY p, XY a, XY s, float r, float cp, RGBA8 c, XY t, XY o) {
    pos = p;
    anchor = a;
    scale = s;
    radians = r;
    colorplus = cp;
    color = c;
    texRect = rect;
    tiling = t;
    offset = o;
}

void Shader_QuadEx::Init() {
    pipeline.Init(g_shader_quad_ex_vs, g_shader_quad_ex_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, false, 0},
        {"POSANCHOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadExData, pos), true, 1},
        {"SCALE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadExData, scale), true, 1},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, offsetof(Shader_QuadExData, color), true, 1},
        {"RECT", 0, DXGI_FORMAT_R16G16B16A16_UINT, 1, offsetof(Shader_QuadExData, texRect), true, 1},
        {"TILE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadExData, tiling), true, 1}
    }, sizeof(XY), sizeof(Shader_QuadExData));
    pipeline.UpdateVertices(quadExCorners, 4);
}

void Shader_QuadEx::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize, GameBase::instance->flipY);
}

void Shader_QuadEx::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
}

void Shader_QuadEx::Commit() {
    if (!count) return;
    pipeline.UpdateInstances(data.get(), static_cast<UINT>(count));
    BindTexture(0, lastTexture);
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    lastTexture = nullptr;
    count = 0;
}

Shader_QuadExData* Shader_QuadEx::Alloc(TextureHandle t, int32_t n) {
    assert(GameBase::instance->shader == this && t && n > 0 && n <= maxNums);
    if (count + n > maxNums || (lastTexture && lastTexture != t)) Commit();
    lastTexture = t;
    auto out = &data[count];
    count += n;
    return out;
}

void Shader_QuadEx::Draw(TextureHandle t, UVRect r, XY p, XY a, XY s, XY til, XY off,
    float rad, float cp, RGBA8 c) {
    Alloc(t, 1)->Fill(r, p, a, s, rad, cp, c, til, off);
}

void Shader_QuadEx::DrawFrame(Frame& f, XY p, XY s, XY til, XY off, float rad, float cp, RGBA8 c) {
    Alloc(f.tex.pointer, 1)->Fill(f, p, f.anchor, s, rad, cp, c, til, off);
}

}
