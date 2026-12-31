# Water 快速渲染版

**推荐游戏使用 Overlay，独立观察使用 Fast。** 两者共用水面着色器。Fast 还画出沙地、石头、阴影、镜头效果和工具栏。Overlay 仅在调用者提供的目标上绘制水和飞沫。

## 运行与复测

双击 water-fast.exe 即为 Fast 模式。独立构建所得可执行文件名为 water_fast.exe，命令参数相同。默认关闭垂直同步，`--uncapped` 仍可传入以保持命令兼容。帧时间测试在隐藏窗口直接创建 3840×2160 渲染目标，使用 D3D12 GPU 时间戳，完成后退出。

```powershell
.\water-fast.exe --fast --uncapped
.\water-fast.exe --performance
.\water-fast.exe --quality
.\water-fast.exe --fast --bench-4k 2>&1 | Out-Host
.\water-fast.exe --performance --bench-4k 2>&1 | Out-Host
.\water-fast.exe --quality --bench-4k 2>&1 | Out-Host
.\water-fast.exe --fast --self-test --debug-layer 2>&1 | Out-Host
```

| 模式 | 3D 内部分辨率 | 水面与场景处理 |
|---|---|---|
| `--quality` | 原生 | 保留迁移版的折射、4× MSAA、全材质和 2048 阴影。硬件不支持时回退至 2× |
| `--fast` | 原生 | 预计算细节、预乘透明混合、单采样 RGBA8 和 1024 阴影 |
| `--performance` | 最高 1920×1080 | 同 Fast，整幅 3D 场景缩放到窗口，UI 保持原生。窗口不超过 1080p 时与 Fast 相同 |

## 4K 测量

RX 9070，i7-14700K，Windows，Release，SDR。每个视角预热 90 帧，固定 1/60 秒模拟步长，再采集 330 帧。下表合并两轮常规 GPU 时间戳记录，每格是该视角 660 帧的中位数，单位为毫秒。最后一列单独分阶段测量每帧的模拟、水面与飞沫时间之和，再取中位数。

| 场景 | 原版 | Fast | Performance | Fast 水相关阶段 |
|---|---:|---:|---:|---:|
| 礁岸 | 3.576 | 0.654 | 0.336 | 0.207 |
| 全景 | 3.871 | 0.684 | 0.383 | 0.256 |
| 潮沟 | 3.288 | 0.601 | 0.312 | 0.142 |
| 风暴 | 3.761 | 0.740 | 0.368 | 0.272 |
| 四个中位数的均值 | **3.624** | **0.670** | **0.350** | **0.219** |

- 完整示例的 GPU 耗时下降约 82% 和 90%。原生 Fast 中，保留模拟、仅跳过水面与飞沫的对照，再加回模拟耗时，四场景的估算值依次约为 0.203、0.264、0.125、0.267 ms。两种测法的差异来自流水线重叠和计时边界。仅水层的预算以本示例中的覆盖率为条件。
- 另用随附的 Release 可执行文件运行一轮 `--bench-4k`，原版、Fast、Performance 分别得到 3.655、0.670、0.351 ms。Fast 四场景 P95 在 0.75–0.91 ms。高负载或 GPU 调度干扰会抬高尾部延迟，开发测试期间也出现过约 3 ms 的 P95。未锁定频率。
- GPU 时间覆盖清屏后的模拟、绘制和输出合成。排除 Present、垂直同步、CPU 等待、首次资源生成及交互时的 UI 重绘。实际游戏的帧率和 GPU 工作量还取决于材质、深度遮挡、屏幕覆盖率和其他渲染阶段。

## 如何接入 xx12

源码包只包含 water 示例。解压到独立目录后，在含 CMake、Visual Studio C++、Windows SDK、Python 的环境中，进入包中的 water 目录，指定已有的 xx12 根目录。也可将示例放到 xx12 的 examples 下沿用原目标。

```powershell
cmake -S . -B build -DXX12_ROOT=C:/Codes/xx12
cmake --build build --config Release --target water_fast --parallel
```

将 `demo.h` 中的 Renderer 设为 Overlay，复用对应的 HLSL 生成规则及引擎资源。无需创建 Toolbar 或调用 Renderer::draw。以下片段按引擎生命周期分别放置，coast 和 surface 保持跨帧存活。

```cpp
water::Coast coast;
water::Renderer surface;

// DX12 初始化后执行一次
coast.setup();
surface.setup(coast, water::RenderMode::Overlay);

// 初始化与目标尺寸变化时传实际像素尺寸
surface.resize(width, height);

// 更新期间执行，须早于绑定场景目标和清除深度
coast.advance(dt);
surface.updateWater(coast, view, projection, elapsedSeconds);

// 同一个目标上先画不透明物体，再叠加水，之后画其他透明物体和 UI
surface.drawWater(coast);
```

- `view` 和 `projection` 使用与场景一致的 DirectXMath 行向量矩阵。水面局部坐标以 XZ 为平面，`coast.transform` 控制位置。模拟的 12×12 局部区域和远海延伸网格沿用原设定。
- Overlay 不申请场景颜色副本、MSAA 目标、沙地和石头的绘制网格、阴影图或镜头后处理目标。初始化及 `coast.advance` 会切换渲染目标，因此安排在场景绘制之前。需要处于 xx12 的标准深度环境，深度清为 1，水面用 LESS_EQUAL 且不写深度。已有目标须已通过 `DX12DepthTestBegin()` 建立匹配深度，画水前勿重清。水层结束后解绑纹理，关闭深度并恢复不透明混合，下一阶段自行设置所需状态。
- 水面颜色按当前示例的 SDR 空间调色。自定义地形需让岸线、高度图和模拟匹配。场景深度可以遮挡水面，新增动态物体不会自动写入静态高度图参与水流或折射。反向 Z、HDR、其他引擎及其他显卡尚未验证。

## 节省了什么，画面改变了什么

1. `fast_water.hlsl` 在初始化生成 512×512 RGBA8 周期纹理，约 1 MiB。运行时用分层采样和交叉平移生成波纹、气泡与泡沫，水面坡度和部分浪头信息移到顶点阶段。保留原网格位移、流场、湿沙、潮汐、尾迹、风暴及飞沫模拟。
2. 用水底高度图估算光程，直接在当前目标上混合，取消渲染深海底、全屏折射副本和两次 MSAA 解析。水下物体保持原投影，贴近石头时更明显。斜视时的水深和近岸颜色与原版有差异。
3. `fast_land.hlsl` 简化沙地、岩石光照和阴影过滤。单采样使细小砂砾及轮廓可能闪烁。Performance 的 3D 画面更柔和，适合还需缩减场景开销的情况。
4. 三档均通过 `--self-test --debug-layer`，包括 2,976 点水线、飞沫、输入与独立 Overlay 的可见和完全遮挡测试。Quality 在 720p 的五张同帧截图与此前 C++ 版本 RGB 一致。另已回读三档各五张 3840×2160 输出。未在完整游戏中验证长时间帧率和动态闪烁。
