#pragma once
#include "xx_frame.h"
#include "xx_shader.h"

namespace xx {
    struct Shader_TiledData {
        XY pos{}, scale{};
        XY tileSize{}, mapSize{};
        // TiledEx only: integer level of a tile-aligned mip chain.
        float mipLevel{};
        void Fill(XY pos_, XY scale_ = 1.f, XY tileSize_ = 32, XY mapSize_ = {});
    };
    struct Shader_Tiled : Shader {
        static constexpr int32_t bufLen{ 10000 };
        Texture* lastTexture{};
        TiledTexture* lastTiledTexture{};
        std::unique_ptr<Shader_TiledData[]> data = std::make_unique_for_overwrite<Shader_TiledData[]>(bufLen);
        int32_t count{};
        void Init();
        void Begin() override;
        void End() override;
        void Commit();
        Shader_TiledData* Alloc(Texture* sampleTexture, TiledTexture* tiledData);
        Shader_TiledData* Alloc(Shared<Texture> const& sampleTexture, Shared<TiledTexture> const& tiledData);

    protected:
        void InitPipeline(DX12Bytecode pixelShader);
    };

    // LoadTiledTextureEx supplies one row-major uint16 atlas index per cell.
    // Fill's tileSize is the atlas cell size in pixels (no gutters).
    struct Shader_TiledEx : Shader_Tiled {
        void Init();
    };
}
