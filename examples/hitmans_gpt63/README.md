# Dad ’n Me（hitmans.swf）原生移植

`hitmans.swf` 是本目录的输入文件，片头显示的游戏名是 **Dad ’n Me**。程序运行时只读 `assets/`，不加载 SWF、播放器或脚本解释器。程序使用 120 Hz 固定更新时钟，显示和逻辑调度相互独立；原 SWF 的 30 Hz 时间线每四次固定更新推进一次，两个原始状态之间用矩阵插值显示，因此游戏速度、动画和脚本计时保持原作节奏，同时减少低帧率下的跳动。切换 VSync 不会改变逻辑结果。

原版 Flash 舞台是 640×480（4:3），本移植改为 16:9 宽屏。逻辑高度保持 480，左右各扩展 106.67 逻辑像素（合计 853.33），按 4.5 像素/逻辑像素在 CPU 上合成 3840×2160，带完整 mip 链上传为舞台纹理，再按桌面分辨率取 1–4 倍整数窗口显示（4K 桌面为 2560×1440）。镜头、碰撞、刷怪等原脚本逻辑仍工作在 640 宽安全区，玩家保持在舞台中心（也是宽屏中心），两侧显示更多世界；玩家 HUD、连击计数和 GO 提示固定到新视口左右边缘，屏幕淡入淡出遮罩横向加宽覆盖全屏，云层背景（`bg5`）镜像补到左边缘。菜单、广告、过场和结局仍按原 640 宽布局居中，两侧用画面边缘列延伸补背景。鼠标坐标映射到含左右扩展区的 SWF 逻辑坐标。战斗中按 Esc 会暂停并弹出退出确认框（默认选中“取消”；A/D 或 ←/→ 选择，Enter 确认，Esc 取消，同时支持鼠标与手柄）；非战斗界面 Esc 仍直接退出。程序没有设置引擎帧率上限（`maxFrameRate=0`）。实际游戏使用 GPU 光栅化：每帧把显示列表展开成带逻辑坐标角点、GPU 纹理索引和 SWF 颜色矩阵的实例列表，由 DX12 着色器完成硬件双线性/mip 采样、颜色矩阵变换和预乘 alpha 混合；遮罩先渲染到离屏遮罩目标再按像素裁剪，场景先绘制到与窗口等大的离屏目标后全屏合成到交换链（非战斗根帧两侧边缘列延伸也在合成着色器中完成）。本机隐藏桌面、VSync 开启时全程约 120.0 FPS（战斗 2477 帧 / 20.6 秒，CPU 场景收集与提交合计约 0.03 ms/帧）。关闭 VSync 后 FPS 取决于 GPU 填充率、DX12 提交和音频/窗口消息处理，不会因为 120 Hz 逻辑而锁在 120 FPS。F8 可查看实际绘制 FPS。

## 构建与操作

按仓库 README 准备好 xx12 的构建环境。在仓库根目录的 MSVC x64 开发者终端执行：

```powershell
cmake -S examples/hitmans_gpt63 -B build/hit -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/hit --target hitmans_gpt63 hitmans_tests
build/hit/hitmans_gpt63.exe
```

根工程启用 `XX12_BUILD_EXAMPLES` 时也有同名目标。复制运行版本时请把 EXE 同级的整个 `assets/` 一起复制。只编译或运行游戏不需要下文的转换工具。重新生成资源后如目标未重新链接，请手动同步 `assets/`。

- 鼠标点击 **PLAY**。片头右上角出现跳过按钮后可跳过；主菜单 **START** 开始、**INSTRUCTIONS** 播放操作演示。
- 方向键移动，快速重复按方向键冲刺，`A` / `S` 两种攻击，`Q` 切换画质，`Esc` 退出。`Alt+Enter` 在窗口与无边框全屏间切换，退出全屏时恢复切换前的窗口客户区尺寸。手柄可与键盘同时控制：左摇杆/十字键移动，`A` / `X` 对应两个攻击键位（`A` / `S`），`START` 对应 `Esc`；退出确认框中可用十字键/左摇杆左右移动焦点、`A` 确认、`B` 或 `START` 关闭。菜单和过场中的原版按钮（PLAY、跳过箭头、START、INSTRUCTIONS 等）同样可用十字键/左摇杆移动焦点、`A` 点击确认（沿用原按钮的悬停高亮，不新增界面元素）。抓取、投掷、连击、怒气等由原脚本条件决定。
- 可选 `--seconds 3` 限时运行；`--trace-state` 在当前目录写 `hitmans-trace.txt`，逐逻辑帧记录时间、根帧、玩家 x/y、姿态帧、连击、活动声部数，尚未出场的字段留空。

## 代码和资源来源

原文件 SHA-256：`8C8B0269E464F52E551442AE71580BB4CB8FEB149A39E8801B622196701E3832`。

- `tools/translate.py` 将 FFDec 导出的 568 份 AS 文件转换为 `actions.cpp`，保留脚本路径注释。主逻辑是精灵 1745 的 180 个函数，另有两份内容相同的 HUD 函数、帧脚本、按钮和实例事件。要修改生成逻辑请改转换器。
- `tools/assets.py` 从 XML 取根时间轴 6 帧、657 个精灵、显示深度、矩阵、标签、按钮、颜色、声音和事件编号，写入 `assets/scene.txt`。`assets/art.bin` 存放 1154 张形状图、静态文字和实际用到的 152 个形变采样以及动态数字：形状图、静态文字与形变采样按 FFDec `-zoom 21` 导出（每个逻辑舞台像素 21 个源像素，最大 2226×1239），高于宽屏 4K 所需的 4.5 个源像素；HUD 头像、名称、血条等 160 个原本烘焙密度仅 1–1.4 源像素/逻辑像素的条目在 `hi95` 中按 `-zoom 95` 单独重导（对应 21× 放置后约 4.5 源像素/逻辑像素）；动态数字（设备字体 Arial Bold，id 1616/1751）按 12 倍尺寸生成。`assets/audio/` 为 74 个声音和 3 条流，均转为 24 kbps Opus。
- `movie.cpp` 实现游戏用到的动态属性、显示列表、帧推进、按键、回调、命中和回收。`raster.cpp` 保留 CPU 参考光栅化器供 `hitmans_tests` 与画质对照使用：在 3840×2160 帧缓冲上按深度合成仿射图层和遮罩（视口映射把 SWF 逻辑坐标 `[-106.67, 746.67] × [0, 480]` 映射到输出）：加载时为每张图生成预乘 alpha 的 mip 链（每个 mip 宽度、高度各多留一格边界复制），按源像素/输出像素比例选择最近 mip 层，16.16 定点双线性采样并通过 enkiTS 按行并行光栅化，`raster.cpp` 以 MSVC `/arch:AVX2` 编译；低画质（`Q`）在 CPU 参考路径仍用第 0 层最近邻。实际游戏主程序改用 `gpu.cpp` 与 `shaders/scene.hlsl`、`shaders/composite.hlsl`（构建时由 dxc 编译为头文件）：启动时用 enkiTS 并行解码 `art.bin` 中的 PNG 并转为预乘 alpha（主程序跳过 CPU mip 构建），随后并行计算内容包围盒并原地把边缘像素向透明留白外扩最多 4 texel（避免背景图块拼接处露出地缝），只上传基图并由 DX12 原地生成完整 mip 链，每帧在 `Update()` 收集仿射绘制实例，`Draw()` 一次实例化 GPU 绘制完成采样、颜色矩阵变换和预乘混合；SWF 遮罩渲染到离屏遮罩纹理后按像素裁剪，场景渲染到窗口分辨率目标后再合成为全屏 Quad。宽屏适配也在渲染阶段完成：根层 HUD/提示按左右边缘锚定，淡入淡出遮罩横向放大 1.2 倍，云层背景额外镜像绘制到左边缘，非战斗根帧（菜单/广告/过场/结局）在合成后用两侧边缘列延伸填充。`main.cpp` 用 xx12 驱动输入、4K 纹理上传与 GPU mip 生成（启动优化后本机隐藏桌面实测：`GfxInit` 约 1375→718 ms，其中 `hit::init` 484→78 ms、`gpuInit` 782→531 ms，总计从启动到退出约 1813→1188 ms）、16:9 窗口整数倍缩放、显示和声音解码，用 XAudio2 调节独立声部。`Draw()` 只提交画面。`assets/game.ico` 由游戏内 HUD 主角头像素材合成（多尺寸 16–256 px），经 `resources.rc` 嵌入可执行文件并作为窗口/任务栏图标。`actions.cpp` 中 `DefineSprite_1415/1425/1457/1732` 的车流帧脚本按原版在线 SWF 补全：进入车流路段后按 `bg2.car1` → `bg2.car2` → `ups1` 的过场顺序衔接，最后由 `ups2` 每帧调用 `f_CarDrive` 驱动车辆驶过道路并撞飞玩家、小孩和道具；本地 `hitmans.swf` 中对应的帧脚本为空。

## 验证与复现

`hitmans_tests` 无需窗口，断言关键帧和状态、解码 77 个声音，并覆盖波次切换。第二个参数可省略，提供时会输出 3840×2160 PNG（`stb_image_write`）、`state.txt`、`waves.txt`。测试固定 C++ 随机种子，实际游戏不固定；测试截图仍由 CPU 参考光栅化器生成，实际游戏窗口使用 GPU 光栅化。

```powershell
build/hit/hitmans_tests.exe build/hit/assets build/hitwork/cpp
```

原版比对使用 `D:\Softs\flashplayer.exe`。`tools/reference.py` 复用仓库 `super-mario-crossover_gpt63/flag_hidden_test.py` 的隐藏桌面启动器，用 FFDec 编译独立测试外壳，通过本机 HTTP 加载**未修改的原 SWF**。Flash 的 `BitmapData` 上限低于 4K，所以采样时按 `a=d=4.5` 放大并搭出 16:9 视口（矩阵横移 480 像素，使 640 舞台居中），在采样帧一次性冻结成 2×2 四块 1920×1080 位图（合计 3840×2160），随后逐块做 RLE 扫描并分块 POST 到本机 HTTP 服务器拼回 PNG；由于 Flash 单次脚本执行有 15 秒上限，每帧的编码分散在后续时钟帧完成，游戏时间线不受影响。`probe.as` 在取样瞬间临时应用与原生端相同的宽屏布局（左右 HUD 锚点、遮罩加宽、云层背景镜像左补，取样后恢复），服务器对非战斗根帧用边缘列延伸两侧，保证两侧画面与原生端按同一方案对照。每帧约 25–40 秒，常规 28 帧约 13 分钟，波次 12 帧约 5 分钟，`--timeout` 默认 3600 秒。`tools/probe.as` 驱动与 PLAY、跳过、START 对应的时间轴动作，给 `game.Key.isDown` 注入方向和 A/S 序列；这不是用系统鼠标操作 Flash。C++ 测试则按坐标走按钮命中逻辑。还在隐藏桌面向原生窗口发送过鼠标及键盘消息，验证可从 PLAY 走到战斗并产生连击。

以下令 `$jar` 指向 FFDec 26.6.0 的 `ffdec.jar`，Java 在 PATH 中（也可给 `reference.py` 传 `--java`）。需要 Python、Pillow、NumPy。输出目录须分开；比对要求两侧都是 3840×2160 PNG，输出 `*-pair.png`（两帧各缩小到 1920×1080 后并排，左为 Adobe，右为 C++）。`RGB MAE` 是所有像素三个颜色通道的绝对误差均值，`pixels>25` 为任一通道误差大于 25 的像素比例。脚本逐条列出不同的状态，不忽略随机差异。

```powershell
$tools = 'examples/hitmans_gpt63/tools'
python "$tools/reference.py" build/hitwork/original --ffdec $jar
python "$tools/compare.py" build/hitwork/original build/hitwork/cpp
python "$tools/reference.py" build/hitwork/waveref --waves --ffdec $jar
python "$tools/compare.py" build/hitwork/waveref build/hitwork/cpp --waves
```

本机一次实测（重新运行 Flash 时随机结果会变）：

| 回放帧 | 对照项 | 两端结果 |
| --- | --- | --- |
| 370 | 入场时镜头 x | 2343.1 |
| 580 | 玩家位置、首敌血量 | (−1152.6, 235)，60 |
| 640 | 移动后镜头、玩家位置 | (1056.65, 130)，(−832.6, 255) |
| 700 / 715 / 730 / 750 | 首敌血量 | 55 / 45 / 37 / 32 |
| 同上 | 连击、怒气 | 1 / 3 / 4 / 5；96 / 281 / 366 / 446 |
| 1350 / 1770 | 失败页、重试 | 根帧 6，重新出场时血量 100 |
| 2730 / 2880 | 结局、重新开始 | 根帧 5 → 3，入场镜头 x = 2122.1 |

- 第一组 28 帧（3840×2160，16:9 宽屏）平均 RGB 绝对误差 **3.150/255**。前 1000 帧通过菜单与按键回放；之后直接触发敌人倒地、玩家死亡和结局淡出，用于检查失败、重试和结局。并非 28 帧像素相同。
- `waves.as` 和 `tests.cpp` 另走原滚屏、生成、击倒及 Boss 死亡回调，主动移位和清敌；`waves.as` 等待结局符号 `end` 到达与原生测试相同的定格帧（第 119 帧）后再取最后一帧。检查点 0–10 的击杀目标两端均为 `1,4,3,4,4,4,3,2,6,4,3`，采样时敌人数也一致，最终进入根帧 5。该组 12 帧（3840×2160）RGB 平均绝对误差 **17.541/255**；第 1、9 个检查点镜头 x 分别相差 42.0、225.15，其余检查点相差 2–4（均为未作平移补偿的随机差异）。

**已知差异**：Flash 与 C++ 的随机序列不同，敌人速度、外观、追击、碰撞和后续镜头会分叉；矢量预栅格化、混合边缘、mip 最近层选择、低画质采样、设备字体也有差异。宽屏两侧属于扩展区域：云层背景用镜像补齐、菜单/广告/过场/结局两侧用边缘列延伸，世界背景图层在原 640 边界外可能出现柔和的图层边界，镜头在关卡左右尽头仍按 640 安全区限位。原片未嵌入动态字体字形，数字使用 Arial Bold 替代（包括原 `synjDigi` 计分牌），现按 12 倍源分辨率生成。声音不是无损复刻，流式声音按起始帧触发，未校验逐采样同步；旧推广链接不启动浏览器。尚未验证所有出招、碰撞和随机分支的逐帧等价性。

## 从 SWF 重新生成（可选）

在仓库根目录，使用空工作目录，FFDec 26.6.0、Java、FFmpeg、Windows Arial Bold 字体和 Python 的 `esprima`、`Pillow`、`resvg-py`。两份生成器必须对同一批脚本依次运行，以保证事件编号一致。`assets.py` 会让形状/文字/形变采样保持 `-zoom 21` 导出、动态数字按 12 倍源分辨率生成。下列命令会覆盖本目录的生成文件。

```powershell
$src = 'examples/hitmans_gpt63'
$swf = "$src/hitmans.swf"
$work = 'build/hit-export'
New-Item -ItemType Directory -Force $work | Out-Null
java '-Djava.awt.headless=true' -jar $jar -swf2xml $swf "$work/hit.xml"
java '-Djava.awt.headless=true' -jar $jar -export script,sound,image $work $swf
java '-Djava.awt.headless=true' -jar $jar -format 'shape:png' -zoom 21 -export shape "$work/hi" $swf
java '-Djava.awt.headless=true' -jar $jar -format 'text:svg,morphshape:svg' -export text,morphshape "$work/svg" $swf
python "$src/tools/translate.py" $work
python "$src/tools/assets.py" $work
```

`assets.py` 会优先读取 `$work/hi95/shapes/` 中与 `hud_hires` 集合（HUD 名称、头像、血条等 160 个低密度条目）同 id 的 PNG 并按 `scale=95` 写入 `art.bin`；该目录可用 `-format shape:png -zoom 95 -selectid <ids> -export shape "$work/hi95" $swf` 单独导出，缺失时自动回退到 `hi/shapes` 的 21× 版本。
