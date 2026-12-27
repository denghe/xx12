#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "xx_data.h"
#include "xx_log.h"
#include "xx_prims.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <array>
#include <memory>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>

namespace xx {

    enum class DX12OutputMode : uint8_t { Auto, SDR, HDR };

    char const* DX12OutputModeName(DX12OutputMode mode);

    struct DX12OutputConfig {
        DX12OutputMode mode{ DX12OutputMode::Auto };
        bool vsync{};
        float paperWhiteNits{ 203.f };
        RGBA8 clearColor{};
        // Optional CPU pacing for hidden or multi-instance runs.  Zero keeps
        // the normal uncapped behavior used by visible games.
        float maxFrameRate{};
        float startupDelayMs{};
        int adapterIndex{ -1 };     // Hardware ordinal after vendor filtering, -1 for any.
        uint32_t adapterVendorId{}; // PCI vendor ID, zero for any.
        bool traceDraws{};
        bool debugLayer{};
        bool dred{};                // Force DRED breadcrumbs and page fault tracking before device creation.
        bool offscreen{};           // Submit commands without composition or Present.
        UINT initRetries{ 3 };      // Total device creation attempts per adapter, clamped to 1..8.
        // Optional diagnostics for hardware selection, including failed attempts before fallback.
        void (*onDeviceAttempt)(UINT index, DXGI_ADAPTER_DESC1 const&, UINT attempt, HRESULT result){};
        // Optional copy of the engine log report, delivered once per removed device.
        void (*onDeviceDiagnostic)(std::string const& report){};
        // Isolate concurrent AMD devices unless the launcher supplied a cache path.
        bool isolateAmdShaderCache{ true };
    };

    struct DX12OutputInfo {
        DX12OutputMode requested{ DX12OutputMode::Auto };
        DXGI_FORMAT format{ DXGI_FORMAT_UNKNOWN };
        DXGI_COLOR_SPACE_TYPE colorSpace{ DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709 };
        bool hdrActive{};
        bool hdrAvailable{};
        bool vsync{};
        bool tearingSupported{};
        float maxFrameRate{};       // Active runtime pacing cap in FPS; 0 means uncapped.
        float paperWhiteNits{ 203.f };
        std::string status;
    };

    bool DX12Init(void* hwnd, int width, int height, DX12OutputConfig const& config = {});
    // Detailed reason from the most recent failed DX12Init call.  The text is
    // intended for a startup diagnostic (and is empty after a successful init).
    std::string DX12GetInitError();
    void DX12Resize(int width, int height);
    // Apply queued output changes before drawing, including monitor/HDR changes.
    void DX12RefreshOutput();
    bool DX12SetOutputMode(DX12OutputMode mode);
    DX12OutputInfo DX12GetOutputInfo();
    void DX12SetVSync(bool enabled);
    // Change the optional CPU pacing cap at runtime.  Zero (or a non-positive
    // / non-finite value) disables pacing; positive values are clamped to 1..1000 FPS.
    void DX12SetMaxFrameRate(float maxFrameRate);
    void DX12SetPaperWhite(float nits);
    enum class BlendFactor : uint8_t {
        Zero,
        One,
        SrcColor,
        OneMinusSrcColor,
        SrcAlpha,
        OneMinusSrcAlpha,
        DstAlpha,
        OneMinusDstAlpha,
        DstColor,
        OneMinusDstColor,
        SrcAlphaSaturate,
    };

    enum class BlendOp : uint8_t {
        Add,
        Subtract,
        ReverseSubtract,
        Min,
        Max,
    };

    struct BlendState {
        BlendFactor src{ BlendFactor::One };
        BlendFactor dst{ BlendFactor::OneMinusSrcAlpha };
        BlendOp op{ BlendOp::Add };
        bool operator==(BlendState const&) const = default;
    };

    enum class TextureFilter : uint8_t {
        Nearest,
        Linear,
    };

    enum class TextureWrap : uint8_t {
        Clamp,
        Repeat,
    };

    enum class TextureFormat : uint8_t {
        R8,
        RGB8,
        RGBA8,
    };

    struct DX12BackbufferData {
        std::vector<uint8_t> pixels;
        UINT width{};
        UINT height{};
        UINT rowPitch{};
        bool hdr{};
        float paperWhiteNits{ 203.f };
        explicit operator bool() const { return !pixels.empty() && width && height; }
    };

    struct DX12ReadbackHandle {
        uint32_t slot{ UINT32_MAX };
        void const* data{};
        UINT width{};
        UINT height{};
        UINT rowPitch{};
        bool hdr{};
        float paperWhiteNits{ 203.f };
        explicit operator bool() const { return data != nullptr && width && height; }
    };

    // Compose into the real swapchain buffer without presenting (also for readback).
    void DX12Compose();
    // Compose (if needed) and read back the current swapchain backbuffer (RGBA16F scRGB or RGBA8 sRGB).
    DX12BackbufferData DX12ReadbackOutput(bool compose = true);
    // Request an async GPU DMA copy of the backbuffer during the next DX12Present() (zero WaitIdle, zero memcpy).
    // Returns the reserved slot index (>= 0), or -1 if all pooled readback slots are busy.
    int32_t DX12RequestOutputReadback();
    // Non-blocking poll for a GPU-completed readback slot. Maps the buffer for zero-copy reading.
    DX12ReadbackHandle DX12AcquireCompletedReadback();
    // Unmap and return a readback slot to the free pool (safe to call from a background thread).
    void DX12ReleaseReadback(DX12ReadbackHandle const& handle);
    void DX12Clear(RGBA8 color);
    void DX12Viewport(int width, int height, int x = 0, int y = 0);
    void DX12Present();
    // A removed device is diagnosed once and its HRESULT becomes the process exit code.
    HRESULT DX12Shutdown() noexcept;
    void DX12SetBlend(BlendState const& state);

    void DX12BindBackBuffer();
    void DX12GetRenderTargetSize(int& width, int& height);
    void DX12SetScissorEnabled(bool enabled);
    void DX12SetScissorRect(int x, int y, int width, int height);

    // Optional depth-stencil pass: buffers and states are created on the first
    // Begin, so a frame that never asks for depth pays nothing. Supported() reports
    // whether the device offers a usable depth format.
    bool DX12DepthTestSupported();
    // Bind a depth buffer sized like the active render target, clear it to
    // clearDepth and enable the LESS test with depth writes.
    bool DX12DepthTestBegin(float clearDepth = 1.f);
    // Restore the active render target without depth and disable the test.
    void DX12DepthTestEnd();
    struct DX12InputElement {
        char const* semanticName;
        UINT semanticIndex;
        DXGI_FORMAT format;
        UINT inputSlot;
        UINT byteOffset;
        bool perInstance;
        UINT instanceStepRate{ 1 };
    };

    ID3D12Device* DX12GetDevice();
    IDXGIAdapter1* DX12GetAdapter();
    D3D_FEATURE_LEVEL DX12GetFeatureLevel();
    // Present submits automatically. Offscreen loops submit once per frame.
    void DX12Submit();
    void DX12WaitIdle();
    void DX12Viewport(D3D12_VIEWPORT const& viewport);
    bool DX12GetScissor(D3D12_RECT& rect, D3D12_VIEWPORT& viewport);
    void DX12SetDepth(bool enabled, bool write, D3D12_COMPARISON_FUNC func = D3D12_COMPARISON_FUNC_LESS);
    void DX12SetBlendDesc(D3D12_RENDER_TARGET_BLEND_DESC const& desc);
    void DX12SetRasterizer(D3D12_CULL_MODE cull = D3D12_CULL_MODE_NONE, bool frontCCW = false, bool multisample = false);

    // Copies share both the allocation and its tracked state. Read is synchronous.
    struct DX12Resource;
    struct DX12Texture {
        std::shared_ptr<DX12Resource> resource;
        explicit operator bool() const { return !!resource; }
        void Init(UINT width, UINT height, DXGI_FORMAT format, bool renderTarget = false, UINT samples = 1,
            RGBA8 clearColor = {}, UINT mipLevels = 1);
        D3D12_RESOURCE_DESC GetDesc() const;
        void Upload(void const* data, UINT rowPitch, UINT mipLevel = 0);
        void Read(void* dst, UINT rowPitch, UINT x, UINT y, UINT width, UINT height, UINT mipLevel = 0) const;
    };
    // Release copies of the swapchain texture before resize or output changes.
    DX12Texture DX12GetOutputTexture();
    DX12Texture DX12GetRenderTarget();
    void DX12BindRenderTarget(DX12Texture const& target);
    void DX12ClearTarget(DX12Texture const& target, float const* color);
    void DX12Resolve(DX12Texture const& dst, DX12Texture const& src);
    void DX12BindTexture(UINT slot, DX12Texture const& texture, D3D12_SAMPLER_DESC const& sampler,
        DXGI_FORMAT viewFormat = DXGI_FORMAT_UNKNOWN);
    struct DX12BindlessIndices {
        uint32_t srv{};
        uint32_t sampler{};
    };
    void DX12BeginBindlessBatch(UINT reserveDescriptors);
    uint64_t DX12GetBindlessPageId();
    bool DX12CanReserveBindless(UINT reserveDescriptors);
    DX12BindlessIndices DX12RegisterBindlessTexture(DX12Texture const& texture, D3D12_SAMPLER_DESC const& sampler,
        DXGI_FORMAT viewFormat = DXGI_FORMAT_UNKNOWN);
    void DX12UnbindShaderResources();

    struct DX12Buffer {
        std::shared_ptr<DX12Resource> resource;
        explicit operator bool() const { return !!resource; }
        void Init(UINT byteSize, bool allowUAV = false);
        void Upload(void const* data, UINT bytes, UINT dstOffset = 0);
        void Read(void* dst, UINT bytes, UINT srcOffset = 0) const;
        void CopyFrom(DX12Buffer const& src, UINT bytes, UINT dstOffset = 0, UINT srcOffset = 0);
    };

    // One render-thread readback per object. Copy records the snapshot here in the
    // command stream; TryRead consumes it once the normal submission fence retires.
    struct DX12BufferReadback {
        DX12BufferReadback() = default;
        DX12BufferReadback(DX12BufferReadback const&) = delete;
        DX12BufferReadback& operator=(DX12BufferReadback const&) = delete;
        void Copy(DX12Buffer const& source, UINT bytes, UINT srcOffset = 0);
        bool TryRead(void* dst, UINT bytes);
        void Discard() { pending = 0; }
    private:
        Microsoft::WRL::ComPtr<ID3D12Resource> buffer;
        UINT size{};
        UINT64 pending{};
    };

    struct DX12Bytecode {
        void const* data{};
        size_t size{};
        constexpr DX12Bytecode() = default;
        template<size_t N>
        constexpr DX12Bytecode(unsigned char const (&bytes)[N]) : data(bytes), size(N) {}
        constexpr DX12Bytecode(void const* d, size_t s) : data(d), size(s) {}
    };
    DX12Bytecode DX12GetShaderBytecode(size_t offset, size_t size);

    struct DX12Binding {
        D3D12_ROOT_PARAMETER_TYPE type{};
        D3D12_DESCRIPTOR_RANGE_TYPE rangeType{};
        UINT slot{};
        UINT space{};
        UINT count{ 1 };
        D3D12_SHADER_VISIBILITY visibility{ D3D12_SHADER_VISIBILITY_ALL };
        static constexpr DX12Binding CBV(UINT slot, D3D12_SHADER_VISIBILITY vis = D3D12_SHADER_VISIBILITY_VERTEX, UINT space = 0) {
            return { D3D12_ROOT_PARAMETER_TYPE_CBV, D3D12_DESCRIPTOR_RANGE_TYPE_CBV, slot, space, 1, vis };
        }
        static constexpr DX12Binding SRV(UINT slot, D3D12_SHADER_VISIBILITY vis = D3D12_SHADER_VISIBILITY_VERTEX, UINT space = 0) {
            return { D3D12_ROOT_PARAMETER_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, slot, space, 1, vis };
        }
        static constexpr DX12Binding Texture(UINT slot, D3D12_SHADER_VISIBILITY vis = D3D12_SHADER_VISIBILITY_PIXEL, UINT space = 0) {
            return { D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, slot, space, 1, vis };
        }
        static constexpr DX12Binding Sampler(UINT slot, D3D12_SHADER_VISIBILITY vis = D3D12_SHADER_VISIBILITY_PIXEL, UINT space = 0) {
            return { D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE, D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, slot, space, 1, vis };
        }
        static constexpr DX12Binding BindlessTextures(UINT slot = 0, UINT space = 1, D3D12_SHADER_VISIBILITY vis = D3D12_SHADER_VISIBILITY_ALL) {
            return { D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, slot, space, UINT_MAX, vis };
        }
        static constexpr DX12Binding BindlessSamplers(UINT slot = 0, UINT space = 1, D3D12_SHADER_VISIBILITY vis = D3D12_SHADER_VISIBILITY_PIXEL) {
            return { D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE, D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, slot, space, 2048u, vis };
        }
    };

    struct DX12Pipeline {
        DX12Pipeline();
        ~DX12Pipeline();
        DX12Pipeline(DX12Pipeline&&) noexcept;
        DX12Pipeline& operator=(DX12Pipeline&&) noexcept;
        void Init(DX12Bytecode vs, DX12Bytecode ps,
            std::initializer_list<DX12Binding> bindings = {},
            std::initializer_list<DX12InputElement> elements = {},
            UINT vertexStride = 0, UINT instanceStride = 0);
        void UpdateVertices(void const* data, UINT count);
        void UpdateInstances(void const* data, UINT count);
        void* MapInstances(UINT count);
        void UpdateIndices(uint16_t const* data, UINT count);
        void ShareVertices(DX12Pipeline const& other);
        void SetVertexBuffer(DX12Buffer const& buffer, UINT stride);
        // Reuse an uploaded batch until the next UpdateInstances or SetInstanceBuffer.
        void SetInstanceBuffer(DX12Buffer const& buffer, UINT firstInstance = 0);
        void SetIndexBuffer(DX12Buffer const& buffer, DXGI_FORMAT format);
        void SetBuffer(UINT slot, DX12Buffer const& buffer);
        void SetBufferData(UINT slot, void const* data, UINT byteSize);
        void* MapBufferData(UINT slot, UINT byteSize);
        void SetConstants(UINT slot, void const* data, UINT byteSize, bool setVertex = true, bool setPixel = true);
        void Bind(D3D_PRIMITIVE_TOPOLOGY topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        void Draw(UINT vertexCount, UINT instanceCount = 1, UINT firstVertex = 0);
        // Execute consecutive D3D12_DRAW_ARGUMENTS at a DWORD-aligned byte offset.
        void DrawIndirect(DX12Buffer const& arguments, UINT maxCommandCount = 1, UINT offset = 0);
        void DrawIndexed(UINT indexCount, UINT instanceCount = 1, UINT startIndex = 0);
        void Reset();
    private:
        friend struct Texture;
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    // Structured buffers at t0..t1 and u0..u3, optional b0.
    struct DX12Compute {
        void Init(DX12Bytecode cs);
        void Dispatch(UINT x, UINT y, std::initializer_list<DX12Buffer> srvs,
            std::initializer_list<DX12Buffer> uavs, void const* constants = nullptr, UINT bytes = 0);
        // Dispatch using a GPU-written D3D12_DISPATCH_ARGUMENTS buffer.
        void DispatchIndirect(DX12Buffer const& arguments,
            std::initializer_list<DX12Buffer> srvs, std::initializer_list<DX12Buffer> uavs,
            void const* constants = nullptr, UINT bytes = 0);
    private:
        void BindCompute(std::initializer_list<DX12Buffer> srvs, std::initializer_list<DX12Buffer> uavs,
            void const* constants, UINT bytes);
        Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
    };

    struct DX12Timestamps {
        void Init(UINT count);
        void Write(UINT index);
        void Resolve();
        bool TryRead(UINT64* ticks) const;
        UINT64 Frequency() const;
    private:
        Microsoft::WRL::ComPtr<ID3D12QueryHeap> heap;
        Microsoft::WRL::ComPtr<ID3D12Resource> readback;
        UINT count{};
        UINT64 pending{};
    };

    // Shared entry points (merged from xx_dx.h).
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
    inline std::string DXGetInitError() { return DX12GetInitError(); }
    inline void DXResize(int width, int height) { DX12Resize(width, height); }
    inline void DXRefreshOutput() { DX12RefreshOutput(); }
    inline bool DXSetOutputMode(DXOutputMode mode) { return DX12SetOutputMode(mode); }
    inline DXOutputInfo DXGetOutputInfo() { return DX12GetOutputInfo(); }
    inline void DXSetVSync(bool enabled) { DX12SetVSync(enabled); }
    inline void DXSetMaxFrameRate(float maxFrameRate) { DX12SetMaxFrameRate(maxFrameRate); }
    inline void DXSetPaperWhite(float nits) { DX12SetPaperWhite(nits); }
    inline void DXCompose() { DX12Compose(); }
    inline auto DXGetOutputTexture() { return DX12GetOutputTexture(); }
    inline void DXClear(RGBA8 color) { DX12Clear(color); }
    inline void DXViewport(int width, int height, int x = 0, int y = 0) {
        DX12Viewport(width, height, x, y);
    }
    inline void DXPresent() { DX12Present(); }
    inline HRESULT DXShutdown() noexcept { return DX12Shutdown(); }
    inline auto DXGetDevice() { return DX12GetDevice(); }
    inline void DXSetBlend(BlendState const& state) { DX12SetBlend(state); }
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

    struct Texture {
        DX12Texture texture;
        D3D12_SAMPLER_DESC sampler{};
        XY size{};
        uint64_t bindlessPage{};
        DX12BindlessIndices bindless{};

        Texture() = default;
        Texture(Texture const&) = delete;
        Texture& operator=(Texture const&) = delete;
        Texture(Texture&&) noexcept = default;
        Texture& operator=(Texture&&) noexcept = default;

        UVRect Rect() const { return { 0, 0, static_cast<uint16_t>(size.x), static_cast<uint16_t>(size.y) }; }
        operator XY () const { return size; }
        operator XYu () const { return size; }
        operator UVRect () const { return Rect(); }
        operator Texture* () { return this; }
        operator Texture const* () const { return this; }

        void Make(XY size_, bool hasAlpha_ = true);
        void SetParm(TextureFilter minFilter, TextureFilter magFilter, TextureWrap sWrap, TextureWrap tWrap);
        void SetParm(TextureFilter minmagFilter = TextureFilter::Nearest, TextureWrap stWrap = TextureWrap::Clamp);
        // After finishing render-to-texture, rebuild lower levels from mip 0 on the GPU.
        // levels includes the base level and defaults to the full chain down to 1x1.
        // Supports single-sample R8/RGBA8 UNORM and RGBA16 FLOAT. Other formats and active targets are skipped.
        void TryGenerateMipmap(UINT levels = UINT_MAX);
    };

    inline void DX12BindTexture(UINT slot, Texture const& texture) {
        DX12BindTexture(slot, texture.texture, texture.sampler);
    }

    inline void DXBindTexture(UINT slot, Texture const& texture) {
        DX12BindTexture(slot, texture);
    }

    inline DX12BindlessIndices DX12RegisterBindlessTexture(Texture const& texture) {
        return DX12RegisterBindlessTexture(texture.texture, texture.sampler);
    }


    struct VertTexture : Texture {
        int32_t numVerts{}, numFrames{};
        VertTexture() = default;
        VertTexture(VertTexture const&) = delete;
        VertTexture& operator=(VertTexture const&) = delete;
        VertTexture(VertTexture&&) noexcept = default;
        VertTexture& operator=(VertTexture&&) noexcept = default;
    };

    struct TiledTexture : Texture {
        XYi mapSize{};
        TiledTexture() = default;
        TiledTexture(TiledTexture const&) = delete;
        TiledTexture& operator=(TiledTexture const&) = delete;
        TiledTexture(TiledTexture&&) noexcept = default;
        TiledTexture& operator=(TiledTexture&&) noexcept = default;
    };

    struct FrameBufferObj {
        DX12Texture view;
    };

    inline void DXClearTarget(decltype(FrameBufferObj::view) const& view, float const* color) {
        DX12ClearTarget(view, color);
    }

    Texture LoadTexture(void* data, int width, int height, TextureFormat colorFormat, uint32_t mipLevels = 1);
    Texture LoadTexture(void* buf, size_t len, bool pngAutoPremultiplyAlpha = false);
    Texture LoadTexture(Span data, bool pngAutoPremultiplyAlpha = false);
    FrameBufferObj MakeFrameBuffer();
    void BindFrameBufferTexture(FrameBufferObj& framebuffer, Texture& texture);
    void UnbindFrameBuffer();
    // Read a top-left-origin RGBA8 rectangle into tightly packed, top-to-bottom rows.
    void FrameBufferSaveTo(Data& target, Texture& texture, int x, int y, int width, int height);

    VertTexture LoadVertTexture(void* data, int width, int height, int32_t numVerts, int32_t numFrames);
    TiledTexture LoadTiledTexture(std::array<uint8_t, 2>* data, int width, int height, XYi mapSize);
    // For Shader_TiledEx. Indices start at zero, left to right, then top to bottom.
    TiledTexture LoadTiledTextureEx(uint16_t const* indices, int width, int height);
}

