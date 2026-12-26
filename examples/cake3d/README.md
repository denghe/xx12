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
| `3` 转视角 | 拖动旋转，滚轮缩放（所有模式均可缩放） |
| 右键、中键或 `Shift` 加拖动 | 临时旋转视角 |
| 方向键、空格 | 调整视角，或触发当前模式的晃动、挖取 |
| `Tab`、`Shift+Tab`、`Enter` | 向前、向后选择按钮，激活所选按钮 |
| `R`、`F` | 重新上桌、切换无边框全屏。全屏静置后隐藏界面和光标 |
| `Esc` | 先退出全屏，窗口模式下送出已提起的一勺并回到晃动模式 |
| `Ctrl+Shift+Tab`、`F9`、`Alt+F4` | 切换引擎控制台、截图、关闭程序 |

## 代码导读

从 `game.cpp` 的 `Game::Update()` 看一帧的流程：等待初始网格，推进模拟，更新 HUD 和光标，准备渲染数据。`Draw()` 只提交绘制命令。`main.cpp` 负责启动、解析参数和处理异常。

### 输入

- `game_input.cpp` 通过 `xx::GameBase` 的键鼠回调把输入映射为游戏操作。`OnMouseDown()` 和 `OnMouseUp()` 分别读取事件发生时的 `mousePos`（客户区左上角为原点，单位为物理像素），即使两次事件发生在同一帧也能识别点击。只有发起拖动的按键能结束拖动。失去捕获或打开控制台会取消当前按压。
- `GfxInit()` 调用 `InitDefaultCursors()` 加载引擎自带的光标图集。`UpdateCursor()` 根据按钮、银勺、挖取目标和拖动状态选择 `uiCursor`。引擎隐藏系统光标，在界面上方绘制软件光标。全屏闲置时用 `uiCursorVisible` 同时隐藏两者。

### 模拟与拾取

- `simulation.h` 按相机、托盘、布丁、银勺、切块和装饰组织状态。`Simulation::Tick()` 用 `xx::FixedClock<120>` 补足逻辑更新，保留不足一步的余量。每个需要物理计算的逻辑步执行两次 1/240 秒子步。
- `FixedUpdate()` 根据相机移动、银勺动作、布丁晃动和成形进度判断场景是否变化。`Tick()` 将各步的变化与加载、调整窗口等一次性请求合并到 `FrameChanges`。不足一步时保留请求；一帧补算多步时按最终姿态刷新银勺反射，切入期间延后刷新。
- `Simulation::PickingRay()` 和渲染投影共用 `Camera` 的距离与视野参数。射线从托盘坐标系转到目标网格的局部坐标系。`Ray::Intersect()` 先用每 256 个三角形的包围盒粗筛，再按索引顺序求最近交点。建模、物理和精确求交使用双精度 `Vec3d`，顶点和渲染常量使用 `xx::Float3`、`xx::Float4`、`xx::Float4x4`。
- `simulation_spoon.cpp` 中的 `ScoopTiming` 定义切入、提起和送出的时间点。`ScoopPlan` 保存挖取轨迹，`LiftState`、`CarryState`、`ReturnState` 分别保存提起、拖动和送出时的数据。按住时暂停切入，松开后 `TryDetachBite()` 等待建模完成，同时替换布丁和切块。银勺停留时再次点击布丁，会先送出当前切块，再处理下一次挖取。

### 模型生成

- `geometry.cpp` 从 `SceneAssets` 构造函数依次生成餐具、装饰、桌面、松枝和灯串。各步骤共用一个随机数序列，改变取样顺序会影响后续模型。`AddSurface()` 用 `SurfaceOptions` 指定三角形绕序和法线生成方式。灯串按弧长取样，沿曲线分配扭转角以闭合导线。
- `volume_worker.h` 将建模请求按提交顺序交给同一条工作线程。重置时会丢弃待取结果，并将重置排在已提交的切割之后。`Volume::Carve()` 在切块达到最小体积后才写回布丁的距离场。
- `volume.cpp` 从 187 × 89 × 187 的有符号距离场生成布丁。`SolveDiffusion()` 在较粗的网格上收集内部单元、设置边界光照、迭代 22 轮扩散，再向外延伸一层供插值。每个单元的 `LightBands` 保存三个通道；按固定顺序原地迭代，每次用双精度累加、单精度写回。
- `BuildMesh()` 按 Marching Cubes 查表，`AddEdgeVertex()` 在穿过表面的棱上插值位置、法线、焦糖距离、切入深度和光照。`Vertex::Pudding()`、`Crystal()`、`Linen()` 和 `Glow()` 将不同材质的数据打包进同一套 44 字节顶点布局。`tables.h` 的查找表和多面体数据来自原页面内嵌的 Three.js r180，文件中保留其 MIT 许可。

### 渲染与界面

- `renderer.cpp` 中的 `Renderer::Update()` 只读模拟状态，准备世界变换、变形参数和相机。`MeshBuffers` 负责上传网格，`Pipelines` 关联着色器入口。`Renderer::Draw()` 依次处理房间环境图、阴影、平面反射、银勺环境图、主场景、后处理和 HUD。房间环境图只烘焙一次，银勺环境图按需刷新，场景静止时直接复用后处理结果。
- `scene.hlsl` 中的 `worldPos` 和 `worldNormal` 用于光照，`materialPos` 通常保存变形前的局部位置。`GarnishVS` 为浆果和晶体提供各自的材质坐标，`GarnishPS` 按 `GarnishKind` 调用五种装饰的着色函数。`PuddingPS` 同时用于布丁和切块；`PorcelainPS` 和 `CaramelPS` 通过 `EvaluateTableLighting()` 共用盘面光照。每个环境图的六个面放在一张 3 × 2 图集中。
- `screen.hlsl` 的 `PostPS` 读取主场景 Alpha 通道中的视空间深度，计算景深和色调映射。`OverlayPS` 最后合成 HUD。字体栅格化、环境图边界过滤与浏览器实现存在细微差异。
- `hud_model.cpp` 中的 `MeasureHud()` 按逻辑像素计算布局参数，`HintText()` 从当前交互状态选择提示。`hud.cpp` 中的 `ApplyLayout()` 计算绘制和命中区域，`Paint()` 只在布局或内容变化时重绘缓存。

本目录的 `.clang-format` 用于 C++ 和 HLSL。批量排版时跳过原始数据表 `tables.h`。

## 验证

`tests.cpp` 核对数学运算、网格计数、平均扩散值、灯串接缝和失败挖取后的几何一致性。`simulation_tests.cpp` 覆盖 15～10000 渲染 FPS、长帧补算、静止后停止重绘、反射刷新时机、HUD 布局与提示切换、拖盘、缩放、连续挖取、拖勺、装饰转移及异步重置。拾取测试在四个网格上分别对照粗筛与完整遍历，检查命中、交点和法线；输出的耗时中位数仅供参考。

`input_tests.cpp` 直接调用 `GameBase` 的事件分发函数，验证同帧按下和释放、方向键重复、多键交叠、UI 拦截、捕获取消及控制台切换。测试程序无需创建窗口或图形设备。

以下命令沿用上面的 Ninja 构建目录。最后一条命令在隐藏桌面运行并直接保存 DX12 后备缓冲。

```powershell
cmake --build build --target cake3d_tests -j 8
build/examples/cake3d/cake3d_tests.exe
python examples/zookeeper_ds/tools/run_hidden.py 30 build/cake3d.log build/examples/cake3d/cake3d.exe --seconds 5 --capture build/cake3d.png
```

`--seconds N` 从初始网格就绪后计时。`--capture 路径.png` 使用 SDR 输出，未指定时长时默认运行 5 秒。`--debug-layer` 开启 DX12 调试层。

对照原版时，将浏览器视口和程序客户区设为 1280 × 800，浏览器设备像素比设为 1。摆盘完成后等待 5 秒查看初始画面。按 `2` 和空格，等银勺停稳后检查切口和勺上切块。接着按 `3`，再按四次左方向键，等视角停稳后检查盘面倒影和灯串位置。
