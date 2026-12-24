#include "xx_gamebase.h"
#include "shaders/tiled.vs.h"
#include "shaders/tiled.ps.h"
#include "shaders/tiled_ex.ps.h"

namespace xx {

void Shader_TiledData::Fill(XY p, XY s, XY ts, XY ms) {
    pos = p;
    scale = s;
    tileSize = ts;
    if (ms.x > 0 || ms.y > 0) mapSize = ms;
}

void Shader_Tiled::Init() {
    InitPipeline(g_shader_tiled_ps);
}

void Shader_TiledEx::Init() {
    InitPipeline(g_shader_tiled_ex_ps);
}

void Shader_Tiled::InitPipeline(DX12Bytecode pixelShader) {
    static constexpr XY corners[4] = { {0, 0}, {0, 1}, {1, 0}, {1, 1} };
    pipeline.Init(g_shader_tiled_vs, pixelShader, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Texture(1, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(1, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, false, 0},
        {"POSSCALE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, true, 1},
        {"TILEMAP", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, true, 1},
        {"TILEMIP", 0, DXGI_FORMAT_R32_FLOAT, 1, 32, true, 1}
    }, sizeof(XY), sizeof(Shader_TiledData));
    pipeline.UpdateVertices(corners, 4);
}

void Shader_Tiled::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize);
}

void Shader_Tiled::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
}

void Shader_Tiled::Commit() {
    if (!count) return;
    pipeline.UpdateInstances(data.get(), static_cast<UINT>(count));
    BindTexture(0, lastTexture);
    DXBindTexture(1, *lastTiledTexture);
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    lastTexture = nullptr;
    lastTiledTexture = nullptr;
    count = 0;
}

Shader_TiledData* Shader_Tiled::Alloc(Texture* tex, TiledTexture* tiled) {
    assert(GameBase::instance->shader == this && tex && tiled);
    if (count + 1 > bufLen || (lastTexture && lastTexture != tex) || (lastTiledTexture && lastTiledTexture != tiled)) Commit();
    lastTexture = tex;
    lastTiledTexture = tiled;
    auto out = &data[count++];
    out->mipLevel = 0;
    out->mapSize = { static_cast<float>(tiled->mapSize.x), static_cast<float>(tiled->mapSize.y) };
    return out;
}

Shader_TiledData* Shader_Tiled::Alloc(Shared<Texture> const& sample, Shared<TiledTexture> const& tiled) {
    return Alloc(sample.pointer, tiled.pointer);
}

}
