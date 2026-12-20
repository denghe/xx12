#include "xx_capture.h"
#ifdef _WIN32
#include <windows.h>
#include <wincodec.h>
#include <objbase.h>
#include <wrl/client.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <optional>
#include <stdexcept>

namespace xx {
namespace {

using Microsoft::WRL::ComPtr;

void CheckHR(HRESULT hr, char const* msg) {
    if (FAILED(hr)) {
        throw std::runtime_error(std::format("{} (0x{:08X})", msg, static_cast<uint32_t>(hr)));
    }
}

struct ComScope {
    HRESULT hr{ E_FAIL };
    ComScope() : hr(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComScope() { if (SUCCEEDED(hr)) CoUninitialize(); }
};

float HalfToFloat(uint16_t h) {
    uint32_t sign = uint32_t(h & 0x8000u) << 16;
    uint32_t exp = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x03FFu;
    uint32_t bits{};
    if (exp == 0) {
        if (mant == 0) {
            bits = sign;
        } else {
            exp = 1;
            while (!(mant & 0x0400u)) {
                mant <<= 1;
                --exp;
            }
            mant &= 0x03FFu;
            bits = sign | ((exp + 112u) << 23) | (mant << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (mant << 13);
    } else {
        bits = sign | ((exp + 112u) << 23) | (mant << 13);
    }
    return std::bit_cast<float>(bits);
}

// ST 2084 maps absolute light to a full-range 16-bit code. One scRGB unit is 80 nits.
uint16_t LinearToPQ(double linear) {
    double const y = std::pow(std::clamp(linear / 125.0, 0.0, 1.0), 2610.0 / 16384.0);
    double const code = std::pow((3424.0 + 2413.0 * 32.0 * y) / (4096.0 + 2392.0 * 32.0 * y), 2523.0 / 32.0);
    return static_cast<uint16_t>(code * 65535.0 + 0.5);
}

void HdrRowToBT2020PQ(uint16_t const* src, uint16_t* dst, uint32_t width) {
    for (uint32_t x = 0; x < width; ++x, src += 4, dst += 3) {
        // Convert linear BT.709 primaries to BT.2020 before applying PQ.
        double const r = HalfToFloat(src[0]);
        double const g = HalfToFloat(src[1]);
        double const b = HalfToFloat(src[2]);
        dst[0] = LinearToPQ(0.627404 * r + 0.329283 * g + 0.043313 * b);
        dst[1] = LinearToPQ(0.069097 * r + 0.919540 * g + 0.011363 * b);
        dst[2] = LinearToPQ(0.016391 * r + 0.088013 * g + 0.895596 * b);
    }
}

uint8_t LinearToSRGB(float linear) {
    linear = std::clamp(linear, 0.0f, 1.0f);
    float const code = linear <= 0.0031308f ? 12.92f * linear : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
    return static_cast<uint8_t>(code * 255.0f + 0.5f);
}

// CF_DIB uses a packed header and bottom-up BGR rows aligned to four bytes.
// Input SDR pixels are DXGI_FORMAT_R8G8B8A8_UNORM (RGBA8); HDR pixels are RGBA16F scRGB.
std::vector<uint8_t> EncodeDib(void const* pixels, uint32_t width, uint32_t height, uint32_t pitch,
    bool hdr, float paperWhiteNits) {
    uint32_t const stride = (width * 3u + 3u) & ~3u;
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = static_cast<LONG>(width);
    header.biHeight = static_cast<LONG>(height);
    header.biPlanes = 1;
    header.biBitCount = 24;
    header.biCompression = BI_RGB;
    header.biSizeImage = stride * height;
    std::vector<uint8_t> dib(sizeof(header) + header.biSizeImage);
    std::memcpy(dib.data(), &header, sizeof(header));
    float const white = std::max(80.f, paperWhiteNits) / 80.f;
    float const peak = 1000.f / std::max(80.f, paperWhiteNits);
    for (uint32_t y = 0; y < height; ++y) {
        auto const* src = static_cast<uint8_t const*>(pixels) + static_cast<size_t>(y) * pitch;
        auto* dst = dib.data() + sizeof(header) + static_cast<size_t>(height - 1u - y) * stride;
        for (uint32_t x = 0; x < width; ++x, dst += 3) {
            if (!hdr) {
                auto const* rgba = src + static_cast<size_t>(x) * 4u;
                dst[0] = rgba[2];
                dst[1] = rgba[1];
                dst[2] = rgba[0];
                continue;
            }
            // Apply one extended Reinhard scale to all channels to preserve hue.
            auto const* rgb = reinterpret_cast<uint16_t const*>(src) + static_cast<size_t>(x) * 4u;
            float const r = HalfToFloat(rgb[0]) / white;
            float const g = HalfToFloat(rgb[1]) / white;
            float const b = HalfToFloat(rgb[2]) / white;
            float const v = std::max({ r, g, b, 0.0f });
            float const scale = (1.0f + v / (peak * peak)) / (1.0f + v);
            dst[0] = LinearToSRGB(b * scale);
            dst[1] = LinearToSRGB(g * scale);
            dst[2] = LinearToSRGB(r * scale);
        }
    }
    return dib;
}

std::vector<uint8_t> ReadStreamBytes(IStream* stream) {
    STATSTG stat{};
    CheckHR(stream->Stat(&stat, STATFLAG_NONAME), "IStream::Stat");
    LARGE_INTEGER zero{};
    CheckHR(stream->Seek(zero, STREAM_SEEK_SET, nullptr), "IStream::Seek");
    std::vector<uint8_t> data(static_cast<size_t>(stat.cbSize.QuadPart));
    ULONG read = 0;
    CheckHR(stream->Read(data.data(), static_cast<ULONG>(data.size()), &read), "IStream::Read");
    if (read != data.size()) throw std::runtime_error("Incomplete stream read");
    return data;
}

std::vector<uint8_t> EncodePng(void const* pixels, uint32_t width, uint32_t height, uint32_t pitch, bool hdr) {
    ComPtr<IWICImagingFactory> factory;
    CheckHR(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(factory.GetAddressOf())), "Create WIC factory");
    ComPtr<IStream> stream;
    CheckHR(CreateStreamOnHGlobal(nullptr, TRUE, stream.GetAddressOf()), "CreateStreamOnHGlobal");
    ComPtr<IWICBitmapEncoder> encoder;
    CheckHR(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf()), "Create PNG encoder");
    CheckHR(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Init PNG encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    CheckHR(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr), "Create PNG frame");
    CheckHR(frame->Initialize(nullptr), "Init PNG frame");
    CheckHR(frame->SetSize(width, height), "PNG SetSize");
    auto const wanted = hdr ? GUID_WICPixelFormat48bppRGB : GUID_WICPixelFormat24bppBGR;
    auto format = wanted;
    CheckHR(frame->SetPixelFormat(&format), "PNG SetPixelFormat");
    if (format != wanted) return {};

    std::vector<uint16_t> row(static_cast<size_t>(width) * 3u);
    // HDR source is top-down RGBA16F. SDR source is the bottom-up 24bpp BGR DIB buffer.
    for (uint32_t y = 0; y < height; ++y) {
        auto const* src = static_cast<uint8_t const*>(pixels) + static_cast<size_t>(hdr ? y : height - 1u - y) * pitch;
        if (hdr) {
            HdrRowToBT2020PQ(reinterpret_cast<uint16_t const*>(src), row.data(), width);
            UINT rowBytes = width * 6u;
            CheckHR(frame->WritePixels(1, rowBytes, rowBytes, reinterpret_cast<BYTE*>(row.data())), "PNG WritePixels HDR");
        } else {
            CheckHR(frame->WritePixels(1, pitch, pitch, const_cast<BYTE*>(src)), "PNG WritePixels SDR");
        }
    }
    CheckHR(frame->Commit(), "PNG frame Commit");
    CheckHR(encoder->Commit(), "PNG encoder Commit");

    auto png = ReadStreamBytes(stream.Get());
    if (png.size() < 33) return {};
    if (hdr) {
        // WIC adds sRGB and gAMA by default. Replace metadata between IHDR and IDAT
        // so the PQ samples never carry conflicting SDR tags.
        size_t offset = 33;
        while (offset + 12 <= png.size() && std::memcmp(png.data() + offset + 4, "IDAT", 4) != 0) {
            uint32_t length{};
            std::memcpy(&length, png.data() + offset, sizeof(length));
            offset += 12ull + std::byteswap(length);
        }
        if (offset + 12 > png.size()) return {};
        png.erase(png.begin() + 33, png.begin() + offset);
        // PNG cICP with BT.2020 (9), PQ (16), RGB (0), full range (1), then CRC-32.
        constexpr uint8_t cicp[] = { 0,0,0,4, 'c','I','C','P', 9,16,0,1, 0x4d,0x23,0x23,0xfe };
        png.insert(png.begin() + 33, std::begin(cicp), std::end(cicp));
    }
    return png;
}

std::vector<uint8_t> EncodeJxr(void const* pixels, uint32_t width, uint32_t height, uint32_t pitch) {
    ComPtr<IWICImagingFactory> factory;
    CheckHR(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(factory.GetAddressOf())), "Create WIC factory");
    ComPtr<IStream> stream;
    CheckHR(CreateStreamOnHGlobal(nullptr, TRUE, stream.GetAddressOf()), "CreateStreamOnHGlobal");
    ComPtr<IWICBitmapEncoder> encoder;
    CheckHR(factory->CreateEncoder(GUID_ContainerFormatWmp, nullptr, encoder.GetAddressOf()), "Create JXR encoder");
    CheckHR(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Init JXR encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> options;
    CheckHR(encoder->CreateNewFrame(frame.GetAddressOf(), options.GetAddressOf()), "Create JXR frame");
    PROPBAG2 prop{};
    wchar_t name[] = L"Lossless";
    prop.pstrName = name;
    VARIANT val{};
    val.vt = VT_BOOL;
    val.boolVal = VARIANT_TRUE;
    CheckHR(options->Write(1, &prop, &val), "JXR Lossless option");
    CheckHR(frame->Initialize(options.Get()), "Init JXR frame");
    CheckHR(frame->SetSize(width, height), "JXR SetSize");
    auto format = GUID_WICPixelFormat64bppRGBAHalf;
    CheckHR(frame->SetPixelFormat(&format), "JXR SetPixelFormat");
    if (format != GUID_WICPixelFormat64bppRGBAHalf) throw std::runtime_error("JXR requires FP16");
    CheckHR(frame->WritePixels(height, pitch, pitch * height,
        const_cast<BYTE*>(static_cast<BYTE const*>(pixels))), "JXR WritePixels");
    CheckHR(frame->Commit(), "JXR frame Commit");
    CheckHR(encoder->Commit(), "JXR encoder Commit");
    return ReadStreamBytes(stream.Get());
}

std::filesystem::path ExecutablePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (!n) return {};
        if (n < buf.size()) {
            buf.resize(n);
            return std::filesystem::path(buf);
        }
        buf.resize(buf.size() * 2);
    }
}

void WriteBytesExact(HANDLE file, std::vector<uint8_t> const& bytes) {
    size_t writtenTotal = 0;
    while (writtenTotal < bytes.size()) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(bytes.size() - writtenTotal, 64 * 1024 * 1024));
        DWORD written = 0;
        if (!WriteFile(file, bytes.data() + writtenTotal, chunk, &written, nullptr) || written != chunk) {
            throw std::runtime_error("Incomplete screenshot file write");
        }
        writtenTotal += written;
    }
}

std::filesystem::path SaveBytes(std::vector<uint8_t> const& bytes, wchar_t const* ext, std::filesystem::path const& outPath) {
    if (!outPath.empty()) {
        if (outPath.has_parent_path()) std::filesystem::create_directories(outPath.parent_path());
        HANDLE file = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Failed to create screenshot file");
        try {
            WriteBytesExact(file, bytes);
            CloseHandle(file);
        } catch (...) {
            CloseHandle(file);
            DeleteFileW(outPath.c_str());
            throw;
        }
        return outPath;
    }

    auto const exe = ExecutablePath();
    auto const dir = exe.parent_path();
    SYSTEMTIME now{};
    GetLocalTime(&now);
    auto const base = std::format(L"{}_{:04}{:02}{:02}-{:02}{:02}{:02}-{:03}",
        exe.stem().native(), now.wYear, now.wMonth, now.wDay,
        now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    for (uint32_t i = 0; ; ++i) {
        auto path = dir / ((i ? std::format(L"{}-{}", base, i) : base) + ext);
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            DWORD err = GetLastError();
            if (err == ERROR_FILE_EXISTS || err == ERROR_ALREADY_EXISTS) continue;
            throw std::runtime_error("Failed to create screenshot file");
        }
        try {
            WriteBytesExact(file, bytes);
            CloseHandle(file);
        } catch (...) {
            CloseHandle(file);
            DeleteFileW(path.c_str());
            throw;
        }
        return path;
    }
}

struct ClipboardBlock {
    UINT format{};
    HGLOBAL memory{};

    ClipboardBlock(UINT id, void const* data, size_t size)
        : format(id), memory(GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size)) {
        if (!memory) {
            format = 0;
            return;
        }
        if (void* bytes = GlobalLock(memory)) {
            std::memcpy(bytes, data, size);
            GlobalUnlock(memory);
        } else {
            format = 0;
        }
    }
    ~ClipboardBlock() { if (memory) GlobalFree(memory); }
    bool Publish() {
        if (!SetClipboardData(format, memory)) return false;
        memory = nullptr;
        return true;
    }
};

} // namespace

Screenshot EncodeScreenshot(void const* pixels, uint32_t width, uint32_t height, uint32_t pitch,
    bool hdr, float paperWhiteNits, bool saveFile, std::filesystem::path const& outPath) {
    Screenshot shot;
    if (!pixels || !width || !height || !pitch) return shot;
    ComScope com;
    try {
        shot.dib = EncodeDib(pixels, width, height, pitch, hdr, paperWhiteNits);
        shot.sdrPng = EncodePng(shot.dib.data() + sizeof(BITMAPINFOHEADER), width, height,
            (width * 3u + 3u) & ~3u, false);
        if (hdr) shot.hdrPng = EncodePng(pixels, width, height, pitch, true);
    } catch (std::exception const& error) {
        std::fprintf(stderr, "Screenshot encoding failed: %s\n", error.what());
    }
    if (saveFile && (hdr || !shot.sdrPng.empty())) {
        try {
            if (hdr && outPath.empty()) {
                auto jxr = EncodeJxr(pixels, width, height, pitch);
                shot.savedFile = SaveBytes(jxr, L".jxr", outPath);
            } else if (hdr && outPath.extension() == L".jxr") {
                auto jxr = EncodeJxr(pixels, width, height, pitch);
                shot.savedFile = SaveBytes(jxr, L".jxr", outPath);
            } else if (hdr && !shot.hdrPng.empty()) {
                shot.savedFile = SaveBytes(shot.hdrPng, L".png", outPath);
            } else {
                shot.savedFile = SaveBytes(shot.sdrPng, L".png", outPath);
            }
        } catch (std::exception const& error) {
            std::fprintf(stderr, "Screenshot save failed: %s\n", error.what());
        }
    }
    return shot;
}

Screenshot CaptureBackbuffer(bool saveFile, std::filesystem::path const& outPath, bool compose) {
    auto data = DX12ReadbackOutput(compose);
    if (!data) return {};
    return EncodeScreenshot(data.pixels.data(), data.width, data.height, data.rowPitch,
        data.hdr, data.paperWhiteNits, saveFile, outPath);
}

bool CopyScreenshotToClipboard(void* hwnd, Screenshot const& shot) {
    if (shot.sdrPng.empty() || shot.dib.empty()) return false;
    ClipboardBlock bitmap(CF_DIB, shot.dib.data(), shot.dib.size());
    ClipboardBlock png(RegisterClipboardFormatW(L"PNG"), shot.sdrPng.data(), shot.sdrPng.size());
    // Keep PQ data under a private format so consumers expecting ordinary sRGB PNG never misread it.
    std::optional<ClipboardBlock> hdr;
    if (!shot.hdrPng.empty()) {
        hdr.emplace(RegisterClipboardFormatW(L"xx12 HDR PNG"), shot.hdrPng.data(), shot.hdrPng.size());
    }
    if (!bitmap.format || !png.format || (hdr && !hdr->format)) return false;
    HWND window = static_cast<HWND>(hwnd);
    for (int retry = 0; !OpenClipboard(window); ++retry) {
        if (retry >= 10) return false;
        Sleep(5);
    }
    bool const copied = EmptyClipboard() && bitmap.Publish() && png.Publish() && (!hdr || hdr->Publish());
    CloseClipboard();
    return copied;
}

} // namespace xx
#else
namespace xx {
Screenshot EncodeScreenshot(void const*, uint32_t, uint32_t, uint32_t, bool, float, bool, std::filesystem::path const&) { return {}; }
Screenshot CaptureBackbuffer(bool, std::filesystem::path const&, bool) { return {}; }
bool CopyScreenshotToClipboard(void*, Screenshot const&) { return false; }
} // namespace xx
#endif
