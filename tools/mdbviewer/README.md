# MDB Viewer

Windows 上的只读 LMDB 查看器。支持 `progress.mdb`、`planets.mdb` 等单文件存档，以及目录型环境中的 `data.mdb`。不支持 Microsoft Access 的同名扩展格式。

将文件拖到窗口或下方的 WebView2 内容区，顶部地址栏会显示完整路径。一次拖入多个文件时打开第一个。也可点击“打开”（Ctrl+O）、在地址栏中粘贴路径后按回车（Ctrl+L 定位），或将路径作为启动参数。按 F5 刷新当前库。

- 主库每页显示 50 条，点击“打开子库”浏览命名数据库，点击“主库”返回。
- 自动识别 UTF-8 文本，其他数据以十六进制显示。点击值可展开预览，最多读取前 4 KiB，字节数列显示原始长度。勾选“十六进制”可查看文本原始字节。
- 仅读取可信的本地 LMDB 文件。每次读取一页时短暂阻止写入，不创建锁文件，读取结束即关闭。若其他程序已用写权限打开数据库，请先关闭该程序或打开一致的备份。游戏自定义的压缩和序列化格式按原始字节展示。

## 构建与测试

需要 MSVC、CMake 3.25+、仓库的 `lmdb` 子模块、Microsoft.Web.WebView2 SDK 和 WebView2 Runtime。与 `mediasaver` 共用 SDK 查找规则，自动从 NuGet 缓存查找，也可传 `-DWEBVIEW2_SDK_DIR=<包根目录>`。页面作为 Win32 资源嵌入程序。

在仓库根目录运行：

```powershell
cmake -S . -B build -DXX12_BUILD_TOOLS=ON
cmake --build build --config Release --target mdbviewer mdbviewer_tests
build\tools\mdbviewer\Release\mdbviewer_tests.exe
build\tools\mdbviewer\Release\mdbviewer.exe "$env:LOCALAPPDATA\xx12\snake\progress.mdb"
```

也可独立配置 `cmake -S tools/mdbviewer -B build/mdbviewer-standalone -A x64`，再构建相同目标。

查看器和示例共用 `xx12::lmdb`。查看器调用 `xx::LMDB::InitReadOnlyFile(file, xx::LMDBReadLock::DenyWriters, options)`，由封装管理只读句柄和文件长度检查。默认的 `LockFile` 策略使用 LMDB 锁文件；`CallerManaged` 仅适用于调用方自行保证读取期间数据稳定的场景。

仓库当前的 LMDB 在 Windows 上即使指定 `MDB_RDONLY` 也会申请异步写句柄。`src/xx_lmdb.cmake` 在共享构建目录生成修正版，为只读环境跳过该句柄，保留读写环境的正常行为。升级子模块时请复核此处并运行 `mdbviewer_tests`、`snake_tests` 和 `terra_star_ship3_tests`。
