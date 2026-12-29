# 圣诞焦糖布丁 · cake3d_gpu

`cake3d_gpu` 是 `examples/cake3d` 的独立 DX12 示例。布丁的体积生成、切割、三色光照扩散、Marching Cubes、拾取和绘制都在 GPU 上执行。运行时只把小型状态记录传回 CPU，体素场和动态网格留在显存中。

## 构建和运行

需要 Windows、MSVC x64、Windows SDK（DXC、RC）、CMake 3.25 或更高版本和 Python 3。以下 PowerShell 命令从仓库根目录执行，使用 Visual Studio 多配置生成器：

```powershell
cmake -S . -B build/cake-gpu -DXX12_BUILD_EXAMPLES=ON -DXX12_BUILD_TOOLS=OFF
cmake --build build/cake-gpu --config Release --target cake3d_gpu -j 8
$exe = (Resolve-Path build/cake-gpu/examples/cake3d_gpu/Release/cake3d_gpu.exe).Path
& $exe
```

也可只配置本示例。构建时仍需仓库中的 `xx12` 和 `examples/cake3d` 源文件。生成的 EXE 已嵌入静态场景和着色器，可脱离源码目录运行。

```powershell
cmake -S examples/cake3d_gpu -B build/cake-gpu-only
cmake --build build/cake-gpu-only --config Release --target cake3d_gpu -j 8
$exe = (Resolve-Path build/cake-gpu-only/Release/cake3d_gpu.exe).Path
```

## 操作

| 输入 | 效果 |
| --- | --- |
| `1` | 晃一晃：点击画面或拖动瓷盘 |
| `2` | 挖一勺：按住布丁，松开提起；也可把银勺拖到布丁上再松开 |
| 银勺提起后 | 拖动查看切面，点击银勺或空白处送出，点击布丁继续挖 |
| `3`、方向键、滚轮 | 进入旋转模式、调整视角、缩放；右键、中键或 `Shift` 加拖动也能旋转 |
| `C`、空格 | 直接挖一勺；空格触发当前模式的操作或激活已选按钮 |
| `Tab`、`Shift+Tab`、`Enter` | 选择和激活界面按钮 |
| `R`、`F`、`Esc` | 重新上桌、切换无边框全屏、退出全屏或送出切块并回到晃动模式 |

## 数据流

`gpu_volume.cpp` 通过同一条 direct queue 录制计算和图形命令。只在初始化、重置或切割时生成网格。晃动、按压和抬勺时，顶点着色器根据姿态参数变形已有网格。

1. `gpu_volume.hlsl` 在 `187 × 89 × 187` 网格上生成模具距离、焦糖膜和当前实体。`grid.h` 由 C++ 和 HLSL 共用。原始模具和焦糖膜在切割后保留，用来确定切面深度与表面材质。
2. `gpu_cut.hlsl` 读取当前实体，分别写入候选实体和切块距离场，并累计有效样本。`gpu_light.hlsl` 在 `63 × 30 × 63` 网格上为两者分别计算边界光照、22 轮红黑交替扩散和一层边界延拓。
3. `gpu_mesh.hlsl` 按查找表输出非索引三角形，顶点包含位置、法线、焦糖距离、切面深度和插值光照。`gpu_commands.hlsl` 处理顶点数、容量检查及切块支点。`renderer.cpp` 用 `DX12Pipeline::DrawIndirect` 直接消费 GPU 写入的绘制参数；主场景、阴影和反射共用这些缓冲。银勺环境图排除银勺及其携带物。
4. 主体和切块各有两套网格。`DX12BufferReadback` 随正常帧提交异步回读 32 字节建模状态。切入动画到达分离点后，只有样本数至少为 15、切块有顶点且两个缓冲均未溢出，才切换到候选版本。重置会丢弃未消费的结果。
5. `gpu_pick.hlsl` 在当前实体内沿射线步进，再二分定位表面；对银勺和提起的切块直接做三角形相交测试。每次拾取异步回读 32 字节。`simulation.cpp` 保留等待按下结果期间的移动和释放事件，避免漏掉同帧点击。

CPU 负责窗口、输入、HUD、相机、120 Hz 交互状态和少量弹簧与勺子姿态计算，以及命令录制。`cake3d_gpu_bake` 在构建时只生成紧凑的参数描述表（约 174 KB 的 `scene.bin`）；餐具、装饰、背景、松针和光照网格在启动时由 `gpu_scene.hlsl` 的计算着色器一次性展开到 GPU 顶点/索引缓冲，噪声图集在启动时按原 LCG 序列生成后上传。程序复用 `cake3d` 的 HUD、场景和后处理着色器，以及 `tables.h` 中的 Marching Cubes 与晶体表（Three.js r180，MIT 许可见原文件）。运行目标仍不链接原项目的 `geometry.cpp`、`volume.cpp` 或建模工作线程。

### 渲染优化

- DX12 按宽、高、格式和采样数复用最近使用的 4 张深度纹理。切换渲染目标时仍清空深度，交换链重建时释放缓存。
- 主场景、平面反射和银勺环境图仅对布丁主体剔除背面。切块、阴影和背景保留双面绘制。
- 松针、树枝、冬青和灯泡仍按原索引顺序分块，包围盒由烘焙器随描述表写入 `scene.bin`。主相机变化或环境图刷新时，按各自视锥筛选并合并连续的可见索引范围。绘制时直接使用这些范围。
- `gpu_scene.hlsl` 的 16 个计算入口与 `cake3d/geometry.cpp` 的生成公式保持同步；修改几何后需同时更新两侧，并用回读缓冲对比顶点与索引。
- 银勺仍按动作阶段刷新 6 个 256 × 256 的面。`SilverPS` 的最大采样层级小于 3，因此只生成第 0 至 3 层。调整粗糙度或采样公式时需复核层数。

## 自测与性能

使用上面任一构建方式设置的 `$exe`。以下命令在隐藏桌面运行，截图直接取自 DX12 后备缓冲。检查脚本输出的子进程退出码 `exit 0` 和自测日志末尾的 `PASS`。

```powershell
$run = 'examples/zookeeper_ds/tools/run_hidden.py'
python $run 45 build/cake-gpu-test.log $exe --debug-layer --self-test --capture build/cake-gpu-test.png
Get-Content build/cake-gpu-test.log
python $run 30 build/cake-gpu-start.log $exe --seconds 5 --capture build/cake-gpu-start.png
python $run 30 build/cake-gpu-cut.log $exe --scoop --seconds 4 --profile --capture build/cake-gpu-cut.png
```

- `--self-test` 按顺序验证标准切割、重复拒绝、强制溢出、切口深度、重置失效、拾取、拖勺取消、按住和同帧点击。对勺上切块使用同一条射线做有无切块的两次测试。通过时自动退出；默认时限为就绪后 15 秒，未通过时返回非零退出码。
- `--scoop` 在就绪后触发一次 `C`，自测时忽略。`--seconds N` 指定运行时长。`--capture 文件.png` 使用 SDR，退出前截图，普通模式未指定时长时默认 5 秒。
- `--profile` 或 `--self-test` 输出设备名、候选网格三角形数、样本数和计时。`overflow` 的低两位分别表示主体、切块溢出，自测中会故意触发一次 `overflow=3`。被拒绝的候选计数不会用于绘制。
- `GPU total` 是生成或切割距离场、扩散和网格输出之间的队列时间戳差。`CPU record` 是录制这批命令及状态复制的耗时。两者均不代表整帧、程序启动或从输入到抬勺的延迟。测性能时关闭 `--debug-layer`。

### 本机测量结果

在 AMD Radeon RX 9070 上，独立 Release 构建连续启动 5 次，每次运行 `--self-test`，关闭调试层。下表列出每个阶段的耗时中位数。首次建模包括首次录制时的开销；侧面切割从已挖去顶部的状态开始。

| 场景 | 主体三角形 | 切块三角形 | GPU 建模 (ms) | CPU 录制 (ms) |
| --- | ---: | ---: | ---: | ---: |
| 首次建模 | 195940 | 0 | 0.432 | 0.271 |
| 顶部切割 | 202700 | 16292 | 0.672 | 0.061 |
| 接续侧面切割 | 210560 | 19564 | 0.679 | 0.062 |
| 重置后挖取装饰处 | 204592 | 16920 | 0.676 | 0.063 |

本机三角形数与 `cake3d/tests.cpp` 逐项吻合。考虑不同设备在零等值面附近的浮点差异，自动检查允许主体相差至多 32 个、切块至多 16 个三角形。

另做了一次光照对照：在 GPU 上按网格棱去重，每个交点只统计一次 RGB 三通道的和，按 1/16384 量化再累加。上表的 7 个非空网格与原版的独立顶点数均相同，顶点平均光照的最大绝对差约 0.00055，出现在接续侧切的切块。该统计只用于对照，常规构建和上表计时都没有启用。初始场景静置 5 秒后，在 1280 × 800 SDR 截图上，两个版本逐像素、逐通道的平均绝对差为 0.013（取值范围 0–255）。

## 取舍

- 双缓冲主体、切块分别预留每版 150 万和 30 万个顶点。按缓冲长度计算，动态建模和拾取合计约 214.5 MiB，另需静态资源、渲染目标和驱动分配空间。非索引输出会重复存储共用顶点，三角形写入顺序也可能变化。
- GPU 扩散的更新顺序与 CPU 顺序迭代不同。布丁拾取基于插值距离场，轮廓、很薄的残片和切面边缘可能与逐三角形拾取略有差异。命中结果需等对应帧提交完成才能消费。
