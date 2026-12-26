#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl.h>
#include <WebView2.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shlwapi.lib")

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kClassName[] = L"MediaSaverWindow";
constexpr wchar_t kWebViewHostClassName[] = L"MediaSaverWebViewHost";
constexpr wchar_t kWindowTitle[] = L"MediaSaver";
constexpr int kTitleBarHeight = 56;
constexpr int kToolbarHeight = 58;
constexpr int kWindowButtonWidth = 44;
constexpr int kWindowButtonHeight = 34;
constexpr int kWindowButtonTop = 11;
constexpr int kWindowButtonRightInset = 12;
constexpr int kToolbarButtonWidth = 40;
constexpr int kToolbarButtonGap = 6;
constexpr int kToolbarButtonTop = kTitleBarHeight + 9;
constexpr int kAddressLeft = 16 + 3 * (kToolbarButtonWidth + kToolbarButtonGap) + 14;
constexpr int kAddressTop = kToolbarButtonTop + 3;
constexpr int kAddressHeight = kToolbarButtonWidth - 6;
constexpr int kResizeBorder = 8;

constexpr D2D1_COLOR_F kCanvas = {0.055f, 0.063f, 0.078f, 1.0f};
constexpr D2D1_COLOR_F kTitleBar = {0.075f, 0.086f, 0.106f, 0.96f};
constexpr D2D1_COLOR_F kText = {0.91f, 0.93f, 0.96f, 1.0f};
constexpr D2D1_COLOR_F kMutedText = {0.56f, 0.60f, 0.67f, 1.0f};
constexpr D2D1_COLOR_F kAccent = {0.28f, 0.62f, 0.98f, 1.0f};

template <typename T>
void SafeRelease(ComPtr<T>& value) {
    value.Reset();
}

class MediaSaverWindow final {
public:
    explicit MediaSaverWindow(HINSTANCE instance, std::wstring screenshotPath)
        : instance_(instance), screenshotPath_(std::move(screenshotPath)) {}
    ~MediaSaverWindow() { Dispose(); }

    bool Create(int showCommand) {
        if (!screenshotPath_.empty()) ReportScreenshotStatus(L"argument received");
        WNDCLASSEXW wc{sizeof(wc)};
        wc.hInstance = instance_;
        wc.lpfnWndProc = WindowProc;
        wc.lpszClassName = kClassName;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.style = CS_HREDRAW | CS_VREDRAW;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }
        WNDCLASSEXW hostClass{sizeof(hostClass)};
        hostClass.hInstance = instance_;
        hostClass.lpfnWndProc = WebViewHostProc;
        hostClass.lpszClassName = kWebViewHostClassName;
        hostClass.hbrBackground = nullptr;
        if (!RegisterClassExW(&hostClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }

        hwnd_ = CreateWindowExW(
            0, kClassName, kWindowTitle,
            WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
            CW_USEDEFAULT, CW_USEDEFAULT, 1180, 760, nullptr, nullptr, instance_, this);
        if (!hwnd_) {
            return false;
        }

        EnableNonClientDpiScaling(hwnd_);
        mouseTracking_.hwndTrack = hwnd_;
        PlaceInitialWindow();
        ConfigureDwm();
        if (!CreateDrawingResources()) {
            return false;
        }
        if (!CreateWebViewHost()) {
            return false;
        }
        if (!CreateAddressBar()) {
            return false;
        }

        ShowWindow(hwnd_, showCommand);
        UpdateWindow(hwnd_);
        InitializeWebView2();
        return true;
    }

    int Run() {
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        return static_cast<int>(message.wParam);
    }

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        MediaSaverWindow* self = reinterpret_cast<MediaSaverWindow*>(
            GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            self = static_cast<MediaSaverWindow*>(create->lpCreateParams);
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        return self ? self->HandleMessage(message, wParam, lParam)
                    : DefWindowProcW(hwnd, message, wParam, lParam);
    }

    static LRESULT CALLBACK AddressBarProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<MediaSaverWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self && message == WM_KEYDOWN && wParam == VK_RETURN) {
            self->NavigateFromAddressBar();
            return 0;
        }
        return self && self->addressBarProc_
                   ? CallWindowProcW(self->addressBarProc_, hwnd, message, wParam, lParam)
                   : DefWindowProcW(hwnd, message, wParam, lParam);
    }

    static LRESULT CALLBACK WebViewHostProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_ERASEBKGND) return 1;
        if (message == WM_PAINT) {
            PAINTSTRUCT paint{};
            BeginPaint(hwnd, &paint);
            EndPaint(hwnd, &paint);
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    float DpiScale() const {
        return static_cast<float>(GetDpiForWindow(hwnd_)) / 96.0f;
    }

    int ToPixels(int dips) const {
        return static_cast<int>(std::lround(static_cast<float>(dips) * DpiScale()));
    }

    POINT ToDips(POINT pixels) const {
        const float scale = DpiScale();
        return {static_cast<LONG>(std::lround(pixels.x / scale)),
                static_cast<LONG>(std::lround(pixels.y / scale))};
    }

    void PlaceInitialWindow() {
        POINT cursor{};
        GetCursorPos(&cursor);
        HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
        MONITORINFO monitorInfo{sizeof(monitorInfo)};
        if (!GetMonitorInfoW(monitor, &monitorInfo)) return;

        const RECT work = monitorInfo.rcWork;
        const int workWidth = work.right - work.left;
        const int workHeight = work.bottom - work.top;
        const int width = std::min(1180, std::max(720, workWidth - 80));
        const int height = std::min(760, std::max(480, workHeight - 80));
        const int x = work.left + (workWidth - width) / 2;
        const int y = work.top + (workHeight - height) / 2;
        SetWindowPos(hwnd_, nullptr, x, y, width, height,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }

    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
        case WM_NCCALCSIZE:
            if (wParam) return 0;
            break;
        case WM_GETMINMAXINFO: {
            auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
            limits->ptMinTrackSize = {ToPixels(720), ToPixels(480)};
            return 0;
        }
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED && d2dFactory_) LayoutChildren();
            return 0;
        case WM_PAINT:
            Paint();
            return 0;
        case WM_PRINTCLIENT:
            RenderClient(reinterpret_cast<HDC>(wParam));
            return 1;
        case WM_ERASEBKGND:
            return 1;
        case WM_CTLCOLOREDIT:
            if (reinterpret_cast<HWND>(lParam) == addressBar_) {
                const HDC dc = reinterpret_cast<HDC>(wParam);
                SetTextColor(dc, RGB(225, 232, 242));
                SetBkColor(dc, RGB(25, 32, 43));
                return reinterpret_cast<LRESULT>(addressBrush_);
            }
            break;
        case WM_NCHITTEST:
            return HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        case WM_MOUSEMOVE:
            {
                const POINT point = ToDips(POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
                const auto button = ButtonAt(point);
                const auto toolbarButton = ToolbarButtonAt(point);
                if (button == hoveredButton_ && toolbarButton == hoveredToolbarButton_) return 0;
                hoveredButton_ = button;
                hoveredToolbarButton_ = toolbarButton;
            }
            TrackMouseEvent(&mouseTracking_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_MOUSELEAVE:
            hoveredButton_ = Button::None;
            hoveredToolbarButton_ = ToolbarButton::None;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN: {
            const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (addressBar_ && PtInRect(&addressBounds_, point)) SetFocus(addressBar_);
            break;
        }
        case WM_LBUTTONUP:
            ActivateButton(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;
        case WM_COMMAND:
            break;
        case WM_DPICHANGED: {
            if (addressBar_) UpdateAddressFont();
            const auto* suggested = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_MOVE:
            if (webViewController_) webViewController_->NotifyParentWindowPositionChanged();
            return 0;
        case WM_DESTROY:
            Dispose();
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd_, message, wParam, lParam);
    }

    enum class Button { None, Minimize, Maximize, Close };
    static constexpr int kBackButtonId = 1001;
    static constexpr int kForwardButtonId = 1002;
    static constexpr int kRefreshButtonId = 1003;
    static constexpr int kAddressEditId = 1004;

    enum class ToolbarButton { None, Back, Forward, Refresh };

    ToolbarButton ToolbarButtonAt(POINT point) const {
        const RECT back{16, kToolbarButtonTop, 16 + kToolbarButtonWidth,
                        kToolbarButtonTop + kToolbarButtonWidth};
        const RECT forward{16 + kToolbarButtonWidth + kToolbarButtonGap, kToolbarButtonTop,
                           16 + 2 * kToolbarButtonWidth + kToolbarButtonGap,
                           kToolbarButtonTop + kToolbarButtonWidth};
        const RECT refresh{16 + 2 * (kToolbarButtonWidth + kToolbarButtonGap), kToolbarButtonTop,
                           16 + 3 * kToolbarButtonWidth + 2 * kToolbarButtonGap,
                           kToolbarButtonTop + kToolbarButtonWidth};
        if (PtInRect(&back, point)) return ToolbarButton::Back;
        if (PtInRect(&forward, point)) return ToolbarButton::Forward;
        if (PtInRect(&refresh, point)) return ToolbarButton::Refresh;
        return ToolbarButton::None;
    }

    Button ButtonAt(POINT point) const {
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int right = static_cast<int>(std::lround(client.right / DpiScale())) - kWindowButtonRightInset;
        const RECT close{right - kWindowButtonWidth, kWindowButtonTop, right,
                         kWindowButtonTop + kWindowButtonHeight};
        const RECT maximize{right - 2 * kWindowButtonWidth, kWindowButtonTop,
                            right - kWindowButtonWidth, kWindowButtonTop + kWindowButtonHeight};
        const RECT minimize{right - 3 * kWindowButtonWidth, kWindowButtonTop,
                            right - 2 * kWindowButtonWidth, kWindowButtonTop + kWindowButtonHeight};
        if (PtInRect(&close, point)) return Button::Close;
        if (PtInRect(&maximize, point)) return Button::Maximize;
        if (PtInRect(&minimize, point)) return Button::Minimize;
        return Button::None;
    }

    LRESULT HitTest(int screenX, int screenY) {
        POINT point{screenX, screenY};
        ScreenToClient(hwnd_, &point);
        const POINT pointDip = ToDips(point);
        const Button button = ButtonAt(pointDip);
        // Keep custom buttons in the client area so WM_LBUTTONUP reaches our
        // handler instead of being consumed as a system non-client command.
        if (button != Button::None) return HTCLIENT;

        RECT client{};
        GetClientRect(hwnd_, &client);
        const int border = IsZoomed(hwnd_) ? 0 : ToPixels(kResizeBorder);
        const bool left = point.x < border;
        const bool right = point.x >= client.right - border;
        const bool top = point.y < border;
        const bool bottom = point.y >= client.bottom - border;
        if (top && left) return HTTOPLEFT;
        if (top && right) return HTTOPRIGHT;
        if (bottom && left) return HTBOTTOMLEFT;
        if (bottom && right) return HTBOTTOMRIGHT;
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
        if (top) return HTTOP;
        if (bottom) return HTBOTTOM;
        const int layoutWidth = static_cast<int>(client.right / DpiScale());
        if (pointDip.y < kTitleBarHeight && pointDip.x >= 0 &&
            pointDip.x < layoutWidth - kWindowButtonRightInset - 3 * kWindowButtonWidth) {
            return HTCAPTION;
        }
        return HTCLIENT;
    }

    void ActivateButton(int x, int y) {
        POINT point = ToDips(POINT{x, y});
        const Button button = ButtonAt(point);
        if (point.y >= kTitleBarHeight && point.y < kTitleBarHeight + kToolbarHeight) {
            switch (ToolbarButtonAt(point)) {
            case ToolbarButton::Back:
                if (webView_) webView_->GoBack();
                break;
            case ToolbarButton::Forward:
                if (webView_) webView_->GoForward();
                break;
            case ToolbarButton::Refresh:
                if (webView_) webView_->Reload();
                break;
            default:
                break;
            }
            return;
        }
        switch (button) {
        case Button::Close:
            DestroyWindow(hwnd_);
            break;
        case Button::Minimize:
            ShowWindow(hwnd_, SW_MINIMIZE);
            break;
        case Button::Maximize:
            ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE);
            break;
        default:
            break;
        }
    }

    void ConfigureDwm() {
        // Keep GDI child controls on the opaque client surface, outside the DWM frame.
        const MARGINS margins{1, 1, 1, 1};
        DwmExtendFrameIntoClientArea(hwnd_, &margins);
        const BOOL darkMode = TRUE;
        DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));
        const DWORD corner = DWMWCP_ROUND;
        DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
    }

    bool CreateDrawingResources() {
        HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                       d2dFactory_.GetAddressOf());
        if (FAILED(hr)) return false;
        hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                 reinterpret_cast<IUnknown**>(dwriteFactory_.GetAddressOf()));
        if (FAILED(hr)) return false;
        hr = dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                              DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                              16.0f, L"zh-CN", &titleFormat_);
        if (FAILED(hr)) return false;
        return CreateChromeTarget();
    }

    bool CreateChromeTarget() {
        const auto properties = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        return SUCCEEDED(d2dFactory_->CreateDCRenderTarget(&properties, &renderTarget_));
    }

    // Read the painted toolbar, including the native EDIT, so a missing URL is
    // visible in screenshots too. Never typeset a second copy of the address.
    bool CaptureChrome(IWICImagingFactory* factory, ID2D1RenderTarget* target,
                       int width, int height, ID2D1Bitmap** result) {
        HDC window = GetDC(hwnd_);
        if (!window) return false;
        HDC memory = CreateCompatibleDC(window);
        HBITMAP bitmap = CreateCompatibleBitmap(window, width, height);
        HGDIOBJ previous = memory && bitmap ? SelectObject(memory, bitmap) : nullptr;
        const bool copied = previous && BitBlt(memory, 0, 0, width, height, window, 0, 0, SRCCOPY);
        if (previous) SelectObject(memory, previous);
        if (memory) DeleteDC(memory);
        ReleaseDC(hwnd_, window);

        ComPtr<IWICBitmap> chrome;
        const bool captured = copied && SUCCEEDED(factory->CreateBitmapFromHBITMAP(
            bitmap, nullptr, WICBitmapIgnoreAlpha, &chrome));
        if (bitmap) DeleteObject(bitmap);
        return captured && SUCCEEDED(target->CreateBitmapFromWicBitmap(chrome.Get(), nullptr, result));
    }

    bool SaveComposedScreenshot(IStream* previewStream) {
        if (!previewStream || screenshotPath_.empty() || !d2dFactory_) {
            ReportScreenshotStatus(L"compose precondition failed");
            return false;
        }

        LARGE_INTEGER origin{};
        if (FAILED(previewStream->Seek(origin, STREAM_SEEK_SET, nullptr))) {
            ReportScreenshotStatus(L"preview stream seek failed");
            return false;
        }

        ComPtr<IWICImagingFactory> wicFactory;
        HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(&wicFactory));
        if (FAILED(hr)) {
            ReportScreenshotStatus(L"WIC factory failed");
            return false;
        }

        ComPtr<IWICBitmapDecoder> decoder;
        hr = wicFactory->CreateDecoderFromStream(previewStream, nullptr,
                                                  WICDecodeMetadataCacheOnLoad, &decoder);
        if (FAILED(hr)) {
            ReportScreenshotStatus(L"WIC decoder failed");
            return false;
        }
        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(decoder->GetFrame(0, &frame))) {
            ReportScreenshotStatus(L"WIC frame failed");
            return false;
        }

        ComPtr<IWICFormatConverter> converter;
        if (FAILED(wicFactory->CreateFormatConverter(&converter))) {
            ReportScreenshotStatus(L"WIC converter creation failed");
            return false;
        }
        if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                         WICBitmapDitherTypeNone, nullptr, 0.0,
                                         WICBitmapPaletteTypeMedianCut))) {
            ReportScreenshotStatus(L"WIC converter initialization failed");
            return false;
        }

        RECT client{};
        GetClientRect(hwnd_, &client);
        const UINT width = static_cast<UINT>(std::max(1L, client.right - client.left));
        const UINT height = static_cast<UINT>(std::max(1L, client.bottom - client.top));
        ComPtr<IWICBitmap> canvasBitmap;
        if (FAILED(wicFactory->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA,
                                            WICBitmapCacheOnLoad, &canvasBitmap))) {
            ReportScreenshotStatus(L"WIC canvas failed");
            return false;
        }

        const auto targetProperties = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ComPtr<ID2D1RenderTarget> target;
        if (FAILED(d2dFactory_->CreateWicBitmapRenderTarget(canvasBitmap.Get(), targetProperties,
                                                             &target))) {
            ReportScreenshotStatus(L"D2D WIC target failed");
            return false;
        }
        const float dpi = static_cast<float>(GetDpiForWindow(hwnd_));
        target->SetDpi(dpi, dpi);

        ComPtr<ID2D1Bitmap> webBitmap;
        if (FAILED(target->CreateBitmapFromWicBitmap(converter.Get(), nullptr, &webBitmap))) {
            ReportScreenshotStatus(L"D2D web bitmap failed");
            return false;
        }
        ComPtr<ID2D1Bitmap> chrome;
        const int chromeHeight = ToPixels(kTitleBarHeight + kToolbarHeight);
        if (!CaptureChrome(wicFactory.Get(), target.Get(), client.right, chromeHeight, &chrome)) {
            ReportScreenshotStatus(L"toolbar capture failed");
            return false;
        }

        target->BeginDraw();
        target->Clear(kCanvas);
        const float widthDip = static_cast<float>(width) / DpiScale();
        const float heightDip = static_cast<float>(height) / DpiScale();
        const float contentInset = static_cast<float>(kResizeBorder);
        target->DrawBitmap(webBitmap.Get(), D2D1::RectF(
            contentInset,
            static_cast<float>(kTitleBarHeight + kToolbarHeight) + contentInset,
            widthDip - contentInset,
            heightDip - contentInset));
        target->DrawBitmap(chrome.Get(), D2D1::RectF(0, 0, widthDip, chromeHeight / DpiScale()));
        const HRESULT drawResult = target->EndDraw();
        if (FAILED(drawResult)) {
            ReportScreenshotStatus(L"D2D composition failed");
            return false;
        }

        ComPtr<IWICBitmapEncoder> encoder;
        if (FAILED(wicFactory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) {
            ReportScreenshotStatus(L"PNG encoder failed");
            return false;
        }
        ComPtr<IStream> outputStream;
        if (FAILED(SHCreateStreamOnFileEx(screenshotPath_.c_str(),
                                          STGM_READWRITE | STGM_SHARE_DENY_NONE | STGM_CREATE,
                                          FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &outputStream))) {
            ReportScreenshotStatus(L"PNG output file failed");
            return false;
        }
        if (FAILED(encoder->Initialize(outputStream.Get(), WICBitmapEncoderNoCache))) {
            ReportScreenshotStatus(L"PNG encoder initialization failed");
            return false;
        }
        ComPtr<IWICBitmapFrameEncode> outputFrame;
        ComPtr<IPropertyBag2> options;
        if (FAILED(encoder->CreateNewFrame(&outputFrame, &options))) {
            ReportScreenshotStatus(L"PNG frame creation failed");
            return false;
        }
        if (FAILED(outputFrame->Initialize(options.Get()))) {
            ReportScreenshotStatus(L"PNG frame initialization failed");
            return false;
        }
        if (FAILED(outputFrame->SetSize(width, height))) {
            ReportScreenshotStatus(L"PNG frame size failed");
            return false;
        }
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppPBGRA;
        if (FAILED(outputFrame->SetPixelFormat(&format))) {
            ReportScreenshotStatus(L"PNG pixel format failed");
            return false;
        }
        if (FAILED(outputFrame->WriteSource(canvasBitmap.Get(), nullptr))) {
            ReportScreenshotStatus(L"PNG source write failed");
            return false;
        }
        if (FAILED(outputFrame->Commit())) {
            ReportScreenshotStatus(L"PNG frame commit failed");
            return false;
        }
        if (FAILED(encoder->Commit())) {
            ReportScreenshotStatus(L"PNG encoder commit failed");
            return false;
        }
        ReportScreenshotStatus(L"screenshot saved");
        return true;
    }

    void ReportScreenshotStatus(const wchar_t* status) const {
        if (!status) return;
        OutputDebugStringW(L"MediaSaver screenshot: ");
        OutputDebugStringW(status);
        OutputDebugStringW(L"\n");
    }

    void RequestScreenshot() {
        if (screenshotPath_.empty() || screenshotRequested_ || !webView_) return;
        screenshotRequested_ = true;
        ComPtr<IStream> stream;
        if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) {
            ReportScreenshotStatus(L"stream allocation failed");
            PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            return;
        }
        const HRESULT result = webView_->CapturePreview(
            COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream.Get(),
            Callback<ICoreWebView2CapturePreviewCompletedHandler>(
                [this, stream](HRESULT captureResult) -> HRESULT {
                    if (FAILED(captureResult)) ReportScreenshotStatus(L"CapturePreview failed");
                    const bool saved = SUCCEEDED(captureResult) && SaveComposedScreenshot(stream.Get());
                    OutputDebugStringW(saved ? L"MediaSaver screenshot saved\n"
                                             : L"MediaSaver screenshot failed\n");
                    PostMessageW(hwnd_, WM_CLOSE, 0, 0);
                    return S_OK;
                }).Get());
        if (FAILED(result)) {
            ReportScreenshotStatus(L"CapturePreview request failed");
            screenshotRequested_ = false;
            PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        }
    }

    void DrawChrome(ID2D1RenderTarget* target, float right) {
        ComPtr<ID2D1SolidColorBrush> brush;
        if (FAILED(target->CreateSolidColorBrush(kTitleBar, &brush))) return;
        target->FillRectangle(D2D1::RectF(0, 0, right,
                                          static_cast<float>(kTitleBarHeight + kToolbarHeight)), brush.Get());

        brush->SetColor(kAccent);
        target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(24, 20, 43, 39), 5, 5), brush.Get());

        brush->SetColor(kText);
        target->DrawTextW(L"MediaSaver", 10, titleFormat_.Get(),
                          D2D1::RectF(58, 18, 205, 44), brush.Get());
        brush->SetColor(D2D1::ColorF(0.45f, 0.50f, 0.58f, 1.0f));
        target->DrawTextW(L"精简浏览器", 5, titleFormat_.Get(),
                          D2D1::RectF(218, 19, 330, 43), brush.Get());

        const float buttonRight = right - kWindowButtonRightInset;
        const auto drawWindowButton = [&](Button button, float x) {
            const bool hovered = hoveredButton_ == button;
            brush->SetColor(hovered ? D2D1::ColorF(0.15f, 0.18f, 0.23f, 1.0f)
                                    : D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
            target->FillRoundedRectangle(D2D1::RoundedRect(
                D2D1::RectF(x, static_cast<float>(kWindowButtonTop),
                             x + kWindowButtonWidth,
                             static_cast<float>(kWindowButtonTop + kWindowButtonHeight)), 7, 7), brush.Get());
            brush->SetColor(button == Button::Close && hovered
                                ? D2D1::ColorF(0.95f, 0.28f, 0.30f, 1.0f)
                                : D2D1::ColorF(0.74f, 0.79f, 0.87f, 1.0f));
            const float centerX = x + kWindowButtonWidth * 0.5f;
            const float centerY = kWindowButtonTop + kWindowButtonHeight * 0.5f;
            if (button == Button::Minimize) {
                target->DrawLine(D2D1::Point2F(centerX - 7, centerY + 5),
                                 D2D1::Point2F(centerX + 7, centerY + 5), brush.Get(), 1.7f);
            } else if (button == Button::Maximize) {
                target->DrawRectangle(D2D1::RectF(centerX - 6, centerY - 6,
                                                  centerX + 6, centerY + 6), brush.Get(), 1.5f);
            } else {
                target->DrawLine(D2D1::Point2F(centerX - 6, centerY - 6),
                                 D2D1::Point2F(centerX + 6, centerY + 6), brush.Get(), 1.7f);
                target->DrawLine(D2D1::Point2F(centerX + 6, centerY - 6),
                                 D2D1::Point2F(centerX - 6, centerY + 6), brush.Get(), 1.7f);
            }
        };
        drawWindowButton(Button::Minimize, buttonRight - 3 * kWindowButtonWidth);
        drawWindowButton(Button::Maximize, buttonRight - 2 * kWindowButtonWidth);
        drawWindowButton(Button::Close, buttonRight - kWindowButtonWidth);

        const auto drawToolbarButton = [&](ToolbarButton button, float x) {
            const bool hovered = hoveredToolbarButton_ == button;
            brush->SetColor(hovered ? D2D1::ColorF(0.18f, 0.22f, 0.29f, 1.0f)
                                    : D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
            target->FillRoundedRectangle(D2D1::RoundedRect(
                D2D1::RectF(x, static_cast<float>(kToolbarButtonTop),
                             x + kToolbarButtonWidth,
                             static_cast<float>(kToolbarButtonTop + kToolbarButtonWidth)), 7, 7), brush.Get());
            brush->SetColor(kMutedText);
            const float cx = x + kToolbarButtonWidth * 0.5f;
            const float cy = kToolbarButtonTop + kToolbarButtonWidth * 0.5f;
            if (button == ToolbarButton::Back) {
                target->DrawLine(D2D1::Point2F(cx + 7, cy), D2D1::Point2F(cx - 7, cy), brush.Get(), 1.8f);
                target->DrawLine(D2D1::Point2F(cx - 7, cy), D2D1::Point2F(cx - 1, cy - 6), brush.Get(), 1.8f);
                target->DrawLine(D2D1::Point2F(cx - 7, cy), D2D1::Point2F(cx - 1, cy + 6), brush.Get(), 1.8f);
            } else if (button == ToolbarButton::Forward) {
                target->DrawLine(D2D1::Point2F(cx - 7, cy), D2D1::Point2F(cx + 7, cy), brush.Get(), 1.8f);
                target->DrawLine(D2D1::Point2F(cx + 7, cy), D2D1::Point2F(cx + 1, cy - 6), brush.Get(), 1.8f);
                target->DrawLine(D2D1::Point2F(cx + 7, cy), D2D1::Point2F(cx + 1, cy + 6), brush.Get(), 1.8f);
            } else {
                target->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 7, 7), brush.Get(), 1.8f);
                target->DrawLine(D2D1::Point2F(cx + 4, cy - 6), D2D1::Point2F(cx + 8, cy - 5), brush.Get(), 1.8f);
            }
        };
        drawToolbarButton(ToolbarButton::Back, 16);
        drawToolbarButton(ToolbarButton::Forward, 16 + kToolbarButtonWidth + kToolbarButtonGap);
        drawToolbarButton(ToolbarButton::Refresh, 16 + 2 * (kToolbarButtonWidth + kToolbarButtonGap));

        const float scale = DpiScale();
        brush->SetColor(D2D1::ColorF(0.098f, 0.125f, 0.169f, 1.0f));
        target->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(addressBounds_.left / scale, addressBounds_.top / scale,
                        addressBounds_.right / scale, addressBounds_.bottom / scale), 5, 5), brush.Get());
    }

    bool CreateAddressBar() {
        addressBar_ = CreateWindowExW(
            0, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | ES_AUTOHSCROLL | ES_LEFT | ES_NOHIDESEL,
            0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kAddressEditId)),
            instance_, nullptr);
        if (!addressBar_) return false;
        SetWindowLongPtrW(addressBar_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        addressBarProc_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            addressBar_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(AddressBarProc)));
        addressBrush_ = CreateSolidBrush(RGB(25, 32, 43));
        if (!addressBrush_ || !UpdateAddressFont()) return false;
        SetWindowTextW(addressBar_, L"https://www.bing.com/");
        ResizeAddressBar();
        return true;
    }

    bool UpdateAddressFont() {
        HFONT font = CreateFontW(-ToPixels(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        if (!font) return false;
        SendMessageW(addressBar_, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        if (addressFont_) DeleteObject(addressFont_);
        addressFont_ = font;
        HDC dc = GetDC(addressBar_);
        if (!dc) return false;
        HGDIOBJ old = SelectObject(dc, font);
        TEXTMETRICW metrics{};
        const bool measured = GetTextMetricsW(dc, &metrics) != FALSE;
        SelectObject(dc, old);
        ReleaseDC(addressBar_, dc);
        if (measured) addressLineHeight_ = metrics.tmHeight;
        return measured;
    }

    void LayoutChildren() {
        ResizeAddressBar();
        ResizeWebViewHost();
        UpdateWebViewBounds();
        InvalidateRect(hwnd_, nullptr, FALSE);
        UpdateWindow(hwnd_);
    }

    void Paint() {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd_, &paint);
        RenderClient(dc);
        EndPaint(hwnd_, &paint);
    }

    void RenderClient(HDC dc) {
        if (!dc || !d2dFactory_) return;
        RECT client{};
        GetClientRect(hwnd_, &client);
        if (IsRectEmpty(&client)) return;
        const int chromeHeight = ToPixels(kTitleBarHeight + kToolbarHeight);
        const RECT below{0, chromeHeight, client.right, client.bottom};
        SetDCBrushColor(dc, RGB(14, 16, 20));
        FillRect(dc, &below, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));

        // Bind just the chrome to the paint DC. Its WS_CLIPCHILDREN clip keeps
        // the native EDIT intact even when the parent presents after the child.
        const RECT chrome{0, 0, client.right, chromeHeight};
        if (!renderTarget_ && !CreateChromeTarget()) return;
        HRESULT hr = renderTarget_->BindDC(dc, &chrome);
        if (SUCCEEDED(hr)) {
            const float dpi = static_cast<float>(GetDpiForWindow(hwnd_));
            renderTarget_->SetDpi(dpi, dpi);
            renderTarget_->BeginDraw();
            renderTarget_->Clear(kCanvas);
            DrawChrome(renderTarget_.Get(), client.right / DpiScale());
            hr = renderTarget_->EndDraw();
        }
        if (hr == D2DERR_RECREATE_TARGET) {
            renderTarget_.Reset();
            InvalidateRect(hwnd_, &chrome, FALSE);
        }
    }

    void InitializeWebView2() {
        const HRESULT initResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        comInitialized_ = SUCCEEDED(initResult);
        if (!comInitialized_) return;

        const HRESULT createResult = CreateCoreWebView2EnvironmentWithOptions(
            nullptr, nullptr, nullptr,
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [this](HRESULT result, ICoreWebView2Environment* environment) -> HRESULT {
                    if (FAILED(result) || !environment) {
                        SetWebViewStatus(L"WebView2 环境初始化失败，请检查 Edge WebView2 Runtime");
                        return result;
                    }
                    webViewEnvironment_ = environment;
                    return environment->CreateCoreWebView2Controller(
                        webViewHost_, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                            [this](HRESULT controllerResult, ICoreWebView2Controller* controller) -> HRESULT {
                                if (FAILED(controllerResult) || !controller) {
                                    SetWebViewStatus(L"WebView2 控件创建失败");
                                    return controllerResult;
                                }
                                webViewController_ = controller;
                                HRESULT hr = webViewController_->get_CoreWebView2(&webView_);
                                if (FAILED(hr)) return hr;
                                webViewController_->put_IsVisible(TRUE);
                                ComPtr<ICoreWebView2Controller2> controller2;
                                if (SUCCEEDED(webViewController_.As(&controller2))) {
                                    COREWEBVIEW2_COLOR background{255, 14, 16, 20};
                                    controller2->put_DefaultBackgroundColor(background);
                                }
                                webView_->add_SourceChanged(
                                    Callback<ICoreWebView2SourceChangedEventHandler>(
                                        [this](ICoreWebView2* sender, ICoreWebView2SourceChangedEventArgs*) -> HRESULT {
                                            LPWSTR source = nullptr;
                                            if (SUCCEEDED(sender->get_Source(&source)) && source) {
                                                SetWindowTextW(addressBar_, source);
                                                CoTaskMemFree(source);
                                            }
                                            return S_OK;
                                        }).Get(), &sourceChangedToken_);
                                webView_->add_NavigationCompleted(
                                    Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                        [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                                            RequestScreenshot();
                                            return S_OK;
                                        }).Get(), &navigationCompletedToken_);
                                UpdateWebViewBounds();
                                webView_->Navigate(L"https://www.bing.com/");
                                return S_OK;
                            }).Get());
                }).Get());
        if (FAILED(createResult)) {
            SetWebViewStatus(L"WebView2 环境创建请求失败，请检查 WebView2 Runtime");
        }
    }

    void SetWebViewStatus(const wchar_t* message) {
        webViewStatus_ = message;
        OutputDebugStringW(message);
        OutputDebugStringW(L"\n");
        if (!webView_) InvalidateRect(hwnd_, nullptr, FALSE);
    }

    bool CreateWebViewHost() {
        webViewHost_ = CreateWindowExW(
            0, kWebViewHostClassName, L"",
            WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
            0, 0, 0, 0, hwnd_, nullptr, instance_, nullptr);
        if (!webViewHost_) return false;
        ResizeWebViewHost();
        return true;
    }

    void ResizeWebViewHost() {
        if (!webViewHost_) return;
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int border = ToPixels(kResizeBorder);
        const int left = border;
        const int top = ToPixels(kTitleBarHeight + kToolbarHeight) + border;
        const int right = (std::max)(left + 1, static_cast<int>(client.right) - border);
        const int bottom = (std::max)(top + 1, static_cast<int>(client.bottom) - border);
        MoveWindow(webViewHost_, left, top, right - left, bottom - top, TRUE);
    }

    void UpdateWebViewBounds() {
        if (!webViewController_ || !webViewHost_) return;
        RECT host{};
        GetClientRect(webViewHost_, &host);
        webViewController_->put_Bounds(host);
    }

    void ResizeAddressBar() {
        if (!addressBar_) return;
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int top = ToPixels(kAddressTop);
        const int height = ToPixels(kAddressHeight);
        addressBounds_ = {ToPixels(kAddressLeft), top,
                          client.right - ToPixels(kWindowButtonRightInset), top + height};
        const int inset = ToPixels(10);
        const int width = std::max(1L, addressBounds_.right - addressBounds_.left - 2 * inset);
        MoveWindow(addressBar_, addressBounds_.left + inset, top + (height - addressLineHeight_) / 2,
                   width, addressLineHeight_, TRUE);
    }

    void NavigateFromAddressBar() {
        if (!webView_ || !addressBar_) return;
        const int length = GetWindowTextLengthW(addressBar_);
        std::wstring address(static_cast<size_t>(length) + 1, L'\0');
        GetWindowTextW(addressBar_, address.data(), length + 1);
        address.resize(static_cast<size_t>(length));
        if (address.find(L"://") == std::wstring::npos) {
            address = L"https://" + address;
        }
        webView_->Navigate(address.c_str());
    }

    void Dispose() {
        if (webViewController_) webViewController_->Close();
        webView_.Reset();
        webViewController_.Reset();
        webViewEnvironment_.Reset();
        if (addressBrush_) {
            DeleteObject(addressBrush_);
            addressBrush_ = nullptr;
        }
        if (addressFont_) {
            DeleteObject(addressFont_);
            addressFont_ = nullptr;
        }
        renderTarget_.Reset();
        titleFormat_.Reset();
        dwriteFactory_.Reset();
        d2dFactory_.Reset();
        if (comInitialized_) {
            CoUninitialize();
            comInitialized_ = false;
        }
    }

    HINSTANCE instance_{};
    HWND hwnd_{};
    HWND webViewHost_{};
    HWND addressBar_{};
    WNDPROC addressBarProc_{};
    HBRUSH addressBrush_{};
    HFONT addressFont_{};
    RECT addressBounds_{};
    int addressLineHeight_{};
    bool comInitialized_{};
    Button hoveredButton_{Button::None};
    ToolbarButton hoveredToolbarButton_{ToolbarButton::None};
    TRACKMOUSEEVENT mouseTracking_{sizeof(TRACKMOUSEEVENT), TME_LEAVE, nullptr, 0};
    ComPtr<ID2D1Factory> d2dFactory_;
    ComPtr<ID2D1DCRenderTarget> renderTarget_;
    ComPtr<IDWriteFactory> dwriteFactory_;
    ComPtr<IDWriteTextFormat> titleFormat_;
    ComPtr<ICoreWebView2Environment> webViewEnvironment_;
    ComPtr<ICoreWebView2Controller> webViewController_;
    ComPtr<ICoreWebView2> webView_;
    EventRegistrationToken sourceChangedToken_{};
    EventRegistrationToken navigationCompletedToken_{};
    std::wstring webViewStatus_{L"正在初始化 WebView2…"};
    std::wstring screenshotPath_;
    bool screenshotRequested_{};
};

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::wstring screenshotPath;
    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    if (arguments) {
        for (int index = 1; index + 1 < argumentCount; ++index) {
            if (wcscmp(arguments[index], L"--screenshot") == 0) {
                screenshotPath = arguments[index + 1];
                break;
            }
        }
        LocalFree(arguments);
    }
    MediaSaverWindow window(instance, std::move(screenshotPath));
    if (!window.Create(showCommand)) {
        MessageBoxW(nullptr, L"MediaSaver 初始化失败。请检查 WebView2 SDK、运行时和图形环境。",
                    L"MediaSaver", MB_ICONERROR | MB_OK);
        return 1;
    }
    return window.Run();
}
