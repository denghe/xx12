#include "xx_gamebase.h"
#include "shaders/quad_golden_rays.vs.h"
#include "shaders/quad_golden_rays.ps.h"

namespace xx {
namespace {
    constexpr XY quadGoldenRaysCorners[4] = { { 0,0 }, { 0,1 }, { 1,0 }, { 1,1 } };
}

void Shader_QuadGoldenRaysData::Fill(XY pos_, float time_, float radius_, RGBA8 centerColor_, RGBA8 rayColor_,
    float rayCount_, float raySharpness_, float radiusFade_, float centerGlowRadius_,
    float rotationSpeed_, float flickerSpeed_, float flickerStrength_, float colorMult_) {
    pos = pos_;
    diameter = radius_ * 2.f;
    radians = time_ * rotationSpeed_;
    flickerPhase = time_ * flickerSpeed_;
    flickerStrength = flickerStrength_;
    colorMult = colorMult_;
    rayCount = rayCount_;
    raySharpness = raySharpness_;
    radiusFade = radiusFade_;
    centerGlowRadius = centerGlowRadius_;
    rayColor = rayColor_;
    centerColor = centerColor_;
}

void Shader_QuadGoldenRays::Init() {
    pipeline.Init(g_shader_quad_golden_rays_vs, g_shader_quad_golden_rays_ps, {
        DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_VERTEX),
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, false, 0},
        {"POSRAD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadGoldenRaysData, pos), true, 1},
        {"FLICKER", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, offsetof(Shader_QuadGoldenRaysData, flickerPhase), true, 1},
        {"PARAMS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(Shader_QuadGoldenRaysData, rayCount), true, 1},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1, offsetof(Shader_QuadGoldenRaysData, rayColor), true, 1},
        {"COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, 1, offsetof(Shader_QuadGoldenRaysData, centerColor), true, 1},
    }, sizeof(XY), sizeof(Shader_QuadGoldenRaysData));
    pipeline.UpdateVertices(quadGoldenRaysCorners, 4);
}

void Shader_QuadGoldenRays::Begin() {
    assert(!GameBase::instance->shader && count == 0 && !mappedData);
    pipeline.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    SetCxy(GameBase::instance->windowSize);
}

void Shader_QuadGoldenRays::End() {
    assert(GameBase::instance->shader == this);
    if (count) Commit();
    mappedData = nullptr;
}

void Shader_QuadGoldenRays::Commit() {
    if (!count) return;
    pipeline.Draw(4, static_cast<UINT>(count));
    GameBase::instance->drawVerts += count * 6;
    ++GameBase::instance->drawCall;
    mappedData = nullptr;
    count = 0;
}

Shader_QuadGoldenRaysData* Shader_QuadGoldenRays::Alloc(int32_t num_) {
    assert(GameBase::instance->shader == this && num_ > 0 && num_ <= maxNums);
    if (count + num_ > batchCap) {
        if (count) {
            Commit();
            if (batchCap < maxNums) batchCap = std::min(maxNums, batchCap * 2);
        }
        if (num_ > batchCap) batchCap = std::min(maxNums, num_);
    }
    if (!mappedData) {
        mappedData = static_cast<Shader_QuadGoldenRaysData*>(pipeline.MapInstances(static_cast<UINT>(batchCap)));
    }
    auto out = mappedData + count;
    count += num_;
    return out;
}

void Shader_QuadGoldenRays::Draw(XY pos_, float time_, float radius_, RGBA8 centerColor_, RGBA8 rayColor_,
    float rayCount_, float raySharpness_, float radiusFade_, float centerGlowRadius_,
    float rotationSpeed_, float flickerSpeed_, float flickerStrength_, float colorMult_) {
    if (radius_ <= 0.f) return;
    Alloc(1)->Fill(pos_, time_, radius_, centerColor_, rayColor_,
        rayCount_, raySharpness_, radiusFade_, centerGlowRadius_,
        rotationSpeed_, flickerSpeed_, flickerStrength_, colorMult_);
}

}
