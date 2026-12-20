#pragma once
#include "xx_shader_quad.h"

namespace xx {
    struct Shader_QuadGray : Shader {
        static constexpr int32_t maxNums{ 200000 };
        Texture* lastTexture{};
        std::unique_ptr<Shader_QuadData[]> data = std::make_unique_for_overwrite<Shader_QuadData[]>(maxNums);
        int32_t count{};
        void Init();
        void Begin() override;
        void End() override;
        void Commit();
        Shader_QuadData* Alloc(Texture* texture, int32_t num_);
        void Draw(Texture* texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White);
        void DrawFrame(Frame& frame_, XY pos_ = {}, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White);
    };
}
