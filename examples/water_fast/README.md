# Wildshell Water · xx12 快速版

默认启动原生分辨率快速模式。可用 `--quality` 恢复迁移版画质，`--performance` 将场景宽度限制在 1920 像素。独立构建、游戏中叠加水面与 4K 基准测试详见 [FAST.md](FAST.md)。

海岸水流的原生 C++23 / Direct3D 12 示例。程序生成地形、礁石、砂砾和 12 秒循环的海浪声。着色器和声音随程序一起编译，运行时只需 `water_fast.exe`，无需安装 Godot。

![原版提供的礁岸效果参考](docs/reef.webp)

## 编译与启动

在 xx12 仓库根目录使用带 C++ 桌面开发组件的 Visual Studio、Windows SDK（含 DXC）、CMake 3.25 或更高版本和 Python 3。以下命令使用 Visual Studio 多配置生成器。

```powershell
cmake -S . -B build
cmake --build build --config Release --target water_fast --parallel
.\build\examples\water_fast\Release\water_fast.exe --zh
```

也可以在同一仓库里单独配置示例。单独配置会从上两级目录加载 xx12 和仓库内的依赖。

```powershell
cmake -S examples/water_fast -B out/water_fast
cmake --build out/water_fast --config Release --target water_fast --parallel
.\out\water_fast\Release\water_fast.exe
```

运行需要支持 D3D12 和 Shader Model 6.0 的显卡。Quality 还需要多重采样支持。默认使用 Windows 界面语言，`--zh` 与 `--en` 可强制指定工具栏语言。初始镜头为日间礁岸，高潮，静音。

| 操作 | 效果 |
|---|---|
| 左键点击或拖动 | 产生涟漪，移动时在两侧留下尾迹。松开会终止尾迹 |
| 右键拖动、滚轮、`R` | 旋转、缩放、重置当前镜头 |
| `V` | 依次切换礁岸、全景、潮沟 |
| `1` / `2` / `3` | 低潮、高潮、风暴。在固定水位的潮沟中选择潮位会返回礁岸 |
| `N` / `M` / `H` | 切换夜色、海浪声、工具栏 |

## 在其他 xx12 场景中复用

`coast.h` 暴露模拟接口。DX12 初始化后构造 `water::Coast`，设置初始潮位并调用一次 `setup()`。每次更新调用 `advance(dt)`，时间单位为秒。渲染前至少更新一次，正常帧不读回 GPU 纹理。演示的镜头、控件和声音与模拟分离，调用顺序见 `main.cpp`。

```cpp
water::Coast coast;
coast.tide = water::Tide::High;
coast.setup();

// 在更新阶段根据交互调用
coast.splash({-4.0f, 1.4f});
coast.moveWake({-4.0f, 1.4f});
coast.advance(1.0 / 60.0);
coast.endWake();
```

- 坐标使用海岸局部 XZ。新涟漪替换旧涟漪，持续移动时每帧调用 `moveWake`，离水或瞬移前调用 `endWake`。可设置 `transform`，矩阵按 DirectXMath 的行向量约定使用。拾取时将同一矩阵传给 `Camera::pick`。
- `tide` 支持 `Low`、`High`、`Storm`。`inlet` 使用独立水流历史。`night` 控制夜色渐变，`sprayEnabled` 控制飞沫，`buoy` 指定固定波源，`diving` 加深跟踪目标附近的水色。可从 `swash.heave()` 读取潮沟浮动偏移。
- 带反馈的区域为 12 × 12 个世界单位。延伸水面铺至远海。高度图由启动时的 166 × 166 网格与静态礁石生成。新增碰撞体不会自动进入水流模拟。自定义海岸时需同步调整 `shore.cpp` 的地形、`shaders/grit.hlsli` 的岸线与 `coast.cpp` 的发射点。
- `shaders/swash.hlsl` 更新水面、速度、湿沙、泡沫和泥沙。`shore_impact.hlsli` 负责水流碰撞、涡旋和飞沫记录。`lagoon.hlsl` 处理浪头前倾、折射、水深、泡沫和雨圈。`land.hlsl`、`lighting.hlsli`、`breaker_spray.hlsl`、`screen.hlsl` 分别处理材质、光照、飞沫与镜头效果。

## 回归检查

以下命令以总工程的 Release 目录为例。测试需要图形驱动，窗口会隐藏。PowerShell 中可通过管道查看输出。

```powershell
$exe = '.\build\examples\water_fast\Release\water_fast.exe'
& $exe --self-test 2>&1 | Out-Host
& $exe --trace out/water-trace 2>&1 | Out-Host
& $exe --captures out/water-shots --zh 2>&1 | Out-Host
```

- `--self-test` 从真实 GPU 纹理采样 2,976 个水线点，检查积水、退浪、湿沙、侵蚀沉积、碰撞、飞沫、尾迹和潮沟历史。另检验镜头、拾取、按钮、键盘、窗口比例、海岸平移、飞沫可见性和音频。通过时会看到 `SWASH_OK 2976` 和 `CONTROLS_OK`，退出码为零。
- `--trace DIR` 运行上述测试并导出逐帧状态 `steps.csv`、两张 RG32F 高度图、RGBA32F 飞沫发射点和 12 份 RGBA8 水流纹理。二进制文件按行紧密排列，无文件头。
- `--captures DIR` 以 60 Hz 固定步长依次输出礁岸、全景、潮沟、风暴和夜间风暴的五张 PNG。它与自测分开运行。若已安装 Windows 图形工具，可以附加 `--debug-layer` 启用 D3D12 验证。

Quality 模式的源文件对应关系、原版采样结果与差异见 [PORT.md](PORT.md)。
