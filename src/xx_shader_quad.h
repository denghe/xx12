#pragma once
#include "xx_frame.h"
#include "xx_shader.h"

namespace xx {

    struct Shader_QuadData {
        XY pos{}, anchor{ 0.5, 0.5 };
        XY scale{ 1, 1 }; float radians{}, colorMult{ 1 };
        RGBA8 color{ 255, 255, 255, 255 };
        RGBA8 addColor{};
        UVRect texRect{};
        void Fill(UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
    };

    struct Shader_Quad : Shader {
        static constexpr int32_t maxNums{ 200000 };
        static constexpr int32_t minBatchCap{ 4096 };
        // Measured across 4T/6T/16T for pure Fill() into mapped upload memory:
        // 4T-6T saturates WC write bandwidth; 16T raises small-batch sync overhead.
        static constexpr int32_t cParallelThreshold{ 20000 };
        static constexpr uint32_t cMaxParallelWorkers{ 6 };
        Texture* lastTexture{};
        uint64_t bindlessPageId{};
        DX12BindlessIndices lastBindless{};
        Shader_QuadData* mappedData{};
        DX12BindlessIndices* mappedTex{};
        int32_t batchCap{ minBatchCap };
        int32_t count{};
        void Init();
        void Begin() override;
        void End() override;
        void Commit();
        Shader_QuadData* Alloc(Texture* texture, int32_t num_);
        void Draw(Texture* texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
        void DrawFrame(Frame& frame_, XY pos_ = {}, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
    };

}
