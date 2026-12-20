#pragma once
#include "xx_shader_quad.h"

namespace xx {
    // Thin forwarding wrapper: now executes inside Shader_Quad Uber batch (QuadMode::Outline).
    struct Shader_QuadOutline : Shader {
        void Init() {}
        void Begin() override {}
        void End() override {}
        void Commit() {}
        void Draw(Texture* texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 outlineColor_ = RGBA8_White, float thicknessPx_ = 1.f);
    };
}
