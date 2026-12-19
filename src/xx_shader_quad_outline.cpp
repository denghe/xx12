#include "xx_gamebase.h"
#include "shaders/quad_outline.vs.h"
#include "shaders/quad_outline.ps.h"

namespace xx {

namespace {
constexpr XY outlineCorners[4] = { {0, 0}, {0, 1}, {1, 0}, {1, 1} };
}

void Shader_QuadOutlineData::Fill(UVRect rect, XY pos_, XY anchor_, XY scale_, float radians_, float cp,
    RGBA8 color_, RGBA8 outline, XY thickness) {
    pos = pos_;
    anchor = anchor_;
    scale = scale_;
    radians = radians_;
    colorplus = cp;
    color = color_;
    texRect = rect;
    outlineColor = outline;
    outlineThickness = thickness;
}

void Shader_QuadOutline::Init() {
    pipeline.Init(g_shader_quad_outline_vs, g_shader_quad_outline_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, false, 0},
        {"POSANCHOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadOutlineData, pos), true, 1},
        {"SCALE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadOutlineData, scale), true, 1},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, offsetof(Shader_QuadOutlineData, color), true, 1},
        {"RECT", 0, DXGI_FORMAT_R16G16B16A16_UINT, 1, offsetof(Shader_QuadOutlineData, texRect), true, 1},
        {"OUTCOLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, offsetof(Shader_QuadOutlineData, outlineColor), true, 1},
        {"THICK", 0, DXGI_FORMAT_R32G32_FLOAT, 1, offsetof(Shader_QuadOutlineData, outlineThickness), true, 1}
    }, sizeof(XY), sizeof(Shader_QuadOutlineData));
    pipeline.UpdateVertices(outlineCorners, 4);
}

void Shader_QuadOutline::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize, GameBase::instance->flipY);
}

void Shader_QuadOutline::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
}

void Shader_QuadOutline::Commit() {
    if (!count) return;
    pipeline.UpdateInstances(data.get(), static_cast<UINT>(count));
    BindTexture(0, lastTexture);
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    lastTexture = nullptr;
    count = 0;
}

Shader_QuadOutlineData* Shader_QuadOutline::Alloc(TextureHandle tex, int32_t num) {
    assert(GameBase::instance->shader == this && tex && num > 0 && num <= maxNums);
    if (count + num > maxNums || (lastTexture && lastTexture != tex)) Commit();
    lastTexture = tex;
    auto out = &data[count];
    count += num;
    return out;
}

Shader_QuadOutlineData* Shader_QuadOutline::Alloc(TextureHandle tex, UVRect const& uv, float thickness, RGBA8 outline) {
    auto q = Alloc(tex, 1);
    q->pos = {};
    q->anchor = .5f;
    q->scale = 1;
    q->radians = 0;
    q->colorplus = 1;
    q->color = RGBA8_White;
    q->texRect.x = static_cast<uint16_t>(uv.x - thickness - 1.f);
    q->texRect.y = static_cast<uint16_t>(uv.y - thickness - 1.f);
    q->texRect.w = static_cast<uint16_t>(uv.w + (thickness + 1.f) * 2.f);
    q->texRect.h = static_cast<uint16_t>(uv.h + (thickness + 1.f) * 2.f);
    q->outlineColor = outline;
    q->outlineThickness = thickness;
    return q;
}

}
