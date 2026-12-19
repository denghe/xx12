#pragma once

#include "xx_dx12.h"
#include "xx_prims.h"

namespace xx {
    // Shared entry points only. Native resources stay in the DX12 API.
    using DXOutputMode = DX12OutputMode;
    using DXOutputConfig = DX12OutputConfig;
    using DXOutputInfo = DX12OutputInfo;
    using DXInputElement = DX12InputElement;
    using DXPipeline = DX12Pipeline;
    inline constexpr char const* DXName = "D3D12";

    inline char const* DXOutputModeName(DXOutputMode mode) { return DX12OutputModeName(mode); }
    inline bool DXInit(void* hwnd, int width, int height, DXOutputConfig const& config = {}) {
        return DX12Init(hwnd, width, height, config);
    }
    inline void DXResize(int width, int height) { DX12Resize(width, height); }
    inline void DXRefreshOutput() { DX12RefreshOutput(); }
    inline bool DXSetOutputMode(DXOutputMode mode) { return DX12SetOutputMode(mode); }
    inline DXOutputInfo DXGetOutputInfo() { return DX12GetOutputInfo(); }
    inline void DXSetVSync(bool enabled) { DX12SetVSync(enabled); }
    inline void DXSetPaperWhite(float nits) { DX12SetPaperWhite(nits); }
    inline void DXCompose() { DX12Compose(); }
    inline auto DXGetOutputTexture() { return DX12GetOutputTexture(); }
    inline void DXClear(RGBA8 color) { DX12Clear(color); }
    inline void DXViewport(int width, int height, int x = 0, int y = 0) {
        DX12Viewport(width, height, x, y);
    }
    inline void DXPresent() { DX12Present(); }
    inline void DXShutdown() { DX12Shutdown(); }
    inline auto DXGetDevice() { return DX12GetDevice(); }
    inline void DXSetBlend(std::array<uint32_t, 3> const& args) { DX12SetBlend(args); }
    inline void DXBindBackBuffer() { DX12BindBackBuffer(); }
    inline void DXGetRenderTargetSize(int& width, int& height) { DX12GetRenderTargetSize(width, height); }
    inline void DXSetScissorEnabled(bool enabled) { DX12SetScissorEnabled(enabled); }
    inline void DXSetScissorRect(int x, int y, int width, int height) {
        DX12SetScissorRect(x, y, width, height);
    }
    inline bool DXDepthTestSupported() { return DX12DepthTestSupported(); }
    inline bool DXDepthTestBegin(float clearDepth = 1.f) { return DX12DepthTestBegin(clearDepth); }
    inline void DXDepthTestEnd() { DX12DepthTestEnd(); }
    inline void DXUnbindShaderResources() { DX12UnbindShaderResources(); }
}
