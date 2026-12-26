#include "hud.h"
#include "simulation.h"
#include <d2d1.h>
#include <dwrite_1.h>
#include <wincodec.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace cake {
using Microsoft::WRL::ComPtr;
using namespace D2D1;
namespace {
void CheckResult(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Could not build cake3d HUD");
}
struct Rect {
    float x{}, y{}, w{}, h{};
    bool Contains(float px, float py) const {
        float d = std::max(0.f, std::abs(px - x) - (w - h) * .5f);
        return d * d + (py - y) * (py - y) <= h * h * .25f;
    }
    D2D1_ROUNDED_RECT Rounded(float extra = 0) const {
        float a = w * .5f + extra, b = h * .5f + extra;
        return RoundedRect(RectF(x - a, y - b, x + a, y + b), b, b);
    }
};
struct State {
    Mode mode{};
    Button hot{}, pressed{}, focus{};
    bool full{}, loading{};
    std::wstring_view hint;
    bool tooltip{};
    bool operator==(State const&) const = default;
};
constexpr wchar_t const* sans = L"Microsoft YaHei";
struct ModeButton {
    Button button;
    Mode mode;
    std::wstring_view label;
};
constexpr ModeButton modes[] = {
    {Button::Shake, Mode::Shake, L"晃一晃"},
    {Button::Scoop, Mode::Scoop, L"挖一勺"},
    {Button::Orbit, Mode::Orbit, L"转视角"},
};
} // namespace

struct Hud::Impl {
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> fonts;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> image;
    ComPtr<ID2D1RenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> ink;
    ComPtr<ID2D1StrokeStyle> stroke;
    State state;
    std::array<Rect, int(Button::Count)> buttons{};
    Rect dock;
    float width{}, height{}, scale{}, font{}, gap{}, icon{}, hintY{};
    bool compact{}, shortWindow{}, tiny{}, changed = true, framed{};
    double quiet{}, elapsed{}, hoverTime{}, fade = 1;
    Rect& ButtonRect(Button b) { return buttons[int(b)]; }

    Impl() {
        CheckResult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
        CheckResult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                        reinterpret_cast<IUnknown**>(fonts.GetAddressOf())));
        CheckResult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
        CheckResult(factory->CreateStrokeStyle(StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                                     D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
                                               nullptr, 0, &stroke));
    }

    void Resize(int w, int h, float dpi, ScreenConstants& screen) {
        scale = dpi;
        width = w / dpi;
        height = h / dpi;
        ink.Reset();
        rt.Reset();
        image.Reset();
        CheckResult(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &image));
        CheckResult(factory->CreateWicBitmapRenderTarget(
            image.Get(),
            RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                   PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96 * dpi,
                                   96 * dpi),
            &rt));
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        CheckResult(rt->CreateSolidColorBrush(ColorF(0xffffff), &ink));
        shortWindow = height <= 550;
        compact = width <= 720 || shortWindow;
        tiny = width <= 350;
        float diameter = compact ? 38.f : 44.f;
        float ty = (compact ? 21.f : height * .053f) + diameter * .5f;
        float tx = width - (compact ? 18.f : std::clamp(width * .036f, 24.f, 80.f)) - diameter * .5f;
        ButtonRect(Button::Expand) = {tx, ty, diameter, diameter};
        ButtonRect(Button::Reset) = {tx - diameter - (compact ? 8.f : 12.f), ty, diameter, diameter};
        font = tiny ? 13.f : compact ? 14.f : 15.f;
        icon = compact ? 20.f : 22.f;
        gap = tiny ? 4.f : compact ? 7.f : 9.f;
        float pad = tiny ? 11.f : compact ? std::clamp(width * .04f, 10.f, 20.f) : 22.f;
        float margin = shortWindow ? 5.f : compact ? 6.f : 7.f;
        float space = compact ? 1.f : 3.f;
        float bw = std::min(icon + gap + font * 3.21f + 2 * pad, (width - 2 * margin - 2 * space - 6) / 3);
        float bh = shortWindow ? 34.f : compact ? 42.f : 46.f;
        float bottom = shortWindow ? 8.f
                       : compact   ? std::max(height * .041f, 18.f)
                                   : std::max(height * .036f, 20.f);
        float hintH = compact ? 16.8f : 18.2f;
        hintY = height - bottom - hintH * .5f;
        float y = height - bottom - (shortWindow ? 0 : hintH + 12) - bh * .5f - margin;
        dock = {width * .5f, y, 3 * bw + 2 * space + 2 * margin, bh + 2 * margin};
        for (int i = 0; i < std::ssize(modes); ++i)
            ButtonRect(modes[i].button) = {dock.x + (i - 1) * (bw + space), y, bw, bh};
        screen.size = {float(w), float(h)};
        screen.scale = dpi;
        screen.dock = {dock.x * dpi, y * dpi, dock.w * .5f * dpi, dock.h * .5f * dpi};
        screen.tools = {ButtonRect(Button::Reset).x * dpi, tx * dpi, ty * dpi, diameter * .5f * dpi};
        changed = true;
    }

    ID2D1Brush* Color(UINT rgb, float opacity = 1) {
        ink->SetColor(ColorF(rgb, opacity));
        return ink.Get();
    }

    void Gradient(Rect r, D2D1_COLOR_F start, D2D1_COLOR_F end, bool horizontal = false) {
        D2D1_GRADIENT_STOP stops[] = {{0, start}, {1, end}};
        ComPtr<ID2D1GradientStopCollection> colors;
        CheckResult(rt->CreateGradientStopCollection(stops, 2, &colors));
        ComPtr<ID2D1LinearGradientBrush> brush;
        float x = horizontal ? r.w * .5f : r.h * .26f, y = horizontal ? 0 : r.h * .5f;
        CheckResult(rt->CreateLinearGradientBrush(
            LinearGradientBrushProperties({r.x - x, r.y - y}, {r.x + x, r.y + y}), colors.Get(), &brush));
        rt->FillRoundedRectangle(r.Rounded(), brush.Get());
    }
    void Glass(Rect r) {
        for (int i = 0; i < 6; ++i)
            rt->DrawRoundedRectangle(r.Rounded(float(i)), Color(0x1a0903, .036f - i * .005f), 2);
        Gradient(r, ColorF(0x302118, .75f), ColorF(0x170f0b, .73f));
        rt->DrawRoundedRectangle(r.Rounded(-.5f), Color(0xffebc3, .29f));
    }

    float Text(std::wstring_view s, float x, float y, float size, float spacing, UINT rgb,
               wchar_t const* family = sans, bool bold = false, bool italic = false, bool shadow = false) {
        ComPtr<IDWriteTextFormat> format;
        CheckResult(fonts->CreateTextFormat(family, nullptr,
                                            bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                            italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                                            DWRITE_FONT_STRETCH_NORMAL, size, L"zh-CN", &format));
        ComPtr<IDWriteTextLayout> layout;
        CheckResult(fonts->CreateTextLayout(s.data(), UINT32(s.size()), format.Get(), 1024, 140, &layout));
        ComPtr<IDWriteTextLayout1> tracked;
        CheckResult(layout.As(&tracked));
        CheckResult(tracked->SetCharacterSpacing(0, spacing * size, 0, {0, UINT32(s.size())}));
        DWRITE_TEXT_METRICS metrics{};
        CheckResult(layout->GetMetrics(&metrics));
        float l = x - metrics.width * .5f, t = y - metrics.height * .5f;
        if (shadow) {
            for (float dx : {-1.f, 0.f, 1.f})
                for (float dy : {0.f, 1.f, 2.f})
                    rt->DrawTextLayout({l + dx, t + dy}, layout.Get(), Color(0x1a0b05, .14f));
        }
        rt->DrawTextLayout({l, t}, layout.Get(), Color(rgb));
        return metrics.width;
    }

    void Line(float x, float y, float u, float v, float w = 1.6f) {
        rt->DrawLine({x, y}, {u, v}, ink.Get(), w, stroke.Get());
    }
    void Curve(D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_POINT_2F c, D2D1_POINT_2F d, float w = 1.6f) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        CheckResult(factory->CreatePathGeometry(&path));
        CheckResult(path->Open(&sink));
        sink->BeginFigure(a, D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddBezier({b, c, d});
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        CheckResult(sink->Close());
        rt->DrawGeometry(path.Get(), ink.Get(), w, stroke.Get());
    }
    void Star(float x, float y, float r) {
        auto center = Point2F(x, y);
        for (int i = 0; i < 4; ++i) {
            rt->SetTransform(Matrix3x2F::Rotation(i * 90.f, center));
            Curve({x, y - r}, {x, y - .28f * r}, {x + .28f * r, y}, {x + r, y}, 1.f);
        }
        rt->SetTransform(Matrix3x2F::Identity());
        if (r < 6) rt->FillEllipse(Ellipse(center, 1.4f, 1.4f), ink.Get());
    }

    void Symbol(Button b, float x, float y, float size, UINT rgb) {
        float k = size / 24;
        bool hot = b == state.hot;
        rt->SetTransform(Matrix3x2F::Translation(-12, -12) * Matrix3x2F::Scale(k, k) *
                         Matrix3x2F::Rotation(b == Button::Reset && hot ? -40.f : 0.f) *
                         Matrix3x2F::Translation(x, y));
        Color(rgb);
        switch (b) {
        case Button::Reset:
            Line(3, 4, 3, 10);
            Line(3, 10, 9, 10);
            Curve({3.3f, 9.5f}, {6, -1}, {21, 1.8f}, {21, 12});
            Curve({21, 12}, {21, 21.7f}, {7.6f, 24.6f}, {3.8f, 15.5f});
            break;
        case Button::Expand:
            for (float a : {-1.f, 1.f})
                for (float d : {-1.f, 1.f}) {
                    float l = state.full ? 3.5f : 8.f;
                    float u = 12 + a * l, v = 12 + d * l;
                    Line(u, v, 12 + a * (11.5f - l), v);
                    Line(u, v, u, 12 + d * (11.5f - l));
                }
            break;
        case Button::Shake:
            Curve({3.5f, 14.3f}, {9.17f, 16.17f}, {14.83f, 16.17f}, {20.5f, 14.3f});
            Curve({3.5f, 14.3f}, {6.16f, 20.7f}, {17.84f, 20.7f}, {20.5f, 14.3f});
            Line(6, 12, 7.2f, 7);
            Line(16.8f, 7, 18, 12);
            Curve({7.2f, 7}, {7.87f, 4.87f}, {16.13f, 4.87f}, {16.8f, 7});
            Curve({2.5f, 6.2f}, {1.3f, 7.93f}, {1.1f, 9.67f}, {1.9f, 11.4f});
            Curve({21.5f, 6.2f}, {22.7f, 7.93f}, {22.9f, 9.67f}, {22.1f, 11.4f});
            break;
        case Button::Scoop:
            Curve({12.7f, 5.1f}, {15.2f, 2.6f}, {19, 1.8f}, {20.7f, 3.5f});
            Curve({20.7f, 3.5f}, {22.3f, 5.1f}, {21.4f, 9.1f}, {18.9f, 11.5f});
            Curve({18.9f, 11.5f}, {17, 13.4f}, {14.9f, 13.5f}, {13.3f, 12.6f});
            Line(13.3f, 12.6f, 5.3f, 21.2f);
            Curve({5.3f, 21.2f}, {3.7f, 22.8f}, {1.1f, 20.4f}, {2.8f, 18.7f});
            Line(2.8f, 18.7f, 11.5f, 10.7f);
            Curve({11.5f, 10.7f}, {10.6f, 9}, {10.9f, 6.9f}, {12.7f, 5.1f});
            break;
        case Button::Orbit:
            for (int i = 0; i < 2; ++i) {
                Curve({8, 6.5f}, {4.3f, 7.4f}, {1.6f, 9.6f}, {1.6f, 12});
                Curve({1.6f, 12}, {1.6f, 14.4f}, {4.2f, 16.6f}, {8, 17.5f});
                Line(5.6f, 14.2f, 8.4f, 17.6f);
                Line(8.4f, 17.6f, 4.5f, 19.6f);
                rt->SetTransform(Matrix3x2F::Translation(-12, -12) * Matrix3x2F::Scale(-k, -k) *
                                 Matrix3x2F::Translation(x, y));
            }
            rt->DrawEllipse(Ellipse({12, 12}, 2.3f, 2.3f), ink.Get(), 1.6f);
            break;
        default:
            break;
        }
        rt->SetTransform(Matrix3x2F::Identity());
    }

    void Controls() {
        float title = tiny ? 21.f : compact ? 25.f : std::clamp(width * .028f, 29.f, 52.f);
        float sub = compact ? 16.f : std::clamp(width * .0155f, 18.f, 29.f);
        float spacing = compact ? .065f : .105f;
        float header = title * 6 * (1 + spacing);
        float x = (compact ? 22.f : std::clamp(width * .039f, 24.f, 88.f)) + header * .5f;
        float y = compact ? 23.f : height * .0535f;
        Text(L"圣诞焦糖布丁", x, y + title * .625f, title, spacing, 0xfff7e9, L"STSong", false, false, true);
        y += title * 1.25f + 6 + sub * .575f;
        x -= 1.5f;
        float subWidth = Text(L"Crème Caramel", x, y, sub, .042f, 0xf6d8a3, L"Georgia", false, true, true);
        float length = std::max(0.f, (header - 3 - subWidth) * .5f - 10);
        for (float sign : {-1.f, 1.f}) {
            float end = x + sign * (subWidth * .5f + 10);
            Gradient({end + sign * length * .5f, y, length, 1}, ColorF(0xf0cc8e, sign < 0 ? 0.f : .95f),
                     ColorF(0xf0cc8e, sign < 0 ? .95f : 0.f), true);
            Color(0xfada9e);
            Star(end + sign * 4.5f, y, 4.5f);
        }
        auto style = [&](Button b) {
            auto r = ButtonRect(b);
            if (state.focus == b) rt->DrawRoundedRectangle(r.Rounded(5), Color(0xfff3d2), 2);
            if (state.pressed == b) {
                r.w *= .94f;
                r.h *= .94f;
            }
            return r;
        };
        for (Button b : {Button::Reset, Button::Expand}) {
            auto r = style(b);
            if (state.hot == b) rt->FillRoundedRectangle(r.Rounded(), Color(0x80552d));
            Glass(r);
            Symbol(b, r.x, r.y, r.h * .477f, state.hot == b ? 0xffffff : 0xfff4da);
        }
        Glass(dock);
        for (auto [b, mode, label] : modes) {
            auto r = style(b);
            bool active = state.mode == mode;
            if (active)
                Gradient(r, ColorF(0xfff4da), ColorF(0xefcd97));
            else if (state.hot == b)
                rt->FillRoundedRectangle(r.Rounded(), Color(0xfff1d6, .11f));
            UINT rgb = active ? 0x3c230e : 0xfff7e9;
            float k = b == state.pressed ? .94f : 1.f;
            Symbol(b, r.x - (font * 3.21f + gap) * .5f * k, r.y, icon * k, rgb);
            Text(label, r.x + (icon + gap) * .5f * k, r.y, font * k, .07f, rgb, sans, active);
        }
        if (!shortWindow)
            Text(state.hint, width * .5f, hintY, compact ? 12.f : 13.f, compact ? .065f : .115f, 0xfff9e9, sans,
                 false, false, true);
        if (state.tooltip) {
            std::wstring_view titles[] = {L"",
                                          L"重新上桌 (R)",
                                          state.full ? L"退出全屏 (F)" : L"全屏 (F)",
                                          L"拖动盘子 (1)",
                                          L"银勺挖取 (2)",
                                          L"环绕与缩放 (3)"};
            auto r = ButtonRect(state.hot);
            float y = r.y + (state.hot <= Button::Expand ? 1.f : -1.f) * (r.h * .5f + 24);
            Rect tip{std::clamp(r.x, 64.f, width - 64), y, 118, 28};
            rt->FillRoundedRectangle(tip.Rounded(), Color(0x190f09, .92f));
            Text(titles[int(state.hot)], tip.x, y, 12, 0, 0xfff4da);
        }
    }

    void Paint(xx::DX12Texture& texture) {
        rt->BeginDraw();
        rt->Clear(ColorF(0, 0.f));
        if (state.loading) {
            Color(0xffe1ae);
            Star(width * .5f, height * .5f - 18, 20);
            Text(L"正在摆盘…", width * .5f, height * .5f + 29, 14, .18f, 0xffe1ae);
        } else
            Controls();
        CheckResult(rt->EndDraw());
        ComPtr<IWICBitmapLock> lock;
        CheckResult(image->Lock(nullptr, WICBitmapLockRead, &lock));
        UINT pitch, bytes;
        BYTE* data;
        CheckResult(lock->GetStride(&pitch));
        CheckResult(lock->GetDataPointer(&bytes, &data));
        texture.Upload(data, pitch);
    }
};

Hud::Hud() : impl(std::make_unique<Impl>()) {}
Hud::~Hud() = default;
void Hud::Resize(int w, int h, float dpi) {
    impl->Resize(w, h, dpi, screen);
    texture.Init(w, h, DXGI_FORMAT_R8G8B8A8_UNORM);
}
Button Hud::Hit(float x, float y) const {
    if (Hidden()) return Button::None;
    for (int i = 1; i < int(Button::Count); ++i)
        if (impl->buttons[i].Contains(x / impl->scale, y / impl->scale)) return Button(i);
    return Button::None;
}

void Hud::CycleFocus(bool backwards) {
    constexpr int last = int(Button::Count) - 1;
    int index = int(focus);
    if (backwards)
        focus = Button(index <= 1 ? last : index - 1);
    else
        focus = Button(index == last ? 1 : index + 1);
}

bool Hud::Hidden() const {
    return impl->framed;
}
void Hud::Reveal() {
    impl->quiet = 0;
    impl->framed = false;
}
void Hud::Update(Simulation const& sim, bool ready, bool full, double dt) {
    auto& p = *impl;
    p.elapsed += dt;
    p.quiet += dt;
    if (!full)
        Reveal();
    else if (p.quiet >= 3.2 && !sim.IsDragging() && !sim.IsBusy())
        p.framed = true;
    screen.opacity = std::clamp(screen.opacity + float((p.framed ? -dt : dt) / .35), 0.f, 1.f);
    if (ready) p.fade = std::max(0., p.fade - dt / .35);
    screen.boot = float(p.fade);
    screen.pulse = float(.75 - .25 * cos(tau * p.elapsed / 1.5));
    if (hot != Button::None && hot == p.state.hot && pressed == Button::None && !sim.IsDragging())
        p.hoverTime += dt;
    else
        p.hoverTime = 0;
    State state{sim.mode, hot, pressed, focus, full, !ready, sim.hint, p.hoverTime > .6 && p.hoverTime < 5};
    if (p.changed || state != p.state) {
        p.state = state;
        p.changed = false;
        p.Paint(texture);
    }
}
} // namespace cake
