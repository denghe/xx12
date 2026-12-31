#include "xx_gamebase.h"
#include "shaders/crt.vs.h"
#include "shaders/fill_gap.ps.h"

namespace xx {
namespace {
    struct FillGapVertex {
        XY pos;
        XY uv;
    };
    static_assert(sizeof(FillGapVertex) == 16);
}

void Shader_FillGap::Init() {
    pipeline.Init(g_shader_crt_vs, g_shader_fill_gap_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::CBV(1, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(FillGapVertex, pos), false, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(FillGapVertex, uv), false, 0},
    }, sizeof(FillGapVertex), 0);
}

void Shader_FillGap::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize);
}

void Shader_FillGap::End() {
    assert(GameBase::instance->shader == this);
}

void Shader_FillGap::Draw(Texture* src, XY resolution, XY gap) {
    auto& g = *GameBase::instance;
    assert(g.shader == this && src);
    auto w = g.windowSize;
    FillGapVertex verts[4]{
        { { 0.f, 0.f }, { 0.f, 0.f } },
        { { 0.f, w.y }, { 0.f, 1.f } },
        { { w.x, 0.f }, { 1.f, 0.f } },
        { { w.x, w.y }, { 1.f, 1.f } },
    };
    pipeline.UpdateVertices(verts, 4);
    Params p{ resolution, gap };
    pipeline.SetConstants(1, &p, sizeof(p), false, true);
    BindTexture(0, src);
    pipeline.Draw(4);
    g.drawVerts += 6;
    ++g.drawCall;
}

}
