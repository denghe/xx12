#include "xx_gamebase.h"
#include "shaders/numbers.vs.h"
#include "shaders/numbers.ps.h"

namespace xx {

int32_t Shader_NumbersData::FillTxt(std::string_view s) {
    assert(!s.empty() && s.size() <= 15);
    auto bytes = reinterpret_cast<uint8_t*>(numbers);
    for (size_t i = 0; i < s.size(); ++i) {
        bytes[i] = static_cast<uint8_t>(s[i] - '0');
    }
    bytes[15] = static_cast<uint8_t>(s.size());
    return static_cast<int32_t>(s.size());
}

int32_t Shader_NumbersData::FillTxt(int32_t n, bool includeSignal) {
    std::string s;
    if (includeSignal) {
        s.push_back(n >= 0 ? char(58) : char(59));
        Append(s, static_cast<uint32_t>(n >= 0 ? n : -static_cast<int64_t>(n)));
    } else {
        Append(s, static_cast<uint32_t>(n >= 0 ? n : -static_cast<int64_t>(n)));
    }
    return FillTxt(s);
}

void Shader_NumbersData::FillBase(XY p, XY s, RGBA8 c) {
    pos = p;
    scale = s;
    color = c;
}

int32_t Shader_NumbersData::Fill(XY p, XY s, RGBA8 c, std::string_view n) {
    FillBase(p, s, c);
    return FillTxt(n);
}

int32_t Shader_NumbersData::Fill(XY p, XY s, RGBA8 c, int32_t n, bool includeSignal) {
    FillBase(p, s, c);
    return FillTxt(n, includeSignal);
}

void Shader_Numbers::Init() {
    static constexpr XY corners[4] = { {0, 0}, {0, 1}, {1, 0}, {1, 1} };
    pipeline.Init(g_shader_numbers_vs, g_shader_numbers_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::Texture(0, D3D12_SHADER_VISIBILITY_PIXEL),
        DX12Binding::Sampler(0, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, false, 0},
        {"POSSCALE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, true, 1},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 16, true, 1},
        {"NUMBERS", 0, DXGI_FORMAT_R32G32B32A32_UINT, 1, 20, true, 1}
    }, sizeof(XY), sizeof(Shader_NumbersData));
    pipeline.UpdateVertices(corners, 4);
}

void Shader_Numbers::Begin() {
    assert(!GameBase::instance->shader);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize, GameBase::instance->flipY);
}

void Shader_Numbers::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
}

void Shader_Numbers::Commit() {
    if (!count) return;
    pipeline.UpdateInstances(data.get(), static_cast<UINT>(count));
    BindTexture(0, &GameBase::instance->embed.png_numbers);
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    count = 0;
}

Shader_NumbersData* Shader_Numbers::Alloc(int32_t num) {
    assert(GameBase::instance->shader == this && num > 0 && num <= maxNums);
    if (count + num > maxNums) Commit();
    auto out = &data[count];
    count += num;
    return out;
}

void Shader_Numbers::Draw(Shader_NumbersData const* buf, int32_t len) {
    std::memcpy(Alloc(len), buf, sizeof(Shader_NumbersData) * len);
}

void Shader_Numbers::Draw(Shader_NumbersData const& d) {
    Draw(&d, 1);
}

}
