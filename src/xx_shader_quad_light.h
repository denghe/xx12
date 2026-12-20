#pragma once
#include "xx_shader_quad.h"

namespace xx {

    struct Shader_QuadLightData {
        XY pos{}, anchor{ 0.5f, 0.5f };
        XY scale{ 1, 1 };
        float radians{}, colorMult{ 1 };
        RGBA8 color{ 255, 255, 255, 255 };
        RGBA8 addColor{};
        UVRect texRect{};
        void Fill(UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White) {
            pos = pos_; anchor = anchor_; scale = scale_; radians = radians_; colorMult = colorMult_; color = color_; texRect = rect_;
        }
    };

    struct Shader_QuadLight : Shader {
        static constexpr int32_t maxNums{ 20000 };
        Texture* lastTexture{}, * lastLightTexture{};
        std::unique_ptr<Shader_QuadLightData[]> data = std::make_unique_for_overwrite<Shader_QuadLightData[]>(maxNums);
        int32_t count{};
        void Init();
        void Begin() override;
        void End() override;
        void Commit();
        Shader_QuadLightData* Alloc(Texture* texture, Texture* lightTexture, int32_t num_);
        void Draw(Shared<Texture> tex, Shared<Texture> lightTex, RGBA8 color = RGBA8_White, float colorMult = 1.f);
    };

}
