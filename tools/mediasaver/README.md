# MediaSaver

一个 C++23 原生 Win32 精简浏览器，包含：

- DWM 扩展客户区的无边框窗口；
- Direct2D + DirectWrite 绘制标题栏、浏览器工具栏和窗口按钮；
- Win32 命中测试、拖动、缩放、最小化、最大化和关闭；
- 后退、前进、刷新按钮；
- 可编辑地址栏，按 Enter 导航，并在页面导航后同步 URL；
- 异步 WebView2 环境与控制器初始化，页面区域位于浏览器工具栏下方。

## 构建

项目依赖 Microsoft WebView2 SDK（NuGet 包 `Microsoft.Web.WebView2`）以及机器上的 WebView2 Runtime。
SDK 不随仓库提交。安装 NuGet 包后，配置项目时传入包根目录：

```powershell
cmake -S . -B build -DWEBVIEW2_SDK_DIR="$env:USERPROFILE\.nuget\packages\microsoft.web.webview2\1.0.3537.50"
cmake --build build --config Release --target mediasaver
```

如果 SDK 位于用户 NuGet 缓存的标准路径，CMake 会自动选择最新版本；也可以通过环境变量
`WEBVIEW2_SDK_DIR` 指定路径。运行程序需要安装 Evergreen WebView2 Runtime。

## 应用内置截图

为了验证 D2D 自绘界面与 WebView2 合成后的实际布局，可以传入 `--screenshot`：

```powershell
build\tools\mediasaver\Release\mediasaver.exe --screenshot "$env:TEMP\mediasaver.png"
```

程序会等待首个页面导航完成，使用 WebView2 `CapturePreview` 获取网页内容，从窗口客户区读取已绘制的标题栏、工具栏和原生地址输入框，合成为一张 PNG 后自动退出。截图与实时窗口共用同一个输入框，截图时不会额外绘制网址。

检查连续缩放时，请在隔离的 Win32 Desktop 中以普通模式启动，选中地址栏中的部分文字，分别从右下角和左上角放大再缩小窗口。在调整尺寸期间检查文字、选区以及工具栏两侧的缩放边缘。`--screenshot` 只记录导航完成时的一帧。

## 集成说明

`tools/CMakeLists.txt` 已加入这个目标，因此启用根项目的 `XX12_BUILD_TOOLS` 时会一起配置。
项目使用 WebView2 SDK 提供的 `WebView2.h` 与 loader library，未复制第三方 SDK 文件到仓库。
