#pragma once
#include "xx_frame.h"
#include "xx_shader.h"

namespace xx {

    // Shader_ShockWave: radial ring distortion applied while copying a surface;
    // position is normalized 0..1 screen space.
    struct Shader_ShockWave : Shader {
        struct Params {
            XY uResolution;
            XY uPosition;
            float uAmount;
            float uSpread;
            float uWidth;
            float pad{};
        };
        static_assert(sizeof(Params) == 32);

        void Init();
        void Begin() override;
        void End() override;

        // Draws src (uv 0..1) full-target with the ring distortion (amount/spread/width in screen units).
        void Draw(Texture* src, XY resolution, XY position, float amount, float spread, float width);
    };

}
