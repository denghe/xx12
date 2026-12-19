#pragma once
#include "xx_data.h"
#include "xx_ptr.h"
#include "xx_prims.h"
#include "xx_dx12.h"

namespace xx {
	
    struct FrameBuffer {
        FrameBufferObj fb;
        DX12Texture previousTarget;
        D3D12_VIEWPORT previousViewport{};
        D3D12_RECT previousRect{};
        bool previousScissor{};
        XY bakWndSiz{};
        XYu bakTexSiz{};
        BlendState bakBlend{};
        Texture* target{};

        // Requires an initialized D3D device.
        FrameBuffer& Init();

        template<typename Func>
        void DrawTo(Shared<Texture>& t, std::optional<RGBA8> const& c, Func&& func, Data* store = {}) {
            Begin(t, c);
            try {
                func();
            } catch (...) {
                End(store);
                throw;
            }
            End(store);
        }

        template<typename Func>
        Shared<Texture> Draw(XYu const& wh, bool hasAlpha, std::optional<RGBA8> const& c, Func&& func, Data* store = {}) {
            auto t = MakeShared<Texture>();
            t->Make({ wh.x, wh.y }, hasAlpha);
            DrawTo(t, c, std::forward<Func>(func), store);
            return t;
        }

    protected:
        void Begin(Shared<Texture>& t, std::optional<RGBA8> const& c = {});
        void End(Data* store = {});
    };

}
