#include "hud.h"
#include "hud_model.h"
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
    if (FAILED(hr)) {
        throw std::runtime_error("Could not build cake3d HUD");
    }
}

struct Rect {
    float x{}, y{}, w{}, h{};

    bool Contains(float px, float py) const {
        float dx = std::max(0.0f, std::abs(px - x) - (w - h) * 0.5f);
        return dx * dx + (py - y) * (py - y) <= h * h * 0.25f;
    }

    D2D1_ROUNDED_RECT Rounded(float extra = 0) const {
        float halfWidth = w * 0.5f + extra;
        float halfHeight = h * 0.5f + extra;
        return RoundedRect(RectF(x - halfWidth, y - halfHeight, x + halfWidth, y + halfHeight), halfHeight,
                           halfHeight);
    }
};

struct PaintState {
    Mode mode{};
    Button hot{}, pressed{}, focus{};
    bool fullscreen{}, loading{};
    std::wstring_view hint;
    bool tooltip{};
    bool operator==(PaintState const&) const = default;
};

constexpr wchar_t const* sans = L"Microsoft YaHei";

struct TextStyle {
    float size;
    float spacing{};
    UINT color = 0xffffff;
    wchar_t const* family = sans;
    bool bold{}, italic{}, shadow{};
};

struct ModeButton {
    Button button;
    Mode mode;
    std::wstring_view label;
    std::wstring_view tooltip;
};

constexpr ModeButton modes[] = {
    {Button::Shake, Mode::Shake, L"晃一晃", L"拖动盘子 (1)"},
    {Button::Scoop, Mode::Scoop, L"挖一勺", L"银勺挖取 (2)"},
    {Button::Orbit, Mode::Orbit, L"转视角", L"环绕与缩放 (3)"},
};

std::wstring_view TooltipText(Button button, bool fullscreen) {
    if (button == Button::Reset) {
        return L"重新上桌 (R)";
    }
    if (button == Button::Expand) {
        return fullscreen ? L"退出全屏 (F)" : L"全屏 (F)";
    }
    for (auto const& item : modes) {
        if (item.button == button) {
            return item.tooltip;
        }
    }
    return {};
}
} // namespace

struct Hud::Impl {
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> fonts;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> image;
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> ink;
    ComPtr<ID2D1StrokeStyle> stroke;
    PaintState state;
    std::array<Rect, int(Button::Count)> buttons{};
    Rect dock;
    float width{}, height{}, scale{};
    HudMetrics layout;
    float hintY{};
    bool layoutChanged = true;

    bool hidden{};
    double idleSeconds{}, elapsed{}, hoverTime{};
    double loadingOpacity = 1;

    Rect& ButtonRect(Button button) { return buttons[int(button)]; }

    Impl() {
        CheckResult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
        CheckResult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                        reinterpret_cast<IUnknown**>(fonts.GetAddressOf())));
        CheckResult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
        CheckResult(factory->CreateStrokeStyle(StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                                     D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
                                               nullptr, 0, &stroke));
    }

    void Resize(int pixelWidth, int pixelHeight, float dpi, ScreenConstants& screen) {
        scale = dpi;
        width = pixelWidth / dpi;
        height = pixelHeight / dpi;
        ink.Reset();
        target.Reset();
        image.Reset();
        CheckResult(wic->CreateBitmap(pixelWidth, pixelHeight, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                      &image));
        CheckResult(factory->CreateWicBitmapRenderTarget(
            image.Get(),
            RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                   PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96 * dpi,
                                   96 * dpi),
            &target));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        CheckResult(target->CreateSolidColorBrush(ColorF(0xffffff), &ink));

        screen.size = {float(pixelWidth), float(pixelHeight)};
        ApplyLayout(screen);
        layoutChanged = true;
    }

    void ApplyLayout(ScreenConstants& screen) {
        layout = MeasureHud(width, height);
        float diameter = layout.toolDiameter;
        float toolY = layout.toolTop + diameter * 0.5f;
        float toolX = width - layout.toolRight - diameter * 0.5f;
        ButtonRect(Button::Expand) = {toolX, toolY, diameter, diameter};
        ButtonRect(Button::Reset) = {toolX - diameter - layout.toolGap, toolY, diameter, diameter};

        constexpr float count = float(std::size(modes));
        float margin = layout.dockMargin;
        float gaps = (count - 1) * layout.buttonGap;
        float contentWidth = layout.iconSize + layout.labelGap + layout.LabelWidth();
        float buttonWidth =
            std::min(contentWidth + 2 * layout.buttonPadding, (width - 2 * margin - gaps - 6) / count);
        float buttonHeight = layout.buttonHeight;
        float bottom = height - layout.dockBottom;
        hintY = bottom - layout.hintHeight * 0.5f;
        float dockY = bottom - (layout.showHint ? layout.hintHeight + 12 : 0) - buttonHeight * 0.5f - margin;
        dock = {width * 0.5f, dockY, count * buttonWidth + gaps + 2 * margin, buttonHeight + 2 * margin};
        for (int i = 0; i < std::ssize(modes); ++i) {
            float offset = (i - (count - 1) * 0.5f) * (buttonWidth + layout.buttonGap);
            ButtonRect(modes[i].button) = {dock.x + offset, dockY, buttonWidth, buttonHeight};
        }

        screen.dock = {dock.x * scale, dockY * scale, dock.w * 0.5f * scale, dock.h * 0.5f * scale};
        screen.tools = {ButtonRect(Button::Reset).x * scale, toolX * scale, toolY * scale, diameter * 0.5f * scale};
    }

    ID2D1Brush* Color(UINT rgb, float opacity = 1) {
        ink->SetColor(ColorF(rgb, opacity));
        return ink.Get();
    }

    void Gradient(Rect rect, D2D1_COLOR_F start, D2D1_COLOR_F end, bool horizontal = false) {
        D2D1_GRADIENT_STOP stops[] = {{0, start}, {1, end}};
        ComPtr<ID2D1GradientStopCollection> colors;
        CheckResult(target->CreateGradientStopCollection(stops, 2, &colors));
        ComPtr<ID2D1LinearGradientBrush> brush;
        float x = horizontal ? rect.w * 0.5f : rect.h * 0.26f;
        float y = horizontal ? 0 : rect.h * 0.5f;
        CheckResult(target->CreateLinearGradientBrush(
            LinearGradientBrushProperties({rect.x - x, rect.y - y}, {rect.x + x, rect.y + y}), colors.Get(),
            &brush));
        target->FillRoundedRectangle(rect.Rounded(), brush.Get());
    }

    void Glass(Rect rect) {
        for (int i = 0; i < 6; ++i) {
            target->DrawRoundedRectangle(rect.Rounded(float(i)), Color(0x1a0903, 0.036f - i * 0.005f), 2);
        }
        Gradient(rect, ColorF(0x302118, 0.75f), ColorF(0x170f0b, 0.73f));
        target->DrawRoundedRectangle(rect.Rounded(-0.5f), Color(0xffebc3, 0.29f));
    }

    float Text(std::wstring_view text, float x, float y, TextStyle const& style) {
        ComPtr<IDWriteTextFormat> format;
        CheckResult(fonts->CreateTextFormat(style.family, nullptr,
                                            style.bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                            style.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                                            DWRITE_FONT_STRETCH_NORMAL, style.size, L"zh-CN", &format));
        ComPtr<IDWriteTextLayout> layout;
        CheckResult(fonts->CreateTextLayout(text.data(), UINT32(text.size()), format.Get(), 1024, 140, &layout));
        ComPtr<IDWriteTextLayout1> tracked;
        CheckResult(layout.As(&tracked));
        CheckResult(tracked->SetCharacterSpacing(0, style.spacing * style.size, 0, {0, UINT32(text.size())}));
        DWRITE_TEXT_METRICS metrics{};
        CheckResult(layout->GetMetrics(&metrics));
        float left = x - metrics.width * 0.5f;
        float top = y - metrics.height * 0.5f;
        if (style.shadow) {
            for (float dx : {-1.0f, 0.0f, 1.0f}) {
                for (float dy : {0.0f, 1.0f, 2.0f}) {
                    target->DrawTextLayout({left + dx, top + dy}, layout.Get(), Color(0x1a0b05, 0.14f));
                }
            }
        }
        target->DrawTextLayout({left, top}, layout.Get(), Color(style.color));
        return metrics.width;
    }

    void Line(float x0, float y0, float x1, float y1, float strokeWidth = 1.6f) {
        target->DrawLine({x0, y0}, {x1, y1}, ink.Get(), strokeWidth, stroke.Get());
    }

    void Curve(D2D1_POINT_2F start, D2D1_POINT_2F control1, D2D1_POINT_2F control2, D2D1_POINT_2F end,
               float strokeWidth = 1.6f) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        CheckResult(factory->CreatePathGeometry(&path));
        CheckResult(path->Open(&sink));
        sink->BeginFigure(start, D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddBezier({control1, control2, end});
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        CheckResult(sink->Close());
        target->DrawGeometry(path.Get(), ink.Get(), strokeWidth, stroke.Get());
    }

    void Star(float x, float y, float radius) {
        auto center = Point2F(x, y);
        for (int i = 0; i < 4; ++i) {
            target->SetTransform(Matrix3x2F::Rotation(i * 90.0f, center));
            Curve({x, y - radius}, {x, y - 0.28f * radius}, {x + 0.28f * radius, y}, {x + radius, y}, 1.0f);
        }
        target->SetTransform(Matrix3x2F::Identity());
        if (radius < 6) {
            target->FillEllipse(Ellipse(center, 1.4f, 1.4f), ink.Get());
        }
    }

    void Symbol(Button button, float x, float y, float size, UINT rgb) {
        float scaleFactor = size / 24;
        bool hot = button == state.hot;
        target->SetTransform(Matrix3x2F::Translation(-12, -12) * Matrix3x2F::Scale(scaleFactor, scaleFactor)
                             * Matrix3x2F::Rotation(button == Button::Reset && hot ? -40.0f : 0.0f)
                             * Matrix3x2F::Translation(x, y));
        Color(rgb);
        switch (button) {
        case Button::Reset:
            Line(3, 4, 3, 10);
            Line(3, 10, 9, 10);
            Curve({3.3f, 9.5f}, {6, -1}, {21, 1.8f}, {21, 12});
            Curve({21, 12}, {21, 21.7f}, {7.6f, 24.6f}, {3.8f, 15.5f});
            break;
        case Button::Expand:
            for (float horizontal : {-1.0f, 1.0f}) {
                for (float vertical : {-1.0f, 1.0f}) {
                    float inset = state.fullscreen ? 3.5f : 8.0f;
                    float cornerX = 12 + horizontal * inset;
                    float cornerY = 12 + vertical * inset;
                    Line(cornerX, cornerY, 12 + horizontal * (11.5f - inset), cornerY);
                    Line(cornerX, cornerY, cornerX, 12 + vertical * (11.5f - inset));
                }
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
                target->SetTransform(Matrix3x2F::Translation(-12, -12)
                                     * Matrix3x2F::Scale(-scaleFactor, -scaleFactor)
                                     * Matrix3x2F::Translation(x, y));
            }
            target->DrawEllipse(Ellipse({12, 12}, 2.3f, 2.3f), ink.Get(), 1.6f);
            break;
        default:
            break;
        }
        target->SetTransform(Matrix3x2F::Identity());
    }

    void PaintTitle() {
        float titleSize = layout.titleSize;
        float subtitleSize = layout.subtitleSize;
        float spacing = layout.titleSpacing;
        float headerWidth = titleSize * 6 * (1 + spacing);
        float x = layout.titleLeft + headerWidth * 0.5f;
        float y = layout.titleTop;
        Text(L"圣诞焦糖布丁", x, y + titleSize * 0.625f,
             {
                 .size = titleSize,
                 .spacing = spacing,
                 .color = 0xfff7e9,
                 .family = L"STSong",
                 .shadow = true,
             });
        y += titleSize * 1.25f + 6 + subtitleSize * 0.575f;
        x -= 1.5f;
        TextStyle subtitle{
            .size = subtitleSize,
            .spacing = 0.042f,
            .color = 0xf6d8a3,
            .family = L"Georgia",
            .italic = true,
            .shadow = true,
        };
        float subtitleWidth = Text(L"Crème Caramel", x, y, subtitle);
        float length = std::max(0.0f, (headerWidth - 3 - subtitleWidth) * 0.5f - 10);
        for (float sign : {-1.0f, 1.0f}) {
            float end = x + sign * (subtitleWidth * 0.5f + 10);
            Gradient({end + sign * length * 0.5f, y, length, 1}, ColorF(0xf0cc8e, sign < 0 ? 0.0f : 0.95f),
                     ColorF(0xf0cc8e, sign < 0 ? 0.95f : 0.0f), true);
            Color(0xfada9e);
            Star(end + sign * 4.5f, y, 4.5f);
        }
    }

    Rect PaintButtonFocus(Button button) {
        auto rect = ButtonRect(button);
        if (state.focus == button) {
            target->DrawRoundedRectangle(rect.Rounded(5), Color(0xfff3d2), 2);
        }
        if (state.pressed == button) {
            rect.w *= 0.94f;
            rect.h *= 0.94f;
        }
        return rect;
    }

    void PaintTools() {
        for (Button button : {Button::Reset, Button::Expand}) {
            auto rect = PaintButtonFocus(button);
            if (state.hot == button) {
                target->FillRoundedRectangle(rect.Rounded(), Color(0x80552d));
            }
            Glass(rect);
            Symbol(button, rect.x, rect.y, rect.h * 0.477f, state.hot == button ? 0xffffff : 0xfff4da);
        }
    }

    void PaintDock() {
        Glass(dock);
        for (auto const& item : modes) {
            auto button = item.button;
            auto rect = PaintButtonFocus(button);
            bool active = state.mode == item.mode;
            if (active) {
                Gradient(rect, ColorF(0xfff4da), ColorF(0xefcd97));
            } else if (state.hot == button) {
                target->FillRoundedRectangle(rect.Rounded(), Color(0xfff1d6, 0.11f));
            }
            UINT rgb = active ? 0x3c230e : 0xfff7e9;
            float pressScale = button == state.pressed ? 0.94f : 1.0f;
            float iconX = rect.x - (layout.LabelWidth() + layout.labelGap) * 0.5f * pressScale;
            float labelX = rect.x + (layout.iconSize + layout.labelGap) * 0.5f * pressScale;
            Symbol(button, iconX, rect.y, layout.iconSize * pressScale, rgb);
            Text(item.label, labelX, rect.y,
                 {.size = layout.labelSize * pressScale, .spacing = 0.07f, .color = rgb, .bold = active});
        }
    }

    void PaintHint() {
        if (!layout.showHint) {
            return;
        }
        Text(state.hint, width * 0.5f, hintY,
             {
                 .size = layout.hintSize,
                 .spacing = layout.hintSpacing,
                 .color = 0xfff9e9,
                 .shadow = true,
             });
    }

    void PaintTooltip() {
        auto rect = ButtonRect(state.hot);
        bool tool = state.hot == Button::Reset || state.hot == Button::Expand;
        float y = rect.y + (tool ? 1.0f : -1.0f) * (rect.h * 0.5f + 24);
        Rect tip{std::clamp(rect.x, 64.0f, width - 64), y, 118, 28};
        target->FillRoundedRectangle(tip.Rounded(), Color(0x190f09, 0.92f));
        Text(TooltipText(state.hot, state.fullscreen), tip.x, y, {.size = 12, .color = 0xfff4da});
    }

    void Paint(xx::DX12Texture& texture) {
        target->BeginDraw();
        target->Clear(ColorF(0, 0.0f));
        if (state.loading) {
            Color(0xffe1ae);
            Star(width * 0.5f, height * 0.5f - 18, 20);
            Text(L"正在摆盘…", width * 0.5f, height * 0.5f + 29, {.size = 14, .spacing = 0.18f, .color = 0xffe1ae});
        } else {
            PaintTitle();
            PaintTools();
            PaintDock();
            PaintHint();
            if (state.tooltip) {
                PaintTooltip();
            }
        }
        CheckResult(target->EndDraw());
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

void Hud::Resize(int pixelWidth, int pixelHeight, float dpi) {
    impl->Resize(pixelWidth, pixelHeight, dpi, screen);
    texture.Init(pixelWidth, pixelHeight, DXGI_FORMAT_R8G8B8A8_UNORM);
}

Button Hud::Hit(float x, float y) const {
    if (Hidden()) {
        return Button::None;
    }
    for (int i = 1; i < int(Button::Count); ++i) {
        if (impl->buttons[i].Contains(x / impl->scale, y / impl->scale)) {
            return Button(i);
        }
    }
    return Button::None;
}

void Hud::CycleFocus(bool backwards) {
    constexpr int last = int(Button::Count) - 1;
    int index = int(focus);
    if (backwards) {
        focus = Button(index <= 1 ? last : index - 1);
    } else {
        focus = Button(index == last ? 1 : index + 1);
    }
}

bool Hud::Hidden() const {
    return impl->hidden;
}

void Hud::Reveal() {
    impl->idleSeconds = 0;
    impl->hidden = false;
}

void Hud::Update(Simulation const& sim, HudFrame frame) {
    auto& hud = *impl;
    // Keep fades and tooltips from skipping ahead after a long frame.
    constexpr double maxAnimationStep = 0.051;
    constexpr double fadeDuration = 0.35;
    double dt = std::clamp(frame.dt, 0.0, maxAnimationStep);
    hud.elapsed += dt;
    hud.idleSeconds += dt;
    if (!frame.fullscreen) {
        Reveal();
    } else if (hud.idleSeconds >= 3.2 && pressed == Button::None && !sim.IsDragging() && !sim.IsBusy()) {
        hud.hidden = true;
    }
    screen.opacity = std::clamp(screen.opacity + float((hud.hidden ? -dt : dt) / fadeDuration), 0.0f, 1.0f);
    if (frame.ready) {
        hud.loadingOpacity = std::max(0.0, hud.loadingOpacity - dt / fadeDuration);
    }
    screen.loadingOpacity = float(hud.loadingOpacity);
    screen.loadingPulse = float(0.75 - 0.25 * cos(tau * hud.elapsed / 1.5));
    if (hot != Button::None && hot == hud.state.hot && pressed == Button::None && !sim.IsDragging()) {
        hud.hoverTime += dt;
    } else {
        hud.hoverTime = 0;
    }
    PaintState state{
        .mode = sim.mode,
        .hot = hot,
        .pressed = pressed,
        .focus = focus,
        .fullscreen = frame.fullscreen,
        .loading = !frame.ready,
        .hint = HintText(sim),
        .tooltip = hud.hoverTime > 0.6 && hud.hoverTime < 5,
    };
    if (hud.layoutChanged || state != hud.state) {
        hud.state = state;
        hud.layoutChanged = false;
        hud.Paint(texture);
    }
}
} // namespace cake
