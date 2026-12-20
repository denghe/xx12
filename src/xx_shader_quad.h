#pragma once
#include "xx_frame.h"
#include "xx_shader.h"
#include <unordered_map>
#include <vector>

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
        static constexpr size_t maxBatchTextures{ 4096 };
        TextureHandle lastTexture{};
        uint32_t lastTexSlot{};
        std::unique_ptr<Shader_QuadData[]> data = std::make_unique_for_overwrite<Shader_QuadData[]>(maxNums);
        std::unique_ptr<uint32_t[]> texSlots = std::make_unique_for_overwrite<uint32_t[]>(maxNums);
        std::unique_ptr<DX12BindlessIndices[]> texIndices = std::make_unique_for_overwrite<DX12BindlessIndices[]>(maxNums);
        std::vector<TextureHandle> batchTextures;
        std::unordered_map<TextureHandle, uint32_t> batchTexMap;
        std::vector<DX12BindlessIndices> resolvedTex;
        int32_t count{};
        void Init();
        void Begin() override;
        void End() override;
        void Commit();
        Shader_QuadData* Alloc(TextureHandle texture, int32_t num_);
        void Draw(TextureHandle texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
        void DrawFrame(Frame& frame_, XY pos_ = {}, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
    };

}
