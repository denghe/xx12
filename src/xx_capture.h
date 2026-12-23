#pragma once
#include "xx_dx12.h"
#include <filesystem>

namespace xx {

    struct Screenshot {
        std::vector<uint8_t> dib;      // CF_DIB (24bpp bottom-up BGR)
        std::vector<uint8_t> sdrPng;   // sRGB 24bpp PNG (safe for clipboard)
        std::vector<uint8_t> hdrPng;   // BT.2020 PQ 48bpp PNG with cICP chunk (HDR only)
        std::filesystem::path savedFile;
        explicit operator bool() const { return !dib.empty() && !sdrPng.empty(); }
    };

    // Encode raw DX12 backbuffer pixels (RGBA16F scRGB when hdr=true, RGBA8 sRGB when hdr=false).
    // When saveFile is true, saves .jxr for HDR or .png for SDR (to outPath if non-empty, else next to the executable).
    // Set encodeClipboard = false when only saving to disk (skips DIB and redundant PNG encoding for HDR).
    Screenshot EncodeScreenshot(void const* pixels, uint32_t width, uint32_t height, uint32_t pitch,
        bool hdr, float paperWhiteNits = 203.f, bool saveFile = false, std::filesystem::path const& outPath = {},
        bool encodeClipboard = true);

    // Read back the current DX12 swapchain backbuffer (no foreground desktop scraping) and encode it.
    Screenshot CaptureBackbuffer(bool saveFile = false, std::filesystem::path const& outPath = {}, bool compose = true,
        bool encodeClipboard = true);

    // Queue a zero-wait async GPU DMA screenshot for the next DX12Present().
    // Set copyToClipboard = false to save only the file without touching the clipboard.
    // Returns false and drops the request if all pooled readback slots are busy.
    bool RequestAsyncCapture(std::filesystem::path outPath = {}, bool copyToClipboard = true);

    // Non-blocking poll that hands GPU-completed readback slots to the single persistent worker thread.
    void PollAsyncCapture();

    // Stop and join the background capture worker thread (call before DXShutdown()).
    void ShutdownCapture();

    // Publish SDR CF_DIB + PNG (and private HDR PNG format when present) to the Win32 clipboard.
    bool CopyScreenshotToClipboard(void* hwnd, Screenshot const& shot);

} // namespace xx
