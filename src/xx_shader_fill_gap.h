#pragma once
#include "xx_frame.h"
#include "xx_shader.h"

namespace xx {

    // Shader_FillGap: full-target pass with u_gap = cameraShake / surfaceSize.
    // Clamps sampling so a shaken frame always covers the surface without exposing empty edges.
    struct Shader_FillGap : Shader {
        struct Params {
            XY uResolution;
            XY uGap;
        };
        static_assert(sizeof(Params) == 16);

        void Init();
        void Begin() override;
        void End() override;

        // Draws src (uv 0..1) full-target. gap = (shakeX / width, shakeY / height).
        void Draw(Texture* src, XY resolution, XY gap = {});
    };

}
