#pragma once
#include "xx_frame.h"
#include "xx_shader.h"

namespace xx {

    // Full-target pass: samples src at uv 0..1, then multiplies G by sin(uv.y * u_resolution.y)
    // and R/B by cos(uv.y * u_resolution.y), each scaled by 0.2 and offset by 1.
    // u_resolution is the size of the processed surface in pixels; it is the pass's only parameter.
    struct Shader_CRT : Shader {
        struct Params {
            XY uResolution;
            float pad[2]{};
        };
        static_assert(sizeof(Params) == 16);

        void Init();
        void Begin() override;
        void End() override;

        // Explicit u_resolution: draws src (uv 0..1) into the destination rect pos/size in window pixels.
        // Only u_resolution.y affects the pattern.
        void Draw(Texture* src, XY resolution, XY pos, XY size);

        // Standard scanline period (pi output pixels): u_resolution.y follows the destination height.
        // Draws src into the destination rect pos/size in window pixels.
        void Draw(Texture* src, XY pos, XY size);
        // Draws src over the whole current target with the standard scanline period.
        void Draw(Texture* src);
    };

}
