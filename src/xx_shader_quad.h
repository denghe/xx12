#pragma once
#include "xx_frame.h"
#include "xx_shader.h"
#include <vector>

namespace xx {

    enum class QuadMode : uint32_t {
        Normal = 0,
        Gray = 1,
        Outline = 2,
        Ex = 3,
    };

    enum class QuadAnchorMode : uint32_t {
        Center = 0,   // (0.5, 0.5)
        TopLeft = 1,  // (0.0, 0.0)
        Custom = 2,   // Shader_QuadExtra::anchor
    };

    struct Shader_QuadData {
        XY pos{};                           // 0..7
        XY scale{ 1, 1 };                   // 8..15
        UVRect texRect{};                   // 16..23
        RGBA8 color{ 255, 255, 255, 255 };  // 24..27
        float radians{};                    // 28..31
        void Fill(UVRect rect_, XY pos_ = {}, XY scale_ = 1.f, float radians_ = 0.f, RGBA8 color_ = RGBA8_White);
    };
    static_assert(sizeof(Shader_QuadData) == 32);

    struct Shader_QuadMeta {
        uint32_t texWord{};   // bits 0..19: srv, bits 20..27: sampler, bits 28..31: QuadMode
        uint32_t extraWord{}; // bits 0..23: extraIdx (0 = none, 1-based), bits 24..25: QuadAnchorMode
        static constexpr uint32_t PackTex(uint32_t srv, uint32_t sampler, QuadMode mode = QuadMode::Normal) {
            return (srv & 0xFFFFFu) | ((sampler & 0xFFu) << 20) | ((static_cast<uint32_t>(mode) & 0xFu) << 28);
        }
        static constexpr uint32_t PackExtra(uint32_t extraIdx, QuadAnchorMode anchorMode = QuadAnchorMode::Center) {
            return (extraIdx & 0xFFFFFFu) | ((static_cast<uint32_t>(anchorMode) & 0x3u) << 24);
        }
    };
    static_assert(sizeof(Shader_QuadMeta) == 8);

    struct Shader_QuadExtra {
        XY anchor{ 0.5f, 0.5f };  // 0..7
        float colorMult{ 1.f };   // 8..11
        RGBA8 addColor{};         // 12..15
        uint32_t param[4]{};      // 16..31 (mode-specific)
    };
    static_assert(sizeof(Shader_QuadExtra) == 32);

    inline QuadAnchorMode ClassifyQuadAnchor(XY anchor) {
        if (anchor.x == 0.5f && anchor.y == 0.5f) return QuadAnchorMode::Center;
        if (anchor.x == 0.f && anchor.y == 0.f) return QuadAnchorMode::TopLeft;
        return QuadAnchorMode::Custom;
    }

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
        Shader_QuadMeta* mappedMeta{};
        std::vector<Shader_QuadExtra> extras;
        int32_t batchCap{ minBatchCap };
        int32_t count{};
        void Init();
        void Begin() override;
        void End() override;
        void Commit();
        uint32_t AllocExtra(Shader_QuadExtra const& extra);
        Shader_QuadData* Alloc(Texture* texture, int32_t num_,
            QuadMode mode_ = QuadMode::Normal,
            QuadAnchorMode anchorMode_ = QuadAnchorMode::Center,
            Shader_QuadExtra const* extra_ = nullptr);
        void Draw(Texture* texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
        void DrawFrame(Frame& frame_, XY pos_ = {}, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 addColor_ = {});
        void DrawGray(Texture* texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White);
        void DrawFrameGray(Frame& frame_, XY pos_ = {}, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White);
        void DrawOutline(Texture* texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White, RGBA8 outlineColor_ = RGBA8_White, float thicknessPx_ = 1.f);
        void DrawEx(Texture* texture, UVRect rect_, XY pos_ = {}, XY anchor_ = 0.5f, XY scale_ = 1.f, XY tiling_ = 1.f, XY offset_ = {}, float radians_ = 0.f, float colorMult_ = 1.f, RGBA8 color_ = RGBA8_White);
    };

}
