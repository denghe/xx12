#pragma once
#include "xx_shader_quad.h"

namespace xx {

    struct Shader_QuadSimpleExtra {
        XY anchor{ 0.5f, 0.5f };  // 0..7
        float colorMult{ 1.f };   // 8..11
        RGBA8 addColor{};         // 12..15
    };
    static_assert(sizeof(Shader_QuadSimpleExtra) == 16);

    // Dedicated Normal-only sprite batch shader (non-Uber).
    // Keeps VS outputs minimal and avoids Uber PS mode branching.
    struct Shader_QuadSimple : Shader {
        static constexpr int32_t maxNums{ Shader_Quad::maxNums };
        static constexpr int32_t minBatchCap{ Shader_Quad::minBatchCap };
        static constexpr int32_t cParallelThreshold{ Shader_Quad::cParallelThreshold };
        static constexpr uint32_t cMaxParallelWorkers{ Shader_Quad::cMaxParallelWorkers };
        Texture* lastTexture{};
        uint64_t bindlessPageId{};
        DX12BindlessIndices lastBindless{};
        Shader_QuadData* mappedData{};
        Shader_QuadMeta* mappedMeta{};
        std::vector<Shader_QuadSimpleExtra> extras;
        int32_t batchCap{ minBatchCap };
        int32_t count{};
        void Init();
        void Begin() override;
        void End() override;
        void Commit();
        uint32_t AllocExtra(Shader_QuadSimpleExtra const& extra);
        Shader_QuadData* Alloc(Texture* texture, int32_t num_,
            QuadAnchorMode anchorMode_ = QuadAnchorMode::Center,
            Shader_QuadSimpleExtra const* extra_ = nullptr);
        void Draw(Texture* texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
        void DrawFrame(Frame& frame_, XY pos_ = {}, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
    };

}
