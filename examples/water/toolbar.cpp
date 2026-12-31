#include "demo.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <stdexcept>
#include <string>

namespace water {
using namespace D2D1;
using Microsoft::WRL::ComPtr;
namespace {
void require(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Could not render toolbar");
}
constexpr wchar_t const* labels[2][8] = {{L"Reef", L"Bay", L"Inlet", L"Low", L"High", L"Storm", L"Night", L"Sound"},
                                         {L"礁岸", L"全景", L"潮沟", L"低潮", L"高潮", L"风暴", L"夜色", L"浪声"}};
constexpr float left(int i) {
    return 303.f + 80 * i + (i >= 3 ? 19.f : 0.f) + (i >= 6 ? 19.f : 0.f);
}
} // namespace

int Toolbar::hit(V2 p) const {
    if (!state.visible || p.x < 297 || p.x >= 983 || p.y < 648 || p.y >= 696) return -1;
    if (p.y >= 654 && p.y < 690)
        for (int i = 0; i < 8; i++)
            if (p.x >= left(i) && p.x < left(i) + 76) return i;
    return -2; // Panel padding and separators also consume clicks.
}

struct Toolbar::Paint {
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> fonts;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> image;
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<IDWriteTextFormat> text;
    int width{}, height{};
    State last{};
    bool dirty = true;

    Paint() {
        require(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
        require(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                    reinterpret_cast<IUnknown**>(fonts.GetAddressOf())));
        require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
    }
    void resize(int w, int h, bool chinese) {
        width = w;
        height = h;
        brush.Reset();
        target.Reset();
        image.Reset();
        text.Reset();
        require(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &image));
        require(factory->CreateWicBitmapRenderTarget(
            image.Get(),
            RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                   PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                   96.f * w / 1280, 96.f * h / 720),
            &target));
        require(target->CreateSolidColorBrush(ColorF(0xffffff), &brush));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        require(fonts->CreateTextFormat(chinese ? L"Microsoft YaHei UI" : L"Segoe UI", nullptr,
                                        DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                        DWRITE_FONT_STRETCH_NORMAL, 16, chinese ? L"zh-CN" : L"en-US", &text));
        text->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        text->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        dirty = true;
    }
    ID2D1Brush* ink(unsigned color, float alpha = 1.f) {
        brush->SetColor(ColorF(color, alpha));
        return brush.Get();
    }
    void drawText(std::wstring const& str, D2D1_RECT_F rect, unsigned color) {
        target->DrawText(str.c_str(), UINT(str.size()), text.Get(), rect, ink(color));
    }
    void render(State const& s, xx::Texture& texture) {
        if (!dirty && last == s) return;
        target->BeginDraw();
        target->Clear(ColorF(0, 0.f));
        if (s.visible) {
            target->FillRoundedRectangle(RoundedRect(RectF(297, 648, 983, 696), 24, 24),
                                         ink(0x082a34, 237.f / 255));
            for (float x : {550.5f, 809.5f})
                target->DrawLine(Point2F(x, 653), Point2F(x, 691), ink(0x84959b, .85f));
            for (int i = 0; i < 8; i++) {
                bool selected = i < 3    ? i == s.view
                                : i < 6  ? (s.view != 2 && i == s.tide + 3)
                                : i == 6 ? s.night
                                         : s.playing;
                bool hot = s.hover == i;
                auto rect = RectF(left(i), 654, left(i) + 76, 690);
                if (selected || hot || s.pressed == i) {
                    auto color = selected ? (hot ? 0xbaf9e7 : 0xa4ecdc) : (s.pressed == i ? 0xa4ecdc : 0x2a555f);
                    target->FillRoundedRectangle(RoundedRect(rect, 18, 18), ink(color));
                }
                drawText(labels[s.chinese][i], rect, selected || s.pressed == i ? 0x073538 : 0xe6f6f5);
            }
            if (s.hint && s.hover >= 0) {
                float x = left(s.hover) + 38;
                auto rect = RectF(x - 54, 606, x + 54, 638);
                target->FillRoundedRectangle(RoundedRect(rect, 6, 6), ink(0x082a34, .94f));
                drawText(std::wstring(labels[s.chinese][s.hover]) + L"  ·  " + L"VVV123NM"[s.hover], rect,
                         0xe6f6f5);
            }
        }
        require(target->EndDraw());
        WICRect bounds{0, 0, width, height};
        ComPtr<IWICBitmapLock> lock;
        require(image->Lock(&bounds, WICBitmapLockRead, &lock));
        UINT stride{}, bytes{};
        BYTE* pixels{};
        require(lock->GetStride(&stride));
        require(lock->GetDataPointer(&bytes, &pixels));
        texture.texture.Upload(pixels, stride);
        last = s;
        dirty = false;
    }
};

Toolbar::Toolbar() = default;
Toolbar::~Toolbar() = default;
void Toolbar::resize(int w, int h) {
    if (!paint) paint = std::make_unique<Paint>();
    if (w == paint->width && h == paint->height) return;
    paint->resize(w, h, state.chinese);
    texture.texture.Init(w, h, DXGI_FORMAT_B8G8R8A8_UNORM);
    texture.SetParm(xx::TextureFilter::Linear);
}
void Toolbar::update(double dt, int hover) {
    hoverTime = hover >= 0 && hover == state.hover ? hoverTime + dt : 0;
    state.hover = hover;
    state.hint = hoverTime >= .5 && state.pressed < 0;
    paint->render(state, texture);
}
} // namespace water
