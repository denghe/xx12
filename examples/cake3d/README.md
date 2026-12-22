# 圣诞焦糖布丁 · Crème Caramel

`cake3d` 是同目录 `cake3d.html` 的原生 C++23 / xx12 示例。模型和噪声在启动时生成，HLSL 由 Windows SDK 的 DXC 在构建时编译并嵌入程序。运行时无需浏览器、网络或原 HTML。

## 构建

在已加载 MSVC x64 工具链的终端中，从仓库根目录运行以下命令。也可以在 CLion 中加载根项目，选择 `cake3d`。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DXX12_BUILD_EXAMPLES=ON
cmake --build build --target cake3d -j 8
```

可执行文件位于 `build/examples/cake3d/cake3d.exe`。单独配置本示例时，使用以下命令。

```powershell
cmake -S examples/cake3d -B build/cake-standalone -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/cake-standalone --target cake3d -j 8
```

## 操作

| 输入 | 效果 |
| --- | --- |
| `1` 晃一晃 | 拖动瓷盘，或轻点画面让布丁晃动 |
| `2` 挖一勺 | 在布丁上按住，松开挖起。也可直接把银勺拖到布丁上 |
| 提起银勺后 | 拖动银勺查看切面，轻点银勺或空白处送出，轻点布丁继续挖 |
| `3` 转视角 | 拖动旋转，滚轮或双指捏合缩放 |
| 右键、中键或 `Shift` 加拖动 | 临时旋转视角 |
| 方向键、空格 | 调整视角，或触发当前模式的晃动、挖取 |
| `R`、`F` | 重新上桌、切换无边框全屏。全屏静置后隐藏界面 |
| `Esc` | 先退出全屏，窗口模式下送出已提起的一勺并回到晃动模式 |
| `F12`、`Alt+F4` | 引擎截图、关闭程序 |

## 实现与验证

- `volume.cpp` 保留原版 187 × 89 × 187 的有符号距离场、22 轮三通道扩散求解和 Marching Cubes 网格提取。每勺分别生成切块与剩余布丁。
- `geometry.cpp` 根据原版种子和参数生成餐具、装饰、松枝和灯串。灯串按弧长取样，每圈沿曲线分配扭转角，使导线首尾闭合。`tables.h` 中的查找表和多面体数据取自页面内嵌的 Three.js r180，文件中保留其 MIT 许可。
- `simulation.cpp` 以 1/120 秒的固定步长更新布丁操作、勺子动画和相机，按累计帧时间补足逻辑更新并保留不足一步的余量，开关 VSync 不会改变逻辑步长。分层形变仍使用 1/240 秒的物理子步。体建模由单独的工作线程按请求顺序执行，重置会丢弃上一轮的待取结果。
- `renderer.cpp`、`scene.hlsl`、`screen.hlsl` 实现阴影、平面反射、环境反射、景深和色调映射。六个立方体面存放在二维图集中，主渲染目标的半精度 Alpha 通道存储视空间深度。相机和变换在更新阶段计算，静止时复用已渲染画面。
- `hud.cpp` 使用 Direct2D 和 DirectWrite 缓存文字和图标。字体栅格化、环境图边界过滤和浏览器实现存在细微差异。

在仓库根目录运行以下命令，可核对原版网格计数、平均扩散值、灯串坐标和接缝、15～10000 渲染 FPS 及卡顿下的 120 Hz 逻辑一致性、连续挖取、拖勺、装饰转移以及异步重置。最后一条命令在隐藏桌面运行并直接保存 DX12 后备缓冲。

```powershell
cmake --build build --target cake3d_tests -j 8
build/examples/cake3d/cake3d_tests.exe
python examples/zookeeper_ds/tools/run_hidden.py 30 build/cake3d.log build/examples/cake3d/cake3d.exe --seconds 5 --capture build/cake3d.png
```

`--seconds N` 从初始网格就绪后计时。`--capture 路径.png` 使用 SDR 输出，未指定时长时默认运行 5 秒。`--debug-layer` 开启 DX12 调试层。

对照原版时，将浏览器视口和程序客户区设为 1280 × 800，浏览器设备像素比设为 1。摆盘完成后等待 5 秒查看初始画面。按 `2` 和空格，等银勺停稳后检查切口和勺上切块。接着按 `3`，再按四次左方向键，等视角停稳后检查盘面倒影和灯串位置。
