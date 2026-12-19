#include "xx_gamebase.h"
#include "shaders/hpbar.vs.h"
#include "shaders/hpbar.ps.h"

namespace xx {

void Shader_HPBarData::Fill(XY p, XY s, RGBA8 b, RGBA8 bg, RGBA8 fg, float v) {
    pos = p;
    size = s;
    colorBorder = b;
    colorBackground = bg;
    colorForeground = fg;
    value = v;
}

void Shader_HPBar::Init() {
    static constexpr XY corners[4] = { {0, 0}, {0, 1}, {1, 0}, {1, 1} };
    pipeline.Init(g_shader_hpbar_vs, g_shader_hpbar_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, false, 0},
        {"POSSIZE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, true, 1},
        {"BORDER", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 16, true, 1},
        {"BACKGROUND", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 20, true, 1},
        {"FOREGROUND", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 24, true, 1},
        {"VALUE", 0, DXGI_FORMAT_R32_FLOAT, 1, 28, true, 1}
    }, sizeof(XY), sizeof(Shader_HPBarData));
    pipeline.UpdateVertices(corners, 4);
}

void Shader_HPBar::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize, GameBase::instance->flipY);
}

void Shader_HPBar::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
}

void Shader_HPBar::Commit() {
    if (!count) return;
    pipeline.UpdateInstances(data.get(), static_cast<UINT>(count));
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    count = 0;
}

Shader_HPBarData* Shader_HPBar::Alloc() {
    assert(GameBase::instance->shader == this);
    if (count + 1 > maxNums) Commit();
    return &data[count++];
}

}
