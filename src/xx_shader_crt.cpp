#include "xx_gamebase.h"
#include "shaders/crt.vs.h"
#include "shaders/crt.ps.h"

namespace xx {
namespace {
    struct CRTVertex {
        XY pos;
        XY uv;
    };
    static_assert(sizeof(CRTVertex) == 16);
}

void Shader_CRT::Init() {
    pipeline.Init(g_shader_crt_vs, g_shader_crt_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::CBV(1, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(CRTVertex, pos), false, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(CRTVertex, uv), false, 0},
    }, sizeof(CRTVertex), 0);
}

void Shader_CRT::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize);
}

void Shader_CRT::End() {
    assert(GameBase::instance->shader == this);
}

void Shader_CRT::Draw(Texture* src, XY resolution, XY pos, XY size) {
    auto& g = *GameBase::instance;
    assert(g.shader == this && src);
    if (resolution.x <= 0.f || resolution.y <= 0.f) resolution = src->size;
    if (size.x <= 0.f || size.y <= 0.f) size = g.windowSize;
    CRTVertex verts[4]{
        { { pos.x, pos.y }, { 0.f, 0.f } },
        { { pos.x, pos.y + size.y }, { 0.f, 1.f } },
        { { pos.x + size.x, pos.y }, { 1.f, 0.f } },
        { { pos.x + size.x, pos.y + size.y }, { 1.f, 1.f } },
    };
    pipeline.UpdateVertices(verts, 4);
    Params p{ resolution, { 0.f, 0.f } };
    pipeline.SetConstants(1, &p, sizeof(p), false, true);
    BindTexture(0, src);
    pipeline.Draw(4);
    g.drawVerts += 6;
    ++g.drawCall;
}

void Shader_CRT::Draw(Texture* src, XY pos, XY size) {
    assert(size.x > 0.f && size.y > 0.f);
    Draw(src, size, pos, size);
}

void Shader_CRT::Draw(Texture* src) {
    auto w = GameBase::instance->windowSize;
    Draw(src, w, { 0.f, 0.f }, w);
}

}
