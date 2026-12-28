#include "xx_capture.h"
#ifdef _WIN32
#include <windows.h>
#include <wincodec.h>
#include <objbase.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <format>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>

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
    static auto const lut = [] {
        std::array<uint8_t, 4096> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            float v = static_cast<float>(i) / static_cast<float>(t.size() - 1);
            float c = v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
            t[i] = static_cast<uint8_t>(c * 255.0f + 0.5f);
        }
        return t;
    }();
    int idx = static_cast<int>(std::clamp(linear, 0.0f, 1.0f) * 4095.0f + 0.5f);
    return lut[static_cast<size_t>(idx)];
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

uint32_t PngCrc32Update(uint32_t crc, uint8_t const* data, size_t size) {
    static auto const table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            t[n] = c;
        }
        return t;
    }();
    for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return crc;
}

void PngAppendU32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v >> 24));
    out.push_back(static_cast<uint8_t>(v >> 16));
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v));
}

void PngAppendChunk(std::vector<uint8_t>& out, char const* type, uint8_t const* data, size_t size) {
    PngAppendU32(out, static_cast<uint32_t>(size));
    out.insert(out.end(), type, type + 4);
    if (size) out.insert(out.end(), data, data + size);
    uint32_t crc = PngCrc32Update(0xFFFFFFFFu, reinterpret_cast<uint8_t const*>(type), 4);
    if (size) crc = PngCrc32Update(crc, data, size);
    PngAppendU32(out, crc ^ 0xFFFFFFFFu);
}

// Self-contained 48-bit PNG writer (BT.2020 primaries + PQ transfer + cICP chunk).
// WIC's 48bppRGB PNG encoder fails under Wine/Proton (WritePixels E_INVALIDARG), so HDR PNG
// captures use stored-deflate output here instead of WIC.
std::vector<uint8_t> EncodeHdrPng48(void const* pixels, uint32_t width, uint32_t height, uint32_t pitch) {
    if (!width || !height) return {};
    std::vector<uint8_t> raw;
    size_t const rowBytes = static_cast<size_t>(width) * 6u;
    raw.reserve((rowBytes + 1u) * height);
    std::vector<uint16_t> row(static_cast<size_t>(width) * 3u);
    for (uint32_t y = 0; y < height; ++y) {
        auto const* src = static_cast<uint8_t const*>(pixels) + static_cast<size_t>(y) * pitch;
        HdrRowToBT2020PQ(reinterpret_cast<uint16_t const*>(src), row.data(), width);
        raw.push_back(0); // filter type None
        for (uint16_t v : row) {
            raw.push_back(static_cast<uint8_t>(v >> 8));
            raw.push_back(static_cast<uint8_t>(v));
        }
    }

    std::vector<uint8_t> out;
    out.reserve(raw.size() + (raw.size() / 65535u) * 5u + 128u);
    static constexpr uint8_t kSignature[8]{ 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    out.insert(out.end(), std::begin(kSignature), std::end(kSignature));
    uint8_t ihdr[13]{
        static_cast<uint8_t>(width >> 24), static_cast<uint8_t>(width >> 16),
        static_cast<uint8_t>(width >> 8), static_cast<uint8_t>(width),
        static_cast<uint8_t>(height >> 24), static_cast<uint8_t>(height >> 16),
        static_cast<uint8_t>(height >> 8), static_cast<uint8_t>(height),
        16, 2, 0, 0, 0 // 16-bit, truecolor RGB, deflate, adaptive filter, no interlace
    };
    PngAppendChunk(out, "IHDR", ihdr, sizeof(ihdr));
    static constexpr uint8_t kCicp[4]{ 9, 16, 0, 1 }; // BT.2020, PQ, RGB, full range
    PngAppendChunk(out, "cICP", kCicp, sizeof(kCicp));
    {
        std::vector<uint8_t> z;
        z.reserve(raw.size() + (raw.size() / 65535u) * 5u + 16u);
        z.push_back(0x78); // zlib: deflate, 32K window
        z.push_back(0x01); // no preset dict, fastest compression, valid FCHECK
        size_t offset = 0;
        while (offset < raw.size()) {
            size_t const chunk = std::min<size_t>(raw.size() - offset, 65535u);
            bool const last = (offset + chunk) == raw.size();
            z.push_back(last ? 1 : 0); // stored block (BTYPE=00), BFINAL as needed
            z.push_back(static_cast<uint8_t>(chunk));
            z.push_back(static_cast<uint8_t>(chunk >> 8));
            uint16_t const nlen = static_cast<uint16_t>(~static_cast<uint16_t>(chunk));
            z.push_back(static_cast<uint8_t>(nlen));
            z.push_back(static_cast<uint8_t>(nlen >> 8));
            z.insert(z.end(), raw.begin() + offset, raw.begin() + offset + chunk);
            offset += chunk;
        }
        uint32_t a = 1, b = 0;
        for (uint8_t byte : raw) {
            a = (a + byte) % 65521u;
            b = (b + a) % 65521u;
        }
        PngAppendU32(z, (b << 16) | a); // Adler-32 of uncompressed data
        PngAppendChunk(out, "IDAT", z.data(), z.size());
    }
    PngAppendChunk(out, "IEND", nullptr, 0);
    return out;
}

std::vector<uint8_t> EncodePng(void const* pixels, uint32_t width, uint32_t height, uint32_t pitch, bool hdr) {
    if (hdr) return EncodeHdrPng48(pixels, width, height, pitch);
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
    auto const wanted = GUID_WICPixelFormat24bppBGR;
    auto format = wanted;
    CheckHR(frame->SetPixelFormat(&format), "PNG SetPixelFormat");
    if (format != wanted) return {};

    // SDR source is the bottom-up 24bpp BGR DIB buffer.
    for (uint32_t y = 0; y < height; ++y) {
        auto const* src = static_cast<uint8_t const*>(pixels) + static_cast<size_t>(height - 1u - y) * pitch;
        CheckHR(frame->WritePixels(1, pitch, pitch, const_cast<BYTE*>(src)), "PNG WritePixels SDR");
    }
    CheckHR(frame->Commit(), "PNG frame Commit");
    CheckHR(encoder->Commit(), "PNG encoder Commit");

    auto png = ReadStreamBytes(stream.Get());
    if (png.size() < 33) return {};
    return png;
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

std::filesystem::path AllocateCapturePath(wchar_t const* ext, std::filesystem::path const& outPath) {
    if (!outPath.empty()) {
        if (outPath.has_parent_path()) std::filesystem::create_directories(outPath.parent_path());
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
        if (!std::filesystem::exists(path)) return path;
    }
}

// Fast seekable in-memory IStream backed by std::vector (exponential growth).
// Avoids both CreateStreamOnHGlobal's O(n^2) GlobalReAlloc and IWICStream's
// thousands of tiny unbuffered file WriteFile syscalls during JXR Commit().
class FastMemStream final : public IStream {
public:
    std::atomic<ULONG> ref_{ 1 };
    std::vector<uint8_t> buf;
    size_t pos{};

    explicit FastMemStream(size_t reserveBytes = 16 * 1024 * 1024) {
        buf.reserve(reserveBytes);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IStream || riid == IID_ISequentialStream) {
            *ppv = static_cast<IStream*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE Read(void* pv, ULONG cb, ULONG* pcbRead) override {
        if (!pv && cb) return STG_E_INVALIDPOINTER;
        size_t avail = pos < buf.size() ? buf.size() - pos : 0;
        ULONG n = static_cast<ULONG>(std::min<size_t>(avail, cb));
        if (n) std::memcpy(pv, buf.data() + pos, n);
        pos += n;
        if (pcbRead) *pcbRead = n;
        return n == cb ? S_OK : S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE Write(void const* pv, ULONG cb, ULONG* pcbWritten) override {
        if (!pv && cb) return STG_E_INVALIDPOINTER;
        size_t end = pos + cb;
        if (end > buf.size()) buf.resize(end);
        if (cb) std::memcpy(buf.data() + pos, pv, cb);
        pos = end;
        if (pcbWritten) *pcbWritten = cb;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER dlibMove, DWORD dwOrigin, ULARGE_INTEGER* plibNewPosition) override {
        int64_t base = 0;
        if (dwOrigin == STREAM_SEEK_CUR) base = static_cast<int64_t>(pos);
        else if (dwOrigin == STREAM_SEEK_END) base = static_cast<int64_t>(buf.size());
        else if (dwOrigin != STREAM_SEEK_SET) return STG_E_INVALIDFUNCTION;
        int64_t next = base + dlibMove.QuadPart;
        if (next < 0) return STG_E_INVALIDFUNCTION;
        pos = static_cast<size_t>(next);
        if (plibNewPosition) plibNewPosition->QuadPart = pos;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER libNewSize) override {
        buf.resize(static_cast<size_t>(libNewSize.QuadPart));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Stat(STATSTG* pstatstg, DWORD) override {
        if (!pstatstg) return STG_E_INVALIDPOINTER;
        std::memset(pstatstg, 0, sizeof(*pstatstg));
        pstatstg->type = STGTY_STREAM;
        pstatstg->cbSize.QuadPart = buf.size();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Clone(IStream**) override { return E_NOTIMPL; }
};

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

void WriteSdrPngFile(std::filesystem::path const& path, void const* pixels, uint32_t width, uint32_t height, uint32_t pitch) {
    uint32_t const stride = (width * 3u + 3u) & ~3u;
    std::vector<uint8_t> bgr(static_cast<size_t>(stride) * height);
    for (uint32_t y = 0; y < height; ++y) {
        auto const* src = static_cast<uint8_t const*>(pixels) + static_cast<size_t>(y) * pitch;
        auto* dst = bgr.data() + static_cast<size_t>(y) * stride;
        for (uint32_t x = 0; x < width; ++x, src += 4, dst += 3) {
            dst[0] = src[2];
            dst[1] = src[1];
            dst[2] = src[0];
        }
    }
    ComPtr<IWICImagingFactory> factory;
    CheckHR(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(factory.GetAddressOf())), "Create WIC factory");
    ComPtr<IWICStream> stream;
    CheckHR(factory->CreateStream(stream.GetAddressOf()), "Create WIC stream");
    CheckHR(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "Init PNG file stream");
    ComPtr<IWICBitmapEncoder> encoder;
    CheckHR(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf()), "Create PNG encoder");
    CheckHR(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Init PNG encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    CheckHR(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr), "Create PNG frame");
    CheckHR(frame->Initialize(nullptr), "Init PNG frame");
    CheckHR(frame->SetSize(width, height), "PNG SetSize");
    auto format = GUID_WICPixelFormat24bppBGR;
    CheckHR(frame->SetPixelFormat(&format), "PNG SetPixelFormat");
    if (format != GUID_WICPixelFormat24bppBGR) throw std::runtime_error("PNG requires 24bpp BGR");
    CheckHR(frame->WritePixels(height, stride, stride * height, bgr.data()), "PNG WritePixels SDR");
    CheckHR(frame->Commit(), "PNG frame Commit");
    CheckHR(encoder->Commit(), "PNG encoder Commit");
}

void WriteJxrFile(std::filesystem::path const& path, void const* pixels, uint32_t width, uint32_t height, uint32_t pitch) {
    ComPtr<IWICImagingFactory> factory;
    CheckHR(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(factory.GetAddressOf())), "Create WIC factory");
    ComPtr<FastMemStream> stream;
    stream.Attach(new FastMemStream(static_cast<size_t>(pitch) * height / 2u));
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
    // Drop the unused alpha channel on opaque swapchain backbuffers: same RGBA16F stride,
    // zero conversion/copy, ~25% smaller lossless JXR and faster single-threaded WIC encode.
    auto format = GUID_WICPixelFormat64bppRGBHalf;
    CheckHR(frame->SetPixelFormat(&format), "JXR SetPixelFormat");
    if (format != GUID_WICPixelFormat64bppRGBHalf && format != GUID_WICPixelFormat64bppRGBAHalf) {
        throw std::runtime_error("JXR requires FP16");
    }
    CheckHR(frame->WritePixels(height, pitch, pitch * height,
        const_cast<BYTE*>(static_cast<BYTE const*>(pixels))), "JXR WritePixels");
    CheckHR(frame->Commit(), "JXR frame Commit");
    CheckHR(encoder->Commit(), "JXR encoder Commit");

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Failed to create screenshot file");
    try {
        WriteBytesExact(file, stream->buf);
        CloseHandle(file);
    } catch (...) {
        CloseHandle(file);
        DeleteFileW(path.c_str());
        throw;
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

std::filesystem::path SaveHdrPng(std::filesystem::path const& outPath, void const* pixels, uint32_t width,
    uint32_t height, uint32_t pitch, std::vector<uint8_t>& pngCache) {
    if (pngCache.empty()) pngCache = EncodePng(pixels, width, height, pitch, true);
    if (pngCache.empty()) throw std::runtime_error("HDR PNG encoding failed");
    auto target = outPath;
    if (!target.empty() && target.extension() == L".jxr") target.replace_extension(L".png");
    return SaveBytes(pngCache, L".png", target);
}

std::filesystem::path SaveHdrScreenshot(std::filesystem::path const& outPath, void const* pixels, uint32_t width,
    uint32_t height, uint32_t pitch, std::vector<uint8_t>& pngCache) {
    if (outPath.empty() || outPath.extension() == L".jxr") {
        auto path = AllocateCapturePath(L".jxr", outPath);
        try {
            WriteJxrFile(path, pixels, width, height, pitch);
            return path;
        } catch (std::exception const& jxrError) {
            DeleteFileW(path.c_str());
            // Wine/Proton's WIC has no JPEG XR encoder (WINCODEC_ERR_COMPONENTNOTFOUND).
            std::fprintf(stderr, "Screenshot JXR unavailable (%s); saving 48-bit HDR PNG instead\n", jxrError.what());
            try {
                return SaveHdrPng(outPath, pixels, width, height, pitch, pngCache);
            } catch (std::exception const& pngError) {
                throw std::runtime_error(std::format("JXR failed ({}), HDR PNG failed ({})", jxrError.what(), pngError.what()));
            }
        }
    }
    return SaveHdrPng(outPath, pixels, width, height, pitch, pngCache);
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
    bool hdr, float paperWhiteNits, bool saveFile, std::filesystem::path const& outPath, bool encodeClipboard) {
    Screenshot shot;
    if (!pixels || !width || !height || !pitch) return shot;
    ComScope com;
    if (saveFile && !encodeClipboard) {
        try {
            if (hdr) {
                std::vector<uint8_t> pngCache;
                shot.savedFile = SaveHdrScreenshot(outPath, pixels, width, height, pitch, pngCache);
            } else {
                auto path = AllocateCapturePath(L".png", outPath);
                try {
                    WriteSdrPngFile(path, pixels, width, height, pitch);
                    shot.savedFile = std::move(path);
                } catch (...) {
                    DeleteFileW(path.c_str());
                    throw;
                }
            }
        } catch (std::exception const& error) {
            std::fprintf(stderr, "Screenshot save failed: %s\n", error.what());
        }
        return shot;
    }
    if (encodeClipboard || !hdr) {
        try {
            shot.dib = EncodeDib(pixels, width, height, pitch, hdr, paperWhiteNits);
            shot.sdrPng = EncodePng(shot.dib.data() + sizeof(BITMAPINFOHEADER), width, height,
                (width * 3u + 3u) & ~3u, false);
            if (hdr && encodeClipboard) shot.hdrPng = EncodePng(pixels, width, height, pitch, true);
        } catch (std::exception const& error) {
            std::fprintf(stderr, "Screenshot encoding failed: %s\n", error.what());
        }
    }
    if (saveFile && (hdr || !shot.sdrPng.empty())) {
        try {
            if (hdr) {
                shot.savedFile = SaveHdrScreenshot(outPath, pixels, width, height, pitch, shot.hdrPng);
            } else {
                shot.savedFile = SaveBytes(shot.sdrPng, L".png", outPath);
            }
        } catch (std::exception const& error) {
            std::fprintf(stderr, "Screenshot save failed: %s\n", error.what());
        }
    }
    return shot;
}

Screenshot CaptureBackbuffer(bool saveFile, std::filesystem::path const& outPath, bool compose, bool encodeClipboard) {
    auto data = DX12ReadbackOutput(compose);
    if (!data) return {};
    return EncodeScreenshot(data.pixels.data(), data.width, data.height, data.rowPitch,
        data.hdr, data.paperWhiteNits, saveFile, outPath, encodeClipboard);
}

struct CaptureJob {
    DX12ReadbackHandle handle;
    std::filesystem::path outPath;
    bool copyToClipboard{ true };
};

struct CaptureWorker {
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<CaptureJob> queue;
    std::array<std::filesystem::path, 4> slotPaths{};
    std::array<bool, 4> slotCopyToClipboard{ true, true, true, true };
    std::thread thread;
    bool stopping{};
    bool started{};

    void EnsureStarted() {
        if (started) return;
        started = true;
        stopping = false;
        thread = std::thread([this] { Run(); });
    }

    void Run() {
        ComScope com;
        for (;;) {
            CaptureJob job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [this] { return stopping || !queue.empty(); });
                if (stopping && queue.empty()) break;
                job = std::move(queue.front());
                queue.pop_front();
            }
            try {
                auto t0 = std::chrono::steady_clock::now();
                // 1. Save file first so it hits disk as fast as possible.
                auto shot = EncodeScreenshot(job.handle.data, job.handle.width, job.handle.height,
                    job.handle.rowPitch, job.handle.hdr, job.handle.paperWhiteNits, true, job.outPath, false);
                auto fileMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

                // 2. Publish SDR CF_DIB + PNG to the clipboard on the same background thread so Ctrl+V works.
                bool copied = false;
                double clipMs = 0;
                if (job.copyToClipboard) {
                    auto t1 = std::chrono::steady_clock::now();
                    Screenshot clip;
                    clip.dib = EncodeDib(job.handle.data, job.handle.width, job.handle.height,
                        job.handle.rowPitch, job.handle.hdr, job.handle.paperWhiteNits);
                    clip.sdrPng = EncodePng(clip.dib.data() + sizeof(BITMAPINFOHEADER), job.handle.width, job.handle.height,
                        (job.handle.width * 3u + 3u) & ~3u, false);
                    copied = CopyScreenshotToClipboard(nullptr, clip);
                    clipMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
                }

                if (!shot.savedFile.empty()) {
                    std::fprintf(stdout, "Screenshot saved: %s (file=%.1f ms, clip=%.1f ms, copied=%d, %ux%u, %s)\n",
                        shot.savedFile.string().c_str(), fileMs, clipMs, copied ? 1 : 0,
                        job.handle.width, job.handle.height, job.handle.hdr ? "HDR" : "SDR");
                    std::fflush(stdout);
                }
            } catch (std::exception const& error) {
                std::fprintf(stderr, "Async screenshot failed: %s\n", error.what());
            }
            DX12ReleaseReadback(job.handle);
        }
    }

    void Stop() {
        if (!started) return;
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        cv.notify_all();
        if (thread.joinable()) thread.join();
        started = false;
        stopping = false;
    }

    ~CaptureWorker() { Stop(); }
};

CaptureWorker& GetCaptureWorker() {
    static CaptureWorker worker;
    return worker;
}

bool RequestAsyncCapture(std::filesystem::path outPath, bool copyToClipboard) {
    int32_t slot = DX12RequestOutputReadback();
    if (slot < 0) return false;
    auto& w = GetCaptureWorker();
    w.EnsureStarted();
    if (static_cast<size_t>(slot) < w.slotPaths.size()) {
        std::lock_guard<std::mutex> lock(w.mutex);
        w.slotPaths[slot] = std::move(outPath);
        w.slotCopyToClipboard[slot] = copyToClipboard;
    }
    return true;
}

void PollAsyncCapture() {
    auto& w = GetCaptureWorker();
    if (!w.started) return;
    while (auto handle = DX12AcquireCompletedReadback()) {
        CaptureJob job;
        job.handle = handle;
        {
            std::lock_guard<std::mutex> lock(w.mutex);
            if (handle.slot < w.slotPaths.size()) {
                job.outPath = std::move(w.slotPaths[handle.slot]);
                w.slotPaths[handle.slot].clear();
                job.copyToClipboard = w.slotCopyToClipboard[handle.slot];
                w.slotCopyToClipboard[handle.slot] = true;
            }
            w.queue.push_back(std::move(job));
        }
        w.cv.notify_one();
    }
}

void ShutdownCapture() {
    GetCaptureWorker().Stop();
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
Screenshot EncodeScreenshot(void const*, uint32_t, uint32_t, uint32_t, bool, float, bool, std::filesystem::path const&, bool) { return {}; }
Screenshot CaptureBackbuffer(bool, std::filesystem::path const&, bool, bool) { return {}; }
bool RequestAsyncCapture(std::filesystem::path, bool) { return false; }
void PollAsyncCapture() {}
void ShutdownCapture() {}
bool CopyScreenshotToClipboard(void*, Screenshot const&) { return false; }
} // namespace xx
#endif
