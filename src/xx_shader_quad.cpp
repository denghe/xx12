#include "xx_gamebase.h"
#include "shaders/quad.vs.h"
#include "shaders/quad.ps.h"
#include <bit>
#include <cstring>

namespace xx {
namespace {
    constexpr XY quadCorners[4] = { { 0,0 }, { 0,1 }, { 1,0 }, { 1,1 } };
    constexpr Shader_QuadExtra dummyExtra{};

    bool IsZeroColor(RGBA8 c) {
        return c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0;
    }
    uint32_t PackRGBA8(RGBA8 c) {
        return static_cast<uint32_t>(c.r)
            | (static_cast<uint32_t>(c.g) << 8)
            | (static_cast<uint32_t>(c.b) << 16)
            | (static_cast<uint32_t>(c.a) << 24);
    }
}

void Shader_QuadData::Fill(UVRect rect_, XY pos_, XY scale_, float radians_, RGBA8 color_) {
    pos = pos_;
    scale = scale_;
    texRect = rect_;
    color = color_;
    radians = radians_;
}

void Shader_Quad::Init() {
    pipeline.Init(g_shader_quad_vs, g_shader_quad_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
        DX12Binding::SRV(0, D3D12_SHADER_VISIBILITY_VERTEX, 0),
        DX12Binding::SRV(1, D3D12_SHADER_VISIBILITY_ALL, 0),
        DX12Binding::BindlessTextures(0, 1, D3D12_SHADER_VISIBILITY_ALL),
        DX12Binding::BindlessSamplers(0, 1, D3D12_SHADER_VISIBILITY_PIXEL),
    }, {
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,false,0},
        {"POSSCALE",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,offsetof(Shader_QuadData, pos),true,1},
        {"RECT",0,DXGI_FORMAT_R16G16B16A16_UINT,1,offsetof(Shader_QuadData, texRect),true,1},
        {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,1,offsetof(Shader_QuadData, color),true,1},
        {"ROT",0,DXGI_FORMAT_R32_FLOAT,1,offsetof(Shader_QuadData, radians),true,1}
    }, sizeof(XY), sizeof(Shader_QuadData));
    pipeline.UpdateVertices(quadCorners, 4);
    extras.reserve(256);
}

void Shader_Quad::Begin() {
    assert(!GameBase::instance->shader && !lastTexture && count == 0 && !mappedData);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize);
    DX12BeginBindlessBatch(0);
    bindlessPageId = DX12GetBindlessPageId();
    extras.clear();
}

void Shader_Quad::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
    mappedData = nullptr;
    mappedMeta = nullptr;
    extras.clear();
}

void Shader_Quad::Commit() {
    if (!count) return;
    if (extras.empty()) {
        pipeline.SetBufferData(1, &dummyExtra, sizeof(Shader_QuadExtra));
    } else {
        pipeline.SetBufferData(1, extras.data(), static_cast<UINT>(extras.size() * sizeof(Shader_QuadExtra)));
    }
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    mappedData = nullptr;
    mappedMeta = nullptr;
    lastTexture = nullptr;
    lastBindless = {};
    extras.clear();
    count = 0;
}

uint32_t Shader_Quad::AllocExtra(Shader_QuadExtra const& extra) {
    extras.push_back(extra);
    return static_cast<uint32_t>(extras.size()); // 1-based; 0 means "no extra"
}

Shader_QuadData* Shader_Quad::Alloc(Texture* texture, int32_t num_,
    QuadMode mode_, QuadAnchorMode anchorMode_, Shader_QuadExtra const* extra_) {
    assert(GameBase::instance->shader == this && texture && num_ > 0 && num_ <= maxNums);
    if (count + num_ > batchCap) {
        if (count) {
            Commit();
            if (batchCap < maxNums) batchCap = std::min(maxNums, batchCap * 2);
        }
        if (num_ > batchCap) batchCap = std::min(maxNums, num_);
    }
    if (!mappedData) {
        mappedData = static_cast<Shader_QuadData*>(pipeline.MapInstances(static_cast<UINT>(batchCap)));
        mappedMeta = static_cast<Shader_QuadMeta*>(pipeline.MapBufferData(0, static_cast<UINT>(batchCap * sizeof(Shader_QuadMeta))));
    }
    if (lastTexture != texture) {
        if (texture->bindlessPage != bindlessPageId || !bindlessPageId) {
            if (!DX12CanReserveBindless(1)) {
                Commit();
                DX12BeginBindlessBatch(1);
                bindlessPageId = DX12GetBindlessPageId();
                mappedData = static_cast<Shader_QuadData*>(pipeline.MapInstances(static_cast<UINT>(batchCap)));
                mappedMeta = static_cast<Shader_QuadMeta*>(pipeline.MapBufferData(0, static_cast<UINT>(batchCap * sizeof(Shader_QuadMeta))));
            }
            lastBindless = DX12RegisterBindlessTexture(*texture);
            texture->bindlessPage = bindlessPageId;
            texture->bindless = lastBindless;
        } else {
            lastBindless = texture->bindless;
        }
        lastTexture = texture;
    }
    uint32_t extraIdx = extra_ ? AllocExtra(*extra_) : 0u;
    Shader_QuadMeta meta{
        Shader_QuadMeta::PackTex(lastBindless.srv, lastBindless.sampler, mode_),
        Shader_QuadMeta::PackExtra(extraIdx, anchorMode_)
    };
    std::fill_n(mappedMeta + count, num_, meta);
    auto out = mappedData + count;
    count += num_;
    return out;
}

void Shader_Quad::Draw(Texture* texture, UVRect rect_, XY pos_, XY anchor_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 addColor_) {
    auto anchorMode = ClassifyQuadAnchor(anchor_);
    if (anchorMode == QuadAnchorMode::Custom || colorMult_ != 1.f || !IsZeroColor(addColor_)) {
        Shader_QuadExtra ex;
        ex.anchor = anchor_;
        ex.colorMult = colorMult_;
        ex.addColor = addColor_;
        Alloc(texture, 1, QuadMode::Normal, anchorMode, &ex)->Fill(rect_, pos_, scale_, radians_, color_);
        return;
    }
    Alloc(texture, 1, QuadMode::Normal, anchorMode)->Fill(rect_, pos_, scale_, radians_, color_);
}

void Shader_Quad::DrawFrame(Frame& frame, XY pos_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 addColor_) {
    Draw(frame.tex.pointer, frame, pos_, frame.anchor, scale_, radians_, colorMult_, color_, addColor_);
}

void Shader_Quad::DrawGray(Texture* texture, UVRect rect_, XY pos_, XY anchor_, XY scale_, float radians_, float colorMult_, RGBA8 color_) {
    auto anchorMode = ClassifyQuadAnchor(anchor_);
    if (anchorMode == QuadAnchorMode::Custom || colorMult_ != 1.f) {
        Shader_QuadExtra ex;
        ex.anchor = anchor_;
        ex.colorMult = colorMult_;
        Alloc(texture, 1, QuadMode::Gray, anchorMode, &ex)->Fill(rect_, pos_, scale_, radians_, color_);
        return;
    }
    Alloc(texture, 1, QuadMode::Gray, anchorMode)->Fill(rect_, pos_, scale_, radians_, color_);
}

void Shader_Quad::DrawFrameGray(Frame& frame_, XY pos_, XY scale_, float radians_, float colorMult_, RGBA8 color_) {
    DrawGray(frame_.tex.pointer, frame_, pos_, frame_.anchor, scale_, radians_, colorMult_, color_);
}

void Shader_Quad::DrawOutline(Texture* texture, UVRect rect_, XY pos_, XY anchor_, XY scale_, float radians_, float colorMult_, RGBA8 color_, RGBA8 outlineColor_, float thicknessPx_) {
    assert(texture);
    if (!texture) return;

    auto const maxUV = static_cast<float>((std::numeric_limits<uint16_t>::max)());
    auto const validTextureSize = std::isfinite(texture->size.x) && std::isfinite(texture->size.y)
        && texture->size.x > 0.f && texture->size.y > 0.f
        && texture->size.x <= maxUV && texture->size.y <= maxUV;
    auto const validThickness = std::isfinite(thicknessPx_) && thicknessPx_ >= 0.f;
    assert(validTextureSize && validThickness);
    if (!validTextureSize || !validThickness) return;

    auto const padF = std::ceil(thicknessPx_ + 1.f);
    auto const validPadding = std::isfinite(padF) && padF <= maxUV;
    assert(validPadding);
    if (!validPadding) return;

    auto const pad = static_cast<int32_t>(padF);
    auto const texW = static_cast<int32_t>(texture->size.x);
    auto const texH = static_cast<int32_t>(texture->size.y);
    auto const x = static_cast<int32_t>(rect_.x);
    auto const y = static_cast<int32_t>(rect_.y);
    auto const w = static_cast<int32_t>(rect_.w);
    auto const h = static_cast<int32_t>(rect_.h);
    auto const validRect = w > 0 && h > 0
        && x >= pad && y >= pad
        && x + w + pad <= texW && y + h + pad <= texH;
    assert(validRect);
    if (!validRect) return;

    auto anchorMode = ClassifyQuadAnchor(anchor_);
    Shader_QuadExtra ex;
    ex.anchor = anchor_;
    ex.colorMult = colorMult_;
    ex.param[0] = PackRGBA8(outlineColor_);
    float tx = thicknessPx_ / texture->size.x;
    float ty = thicknessPx_ / texture->size.y;
    ex.param[1] = std::bit_cast<uint32_t>(tx);
    ex.param[2] = std::bit_cast<uint32_t>(ty);
    UVRect padded{
        static_cast<uint16_t>(x - pad),
        static_cast<uint16_t>(y - pad),
        static_cast<uint16_t>(w + pad * 2),
        static_cast<uint16_t>(h + pad * 2)
    };
    Alloc(texture, 1, QuadMode::Outline, anchorMode, &ex)->Fill(padded, pos_, scale_, radians_, color_);
}

void Shader_Quad::DrawEx(Texture* texture, UVRect rect_, XY pos_, XY anchor_, XY scale_, XY tiling_, XY offset_, float radians_, float colorMult_, RGBA8 color_) {
    auto anchorMode = ClassifyQuadAnchor(anchor_);
    Shader_QuadExtra ex;
    ex.anchor = anchor_;
    ex.colorMult = colorMult_;
    ex.param[0] = std::bit_cast<uint32_t>(tiling_.x);
    ex.param[1] = std::bit_cast<uint32_t>(tiling_.y);
    ex.param[2] = std::bit_cast<uint32_t>(offset_.x);
    ex.param[3] = std::bit_cast<uint32_t>(offset_.y);
    Alloc(texture, 1, QuadMode::Ex, anchorMode, &ex)->Fill(rect_, pos_, scale_, radians_, color_);
}

void Shader_Quad::DrawRing(XY pos_, float radius_, float innerRatio_, RGBA8 color_, float softness_, float dashCount_, float dashDuty_, float radians_, float colorMult_, RGBA8 addColor_, float innerFillAlpha_) {
    if (radius_ <= 0.f) return;
    auto* tex = GameBase::instance->whiteTex.tex.pointer;
    if (!tex) return;
    Shader_QuadExtra ex;
    // anchorMode is Center so VS ignores ex.anchor; pack optional innerFillAlpha in anchor.x
    ex.anchor = { innerFillAlpha_, 0.f };
    ex.colorMult = colorMult_;
    ex.addColor = addColor_;
    ex.param[0] = std::bit_cast<uint32_t>(innerRatio_);
    ex.param[1] = std::bit_cast<uint32_t>(softness_);
    ex.param[2] = std::bit_cast<uint32_t>(dashCount_);
    ex.param[3] = std::bit_cast<uint32_t>(dashDuty_);
    float d = radius_ * 2.f;
    Alloc(tex, 1, QuadMode::Ring, QuadAnchorMode::Center, &ex)->Fill({ 0, 0, 1, 1 }, pos_, { d, d }, radians_, color_);
}

void Shader_Quad::DrawSector(XY pos_, float radius_, float innerRatio_, float radians_, float halfSweepRad_, RGBA8 color_, float borderRatio_, RGBA8 borderColor_, float colorMult_, RGBA8 addColor_) {
    if (radius_ <= 0.f) return;
    auto* tex = GameBase::instance->whiteTex.tex.pointer;
    if (!tex) return;
    Shader_QuadExtra ex;
    ex.colorMult = colorMult_;
    ex.addColor = addColor_;
    ex.param[0] = std::bit_cast<uint32_t>(innerRatio_);
    ex.param[1] = std::bit_cast<uint32_t>(halfSweepRad_);
    ex.param[2] = std::bit_cast<uint32_t>(borderRatio_);
    ex.param[3] = PackRGBA8(borderColor_);
    float d = radius_ * 2.f;
    Alloc(tex, 1, QuadMode::Sector, QuadAnchorMode::Center, &ex)->Fill({ 0, 0, 1, 1 }, pos_, { d, d }, radians_, color_);
}

void Shader_Quad::DrawRoundRect(XY pos_, XY size_, float cornerRadiusPx_, RGBA8 color_, float borderPx_, RGBA8 borderColor_, XY anchor_, float radians_, float colorMult_, RGBA8 addColor_) {
    if (size_.x <= 0.f || size_.y <= 0.f) return;
    auto* tex = GameBase::instance->whiteTex.tex.pointer;
    if (!tex) return;
    auto anchorMode = ClassifyQuadAnchor(anchor_);
    Shader_QuadExtra ex;
    ex.anchor = anchor_;
    ex.colorMult = colorMult_;
    ex.addColor = addColor_;
    ex.param[0] = std::bit_cast<uint32_t>(cornerRadiusPx_ / size_.y);
    ex.param[1] = std::bit_cast<uint32_t>(borderPx_ / size_.y);
    ex.param[2] = PackRGBA8(borderColor_);
    ex.param[3] = std::bit_cast<uint32_t>(size_.x / size_.y);
    Alloc(tex, 1, QuadMode::RoundRect, anchorMode, &ex)->Fill({ 0, 0, 1, 1 }, pos_, size_, radians_, color_);
}

void Shader_Quad::DrawGlow(XY pos_, float radius_, RGBA8 color_, float falloff_, float coreRatio_, float intensity_, float colorMult_, RGBA8 addColor_) {
    if (radius_ <= 0.f) return;
    auto* tex = GameBase::instance->whiteTex.tex.pointer;
    if (!tex) return;
    Shader_QuadExtra ex;
    ex.colorMult = colorMult_;
    ex.addColor = addColor_;
    ex.param[0] = std::bit_cast<uint32_t>(falloff_);
    ex.param[1] = std::bit_cast<uint32_t>(coreRatio_);
    ex.param[2] = std::bit_cast<uint32_t>(intensity_);
    ex.param[3] = 0u;
    float d = radius_ * 2.f;
    Alloc(tex, 1, QuadMode::Glow, QuadAnchorMode::Center, &ex)->Fill({ 0, 0, 1, 1 }, pos_, { d, d }, 0.f, color_);
}

void Shader_Quad::DrawGoldenRays(XY pos_, float time_, float radius_, RGBA8 centerColor_, RGBA8 rayColor_,
    float rayCount_, float raySharpness_, float radiusFade_, float centerGlowRadius_,
    float rotationSpeed_, float flickerSpeed_, float flickerStrength_, float colorMult_) {
    if (radius_ <= 0.f) return;
    auto* tex = GameBase::instance->whiteTex.tex.pointer;
    if (!tex) return;
    Shader_QuadExtra ex;
    // anchorMode is Center so VS ignores ex.anchor; pack flicker parameters there
    ex.anchor = { time_ * flickerSpeed_, flickerStrength_ };
    ex.colorMult = colorMult_;
    ex.addColor = centerColor_;
    ex.param[0] = std::bit_cast<uint32_t>(rayCount_);
    ex.param[1] = std::bit_cast<uint32_t>(raySharpness_);
    ex.param[2] = std::bit_cast<uint32_t>(radiusFade_);
    ex.param[3] = std::bit_cast<uint32_t>(centerGlowRadius_);
    float d = radius_ * 2.f;
    Alloc(tex, 1, QuadMode::GoldenRays, QuadAnchorMode::Center, &ex)->Fill({ 0, 0, 1, 1 }, pos_, { d, d }, time_ * rotationSpeed_, rayColor_);
}

}
