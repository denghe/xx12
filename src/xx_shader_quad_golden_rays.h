#pragma once
#include "xx_frame.h"
#include "xx_shader.h"

namespace xx {

    struct Shader_QuadGoldenRaysData {
        XY pos{};                                 // 0..7
        float diameter{};                         // 8..11
        float radians{};                          // 12..15
        float flickerPhase{};                     // 16..19
        float flickerStrength{ 0.5f };            // 20..23
        float colorMult{ 1.f };                   // 24..27
        float rayCount{ 12.f };                   // 28..31
        float raySharpness{ 2.f };                // 32..35
        float radiusFade{ 1.f };                  // 36..39
        float centerGlowRadius{ 0.35f };          // 40..43
        RGBA8 rayColor{ 255, 224, 112, 255 };     // 44..47
        RGBA8 centerColor{ 255, 255, 250, 255 };  // 48..51
        void Fill(XY pos_, float time_, float radius_, RGBA8 centerColor_, RGBA8 rayColor_,
            float rayCount_ = 12.f, float raySharpness_ = 2.f, float radiusFade_ = 1.f, float centerGlowRadius_ = 0.35f,
            float rotationSpeed_ = 0.5f, float flickerSpeed_ = 4.f, float flickerStrength_ = 0.5f, float colorMult_ = 1.f);
    };
    static_assert(sizeof(Shader_QuadGoldenRaysData) == 52);

    // Standalone procedural radiating golden rays shader (split out of Shader_Quad Uber).
    struct Shader_QuadGoldenRays : Shader {
        static constexpr int32_t maxNums{ 20000 };
        static constexpr int32_t minBatchCap{ 64 };
        Shader_QuadGoldenRaysData* mappedData{};
        int32_t batchCap{ minBatchCap };
        int32_t count{};
        void Init();
        void Begin() override;
        void End() override;
        void Commit();
        Shader_QuadGoldenRaysData* Alloc(int32_t num_ = 1);
        void Draw(XY pos_, float time_, float radius_, RGBA8 centerColor_, RGBA8 rayColor_,
            float rayCount_ = 12.f, float raySharpness_ = 2.f, float radiusFade_ = 1.f, float centerGlowRadius_ = 0.35f,
            float rotationSpeed_ = 0.5f, float flickerSpeed_ = 4.f, float flickerStrength_ = 0.5f, float colorMult_ = 1.f);
    };

}
