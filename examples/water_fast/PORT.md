# 迁移清单与验证边界

以下为原迁移版（Quality）记录。新增的 Fast、Performance 及 Overlay 的实现和验证范围见 [FAST.md](FAST.md)。

基线为 wildshell-water 的本机工作树（22ecf6ca，含本机 project.godot 的显示配置），Godot 4.8 GL Compatibility。以工程运行时内容、行为和测试为迁移范围。以下为动工前的对应关系。

|优先级|源文件|目标|处理|
|---|---|---|---|
|P0|project.godot、demo/main.tscn、water/coast.tscn|CMakeLists.txt、main.cpp、coast.h|adapted|
|P0|water/shore.gd|shore.cpp、coast.h、renderer.cpp|reimplemented|
|P0|water/coast.gd、water/swash.gd|coast.cpp、coast.h、shore.cpp|reimplemented|
|P0|water/swash.gdshader、grit.gdshaderinc、shore_impact.gdshaderinc|shaders/swash.hlsl、grit.hlsli、shore_impact.hlsli|adapted|
|P0|tests/swash_play.gd|tests.cpp、water --self-test|reimplemented|
|P1|demo/main.gd|main.cpp、renderer.cpp、shaders/land.hlsl|reimplemented|
|P1|demo/toolbar.gd|toolbar.cpp|reimplemented|
|P1|demo/surf.gd|surf.cpp、构建时生成的 surf.opus|adapted|
|P1|water/lagoon.gdshader、breaker_spray.gdshader|shaders/lagoon.hlsl、breaker_spray.hlsl|adapted|
|P1|water/grain.gdshader、rock.gdshader|shaders/land.hlsl|adapted|
|P1|demo/macro_focus.gdshader|shaders/screen.hlsl|adapted|
|P1|README.md、docs/reef.webp|README.md、docs/reef.webp|adapted、copied|
|—|*.uid、.godot/、docs/.gdignore、.git*|引擎导入缓存、资源 ID、仓库元数据|not_applicable|

## 状态与接口

- 场景从礁岸高潮开始，日间、静音、显示工具栏和飞沫。输入包括视角、缩放、相机复位、三档潮位、昼夜、音量开关、工具栏、局部水面拾取和拖动终止。使用系统语言切换中英文。
- 海岸与潮沟分别保留 2 张 1400×448 RGBA8 纹理，含水面、速度、碰撞与飞沫。模拟时间共享。每帧 dt 上限 0.067，风暴加速只用于海岸。固定种子 87100、987、1643、68201。切换场景清空交互轨迹和涟漪，不清空历史。
- 源工程仅在内存保存状态。没有独立存档、偏好文件、网络、版本迁移、恢复协议、原生头文件、外部资源清单或自定义启动参数。原测试通过引擎 --script 运行。程序化生成网格、地形、音频、材质。唯一非代码资源为说明用动图。
- 1280×720、canvas_items、默认保持比例、背景色 #0e2d34、4× MSAA。原项目的 mobile 分支降低砂砾数量，目标为 xx12 的 Windows 桌面构建。Godot 编辑器和移动端运行环境不适用。
- P2 无明确暂缓效果。下方记录 PCG 序列、GPU 量化、光照、深度、字体与音频的验证结果。

## 基线

原脚本在 RX 9070 上输出 SWASH_OK 2976，最小余量 0.006548546，泥沙位移 −0.01984 至 +0.01888，积水 0.063144，消退 0.025098。固定时间序列在三个潮位各采 104 帧，另以 60 Hz 顺序截取礁岸、全景、潮沟、风暴、夜间风暴。

## 移植验证

以 Windows x64、RX 9070、Godot 4.8 stable 及本地 xx12 为基准。使用同一份源工程的工作副本运行原测试和导出参照值，原工程保持不变。图形程序均在 Win32 隔离桌面执行。原版通过 `--script res://tests/swash_play.gd` 运行，目标端使用 `water_fast.exe --debug-layer --trace DIR`，通过 `--captures DIR --en` 另行读取后缓冲区。

|项目|Godot|C++ / D3D12|
|---|---:|---:|
|水线采样通过数|2,976|2,976|
|最小干湿余量|0.006548546|0.006548557|
|低潮、高潮、风暴的浪高范围|0.183216 / 0.203294 / 0.235922|0.183216 / 0.203294 / 0.235922|
|三档浪头观测点|262 / 315 / 331|262 / 315 / 331|
|三档回流观测点|132 / 265 / 206|133 / 266 / 207|
|泥沙位移范围|−0.01984 至 +0.01888|−0.01984 至 +0.01888|
|积水深度、消退量|0.06314407 / 0.02509804|0.06314479 / 0.02509804|
|平行、交叉、迎面碰撞强度|0 / 0.709804 / 1|0 / 0.709804 / 1|

- 已完成并验证总工程的 Debug 与 Release、示例单独配置的 Release。GPU 自测、交互自测、平移后的拾取与飞沫开关比对均通过。D3D12 调试层运行自测和五组截图时未报告错误或警告。
- 312 步各自的档位、帧序、水位、缓冲区索引一致，导出的模拟时间最大绝对差小于 1e−12 秒。海岸 PCG 终态为 3634893650040348506。两套地形高度及溢流图、飞沫初始点的最大绝对差不超过 2.39e−7。
- 已知差异包括每档回流阈值多命中 1 个观测点，部分 GPU 纹理值和个别水滴起落时刻不同。D3D12 使用眼空间深度、正交阴影图和程序天空反射，DirectWrite 使用系统字体。1280×720 下五组同帧 RGB 平均绝对误差依次为 1.93、2.07、3.17、2.59、2.48，通道范围为 0 至 255。
- 浪声用相同的 16 kHz 噪声与滤波公式生成，构建时按 24 kbps 编为单声道 Opus，嵌入程序。解码后 48 kHz、12 秒。已核对 XAudio2 音源的启动、停止和风暴音量逻辑。与原版 PCM 存在有损编码差异，未进行主观听感测试。
- 未验证其他显卡和驱动组合。明确暂缓项为零。
