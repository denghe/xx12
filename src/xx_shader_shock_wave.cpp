#include "xx_gamebase.h"
#include "shaders/crt.vs.h"
#include "shaders/shock_wave.ps.h"

namespace xx {
namespace {
    struct ShockWaveVertex {
        XY pos;
        XY uv;
    };
    static_assert(sizeof(ShockWaveVertex) == 16);
}

void Shader_ShockWave::Init() {
    pipeline.Init(g_shader_crt_vs, g_shader_shock_wave_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::CBV(1, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ShockWaveVertex, pos), false, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ShockWaveVertex, uv), false, 0},
    }, sizeof(ShockWaveVertex), 0);
}

void Shader_ShockWave::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize);
}

void Shader_ShockWave::End() {
    assert(GameBase::instance->shader == this);
}

void Shader_ShockWave::Draw(Texture* src, XY resolution, XY position, float amount, float spread, float width) {
    auto& g = *GameBase::instance;
    assert(g.shader == this && src);
    auto w = g.windowSize;
    ShockWaveVertex verts[4]{
        { { 0.f, 0.f }, { 0.f, 0.f } },
        { { 0.f, w.y }, { 0.f, 1.f } },
        { { w.x, 0.f }, { 1.f, 0.f } },
        { { w.x, w.y }, { 1.f, 1.f } },
    };
    pipeline.UpdateVertices(verts, 4);
    Params p{ resolution, position, amount, spread, width, 0.f };
    pipeline.SetConstants(1, &p, sizeof(p), false, true);
    BindTexture(0, src);
    pipeline.Draw(4);
    g.drawVerts += 6;
    ++g.drawCall;
}

}
