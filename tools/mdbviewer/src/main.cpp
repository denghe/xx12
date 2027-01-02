#include "database.h"

#include <windows.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>

#include <algorithm>
#include <array>
#include <string_view>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t title[] = L"MDB Viewer";
constexpr int openId = 101, refreshId = 102;
constexpr COLORREF canvas = RGB(14, 16, 20), toolbar = RGB(19, 22, 28), field = RGB(32, 39, 51);

std::wstring ViewerHtml() {
    const auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(1), RT_RCDATA);
    if (!resource) return {};
    auto* bytes = static_cast<const char*>(LockResource(LoadResource(nullptr, resource)));
    const int size = static_cast<int>(SizeofResource(nullptr, resource));
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, size, nullptr, 0);
    std::wstring html(length, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, size, html.data(), length);
    return html;
}

class Window {
public:
    int Run(HINSTANCE instance, int show, const wchar_t* path) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = Proc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"MdbViewerWindow";
        if (!RegisterClassW(&wc)) return 1;
        const auto dpi = GetDpiForSystem();
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int width = std::min<int>(MulDiv(1180, dpi, 96), work.right - work.left - 48);
        const int height = std::min<int>(MulDiv(760, dpi, 96), work.bottom - work.top - 48);
        if (!CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, title,
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                             width, height, nullptr, nullptr, instance, this)) return 1;
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        open_ = Button(instance, openId, L"打开");
        refresh_ = Button(instance, refreshId, L"刷新");
        address_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                   0, 0, 0, 0, hwnd_, nullptr, instance, nullptr);
        if (!open_ || !refresh_ || !address_) return 1;
        UpdateFont();
        Layout();
        if (path) Open(path);
        ShowWindow(hwnd_, show);
        UpdateWindow(hwnd_);
        InitializeWebView();
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_KEYDOWN) {
                const bool ctrl = GetKeyState(VK_CONTROL) < 0;
                if (msg.wParam == VK_RETURN && msg.hwnd == address_) { OpenAddress(); continue; }
                if (msg.wParam == VK_F5) { Refresh(); continue; }
                if (ctrl && msg.wParam == 'O') { Browse(); continue; }
                if (ctrl && msg.wParam == 'L') { FocusAddress(); continue; }
            }
            if (!IsDialogMessageW(hwnd_, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        return static_cast<int>(msg.wParam);
    }

private:
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        return self ? self->Handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {Px(600), Px(420)};
            return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED && address_) Layout();
            return 0;
        case WM_MOVE:
            if (controller_) controller_->NotifyParentWindowPositionChanged();
            return 0;
        case WM_DPICHANGED: {
            UpdateFont();
            auto& r = *reinterpret_cast<RECT*>(lp);
            SetWindowPos(hwnd_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            Layout();
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            auto dc = BeginPaint(hwnd_, &ps);
            RECT top{0, 0, bounds_.right, bounds_.top};
            Fill(dc, top, toolbar);
            Fill(dc, addressBounds_, field);
            if (!status_.empty()) {
                Fill(dc, bounds_, canvas);
                Label(dc, bounds_, status_.c_str(), RGB(186, 198, 216));
            }
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_DRAWITEM: {
            const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            const bool primary = item.CtlID == openId;
            const bool pressed = item.itemState & ODS_SELECTED;
            Fill(item.hDC, item.rcItem, primary ? (pressed ? RGB(43, 102, 191) : RGB(53, 121, 220))
                                                : (pressed ? RGB(58, 70, 88) : field));
            Label(item.hDC, item.rcItem, primary ? L"打开" : L"刷新", RGB(240, 245, 255));
            if (item.itemState & ODS_FOCUS) DrawFocusRect(item.hDC, &item.rcItem);
            return TRUE;
        }
        case WM_CTLCOLOREDIT: {
            const auto dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, RGB(225, 232, 242));
            SetBkColor(dc, field);
            SetDCBrushColor(dc, field);
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        case WM_COMMAND:
            if (LOWORD(wp) == openId) Browse();
            if (LOWORD(wp) == refreshId) Refresh();
            return 0;
        case WM_LBUTTONDOWN: {
            POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            if (PtInRect(&addressBounds_, pt)) FocusAddress();
            return 0;
        }
        case WM_DROPFILES: {
            auto drop = reinterpret_cast<HDROP>(wp);
            if (!GlobalSize(drop)) return 0;
            const UINT length = DragQueryFileW(drop, 0, nullptr, 0);
            std::wstring path(length + 1, L'\0');
            path.resize(DragQueryFileW(drop, 0, path.data(), length + 1));
            DragFinish(drop);
            if (!path.empty()) Open(path);
            return 0;
        }
        case WM_DESTROY:
            if (controller_) controller_->Close();
            web_.Reset();
            controller_.Reset();
            if (font_) DeleteObject(font_);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd_, msg, wp, lp);
    }

    HWND Button(HINSTANCE instance, int id, const wchar_t* text) const {
        return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                               0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    }

    int Px(int dip) const { return MulDiv(dip, GetDpiForWindow(hwnd_), 96); }

    void UpdateFont() {
        auto font = CreateFontW(-Px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH, L"Microsoft YaHei UI");
        SendMessageW(address_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        if (font_) DeleteObject(font_);
        font_ = font;
    }

    static void Fill(HDC dc, const RECT& rect, COLORREF color) {
        SetDCBrushColor(dc, color);
        FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }

    void Label(HDC dc, RECT rect, const wchar_t* text, COLORREF color) const {
        auto old = SelectObject(dc, font_);
        SetTextColor(dc, color);
        SetBkMode(dc, TRANSPARENT);
        DrawTextW(dc, text, -1, &rect, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
        SelectObject(dc, old);
    }

    void Layout() {
        GetClientRect(hwnd_, &bounds_);
        bounds_.top = Px(58);
        addressBounds_ = {Px(100), Px(12), bounds_.right - Px(100), Px(46)};
        MoveWindow(open_, Px(16), Px(12), Px(72), Px(34), TRUE);
        MoveWindow(refresh_, bounds_.right - Px(88), Px(12), Px(72), Px(34), TRUE);
        MoveWindow(address_, Px(110), Px(18), std::max(1L, bounds_.right - Px(220)), Px(22), TRUE);
        if (controller_) controller_->put_Bounds(bounds_);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void Browse() {
        std::array<wchar_t, 32768> path{};
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner = hwnd_;
        dialog.lpstrFilter = L"LMDB 数据文件 (*.mdb)\0*.mdb\0";
        dialog.lpstrFile = path.data();
        dialog.nMaxFile = static_cast<DWORD>(path.size());
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&dialog)) Open(path.data());
    }

    void FocusAddress() const {
        SetFocus(address_);
        SendMessageW(address_, EM_SETSEL, 0, -1);
    }

    void OpenAddress() {
        const int len = GetWindowTextLengthW(address_);
        std::wstring text(len + 1, L'\0');
        text.resize(GetWindowTextW(address_, text.data(), len + 1));
        const auto first = text.find_first_not_of(L" \t\"");
        if (first != std::wstring::npos) Open(text.substr(first, text.find_last_not_of(L" \t\"") - first + 1));
    }

    void Open(const std::filesystem::path& path) {
        std::error_code ec;
        file_ = std::filesystem::absolute(path, ec);
        if (ec) file_ = path;
        page_ = {};
        Refresh();
    }

    void Refresh() {
        if (file_.empty()) { PostMessageW(hwnd_, WM_COMMAND, openId, 0); return; }
        SetWindowTextW(address_, file_.c_str());
        Read(viewer::Direction::First);
    }

    void Read(viewer::Direction direction) {
        if (!ready_ || file_.empty()) return;
        try {
            page_ = viewer::ReadPage(file_, page_, direction);
            web_->PostWebMessageAsJson(viewer::PageJson(page_).c_str());
        } catch (const std::wstring& message) {
            page_ = {};
            web_->PostWebMessageAsString(message.c_str());
        }
    }

    void WebDrop(ICoreWebView2WebMessageReceivedEventArgs* args) {
        ComPtr<ICoreWebView2WebMessageReceivedEventArgs2> extended;
        ComPtr<ICoreWebView2ObjectCollectionView> objects;
        ComPtr<IUnknown> object;
        ComPtr<ICoreWebView2File> file;
        LPWSTR path{};
        if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&extended))) &&
            SUCCEEDED(extended->get_AdditionalObjects(&objects)) && objects &&
            SUCCEEDED(objects->GetValueAtIndex(0, &object)) && object && SUCCEEDED(object.As(&file)) &&
            SUCCEEDED(file->get_Path(&path)) && path && *path) {
            Open(path);
        } else {
            web_->PostWebMessageAsString(L"无法取得文件路径，请使用上方的“打开”按钮。");
        }
        CoTaskMemFree(path);
    }

    void Message(std::wstring_view message, ICoreWebView2WebMessageReceivedEventArgs* args) {
        using enum viewer::Direction;
        if (message == L"ready") {
            ready_ = true;
            status_.clear();
            Read(First);
        } else if (message == L"drop") WebDrop(args);
        else if (message == L"open") PostMessageW(hwnd_, WM_COMMAND, openId, 0);
        else if (message == L"address") FocusAddress();
        else if (message == L"refresh") Refresh();
        else if (message == L"main") { page_ = {}; Read(First); }
        else if (message == L"next" && page_.offset + page_.rows.size() < page_.total) Read(Next);
        else if (message == L"prev" && page_.offset >= viewer::Page::capacity) Read(Previous);
        else if (message.starts_with(L"sub:")) {
            for (size_t i = 0; i < page_.rows.size(); ++i) {
                if (page_.rows[i].subdatabase && message.substr(4) == std::to_wstring(i)) {
                    page_.database = page_.rows[i].key;
                    Read(First);
                    break;
                }
            }
        }
    }

    void Failed() {
        status_ = L"无法加载查看器，请检查 Microsoft Edge WebView2 Runtime。";
        if (controller_) controller_->put_IsVisible(FALSE);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    HRESULT Configure(ICoreWebView2Controller* controller) {
        controller_ = controller;
        HRESULT hr = controller_->get_CoreWebView2(&web_);
        if (FAILED(hr)) return hr;
        controller_->put_Bounds(bounds_);
        ComPtr<ICoreWebView2Controller2> colors;
        if (SUCCEEDED(controller_.As(&colors))) colors->put_DefaultBackgroundColor({255, 14, 16, 20});
        ComPtr<ICoreWebView2Settings> settings;
        if (SUCCEEDED(web_->get_Settings(&settings))) {
            settings->put_AreDefaultContextMenusEnabled(FALSE);
            settings->put_IsStatusBarEnabled(FALSE);
        }
        EventRegistrationToken token{};
        // Only the initial NavigateToString may load a document. Its navigation
        // URI can differ from the final about:blank document URL.
        hr = web_->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [first = true](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) mutable {
                if (!first) args->put_Cancel(TRUE);
                first = false;
                return S_OK;
            }).Get(), &token);
        if (FAILED(hr)) return hr;
        hr = web_->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) {
                LPWSTR text{};
                if (SUCCEEDED(args->TryGetWebMessageAsString(&text)) && text) Message(text, args);
                CoTaskMemFree(text);
                return S_OK;
            }).Get(), &token);
        if (FAILED(hr)) return hr;
        const auto html = ViewerHtml();
        return html.empty() ? E_FAIL : web_->NavigateToString(html.c_str());
    }

    void InitializeWebView() {
        PWSTR local{};
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return Failed();
        const auto profile = std::filesystem::path(local) / L"xx12" / L"mdbviewer";
        CoTaskMemFree(local);
        const auto hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), nullptr,
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [this](HRESULT result, ICoreWebView2Environment* environment) {
                    if (FAILED(result) || !environment || FAILED(environment->CreateCoreWebView2Controller(hwnd_,
                        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                            [this](HRESULT created, ICoreWebView2Controller* controller) {
                                if (FAILED(created) || !controller || FAILED(Configure(controller))) Failed();
                                return S_OK;
                            }).Get()))) Failed();
                    return S_OK;
                }).Get());
        if (FAILED(hr)) Failed();
    }

    HWND hwnd_{}, open_{}, address_{}, refresh_{};
    HFONT font_{};
    RECT addressBounds_{}, bounds_{};
    ComPtr<ICoreWebView2Controller> controller_;
    ComPtr<ICoreWebView2> web_;
    std::wstring status_ = L"正在加载 WebView2…";
    bool ready_{};
    std::filesystem::path file_;
    viewer::Page page_;
};

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(OleInitialize(nullptr))) return 1;
    int count{};
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    Window window;
    const int result = window.Run(instance, show, args && count > 1 ? args[1] : nullptr);
    LocalFree(args);
    OleUninitialize();
    return result;
}
