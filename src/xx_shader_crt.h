#pragma once
#include "xx_frame.h"
#include "xx_shader.h"

namespace xx {

    // Full-target pass: samples src at uv 0..1, then multiplies G by sin(uv.y * u_resolution.y)
    // and R/B by cos(uv.y * u_resolution.y), each scaled by 0.2 and offset by 1.
    // u_resolution is the size of the processed surface in pixels, the only uniform the original reads.
    struct Shader_CRT : Shader {
        struct Params {
            XY uResolution;
            float pad[2]{};
        };
        static_assert(sizeof(Params) == 16);

        void Init();
        void Begin() override;
        void End() override;

        // Draws src over the current render target. resolution feeds u_resolution; omitted = src size.
        void Draw(Texture* src, XY resolution = {});
    };

}
