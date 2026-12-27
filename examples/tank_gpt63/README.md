# 经典坦克 · xx12 原生版

源文件是本目录的 `tank.swf`（Flash 8 / AS2，320×240，30 帧/秒）。游戏由 C++ 驱动，运行只需要生成的程序和旁边的 `assets/`，不启动播放器、不解析 SWF。窗口默认 960×720，等比缩放。

## 构建和操作

在仓库根目录的 x64 Visual Studio 开发者终端执行，依赖与根 README 相同：

```powershell
cmake -S examples/tank_gpt63 -B build/tank-native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/tank-native --target tank_gpt63 tank_tests
build/tank-native/tank_tests.exe
build/tank-native/tank_gpt63.exe
```

也可用仓库根 CMake 工程的 `tank_gpt63`、`tank_tests` 目标。编译后自动复制图集和 13 个 24 kbps Opus 音效。

窗口采用 16:9 设计画布（480×270），战场保持原比例并在左侧留出空间。片头、主菜单、操作说明页和战斗仪表栏全部由代码实时绘制（SDF 圆角矩形 + 运行时字形），没有烘焙低清位图，窗口缩放或放大到 4K 依然清晰。片头展示到提示后会停住，必须鼠标点击或按键才进入菜单；操作说明页为 480×270 中文面板，同时列出键盘与手柄键位。回放模式仍按固定脚本自动推进。

正常游戏按 **120 Hz** 固定步长更新。渲染默认不限帧、关闭垂直同步，HDR 为 `Auto`。切换垂直同步和渲染限帧不会改变游戏速度。每次显示按实际经过时间执行零到多次逻辑更新，只绘制最新状态；长时间挂起后最多补算一秒。坦克移动、子弹、碰撞和拾取每步计算，动画、AI 决策和原版计时器保持 30 Hz 节奏。`--replay` 是原播放器对照模式，使用 SDR 输出，仍按原始 30 Hz 步长逐帧执行。

| 玩家 | 上 / 下 / 左 / 右 | 开火 |
| --- | --- | --- |
| 1P | W / S / A / D | J 或空格 |
| 2P | ↑ / ↓ / ← / → | 小键盘 0 或回车（主键盘、小键盘均可） |

`P` 暂停或继续。双人时，一方耗尽生命且另一方还有至少两条命，按 `B` 借命。按住 `Ctrl` 拾取道具只增加库存并计分；原脚本没有取用库存的按键。战斗中（含关卡开场）按 `Esc` 会先暂停游戏并弹出退出确认框，默认选中“否”：选“否”或再按 `Esc` 回到游戏，选“是”才退出；在菜单、说明页等非战斗界面按 `Esc` 直接退出原生窗口。敌方坦克出生前会在对应出生列顶部显示 2 秒预警（闪烁的“!”徽标与倒计时条），预警结束后坦克才入场；`--replay` 对照模式保留原版无预警的出生节奏。

支持两只手柄。双人模式按识别顺序分配 1P、2P，拔掉一只后另一只保留原位置，新接入的手柄填补空位。只有一只时可用手柄控制 1P、方向键和回车控制 2P。单人模式任一手柄都可操作。

- 菜单：键盘 `W` / `S` 或 ↑ / ↓ 选择、`Enter` / 空格确认；手柄十字键或左摇杆上下选择，A / Start 确认、跳过片头或通关画面；说明页按 `Enter`、手柄 B 或点击返回菜单。
- 战斗：十字键或左摇杆移动，A / X 开火，Start 暂停或继续，Y 借命，按住 LB 存自己的拾取道具。
- 退出确认框：键盘 `A` / `D` 或 ← / → 选择、`Enter` / 空格确认、`Esc` 取消；手柄十字键或左摇杆选择，A 确认，B 取消；也可直接用鼠标点击“否”或“是”。
- `F7` 切换 VSync，`F8` 截图，`F9` 显示或隐藏帧率、实际 HDR、VSync 和限帧状态，`F10` 开关 120 FPS 限帧，`F11` 切换 HDR。

战斗左栏显示关卡、尚未出场的敌军数量、基地状态、双方生命与得分，右栏列出全部战斗键位。单人模式下 2P 数值显示为短横线。这些界面不依赖图片：`main.cpp` 按当前窗口物理分辨率用 SDF 圆角矩形绘制面板、按键与分隔线，文字使用引擎的系统字形（`FillSystemFont`，192 px 基准，白名单为界面用到的字符，基准大小远高于默认 128 px），主菜单会实时高亮当前选择项。`assets/` 只保留原播放器渲染的像素图集 `tank.png`（战场、坦克、片头/过关结算等原版画面）和音效。

## 实现与原作对应关系

- `game.cpp`：根时间轴和 `CGLOBAL`，包括菜单、关卡幕布、暂停、失败、结算、双人奖励、通关和本次运行的最高分。`levels.h` 来自 `loadlevel` 两组字面量：35 张 26×26 地图循环两次，前 35 关按原表出兵，36–70 关随机选敌型。每关只使用 20 辆敌人。
- `combat.cpp`：`CGAME`、`Sprite` 和 `Map` 的移动、生成、开火、碰撞、地形、六种道具和计时。保留 8 像素格坐标与偏移量、转弯对齐、按敌人再玩家的子弹顺序、暂停期间仍推进的爆炸和修墙。基地图像与碰撞格分开。双人失败后直接开单人，旧 2P 图像仍可能留在地图上，但不参与操作；原播放器回放第 482 帧也如此。
- `main.cpp`：xx12 窗口、输入、声音、固定步长和 DX12 批量绘制。`Update()` 构建可绘制数据（包括代码绘制的界面形状与文本缓存），`Draw()` 只提交。菜单、操作说明与战斗仪表栏由 SDF 圆角矩形和 `BMText` 绘制；`atlas.h` 和 `assets/tank.png` 来自原播放器渲染的符号、动画帧、按钮状态和字形，仅用于原版像素画面；战场按当前地图和实体实时组装。

## 复核播放器对照

原文件 SHA-256：`3AA618A3B4CC20E271D79FB47327FF9457B12529E3AF071C9FB9A13BDF7FD561`。本次使用 Adobe Flash Player 32.0.0.465 和 JPEXS FFDec 26.6.0。以下步骤**仅用于复核或重新生成资源**，需要 Python 3、Pillow、Java 和 FFDec。示例假设 FFDec 的 `ffdec.jar` 及其依赖在 `build/tankwork/`，Java 在 PATH 中，也可传 `--java`。

```powershell
$tools = 'examples/tank_gpt63/tools'
$work = 'build/tankwork'
python "$tools/reference.py" play "$work/reference" --player 'D:\Softs\flashplayer.exe' --ffdec "$work/ffdec.jar"
python examples/zookeeper_ds/tools/run_hidden.py 35 "$work/native.log" build/tank-native/tank_gpt63.exe --replay "$work/final"
build/tank-native/tank_tests.exe "$work/final/states.csv"
python "$tools/compare.py" "$work/reference" "$work/final"
```

`reference.py` 在输出目录制作临时副本，替换根时间轴第 2 帧的驱动脚本，保留原游戏类。播放器在隐藏 Win32 桌面运行，`BitmapData.draw` 的结果通过本机回环地址送回工具。原生版用 DX12 后缓冲回读，不截取用户桌面。若系统规定最小窗口宽度超过 320，只裁去左右黑边，不重采样。`diff_frame*.png` 为通道差放大 4 倍的差异图。

`tools/play.as` 与 `replay.h` 同步按键、菜单释放事件和随机数。前 490 帧从片头进入双人局，移动、开火、暂停、摧毁基地、打开说明并重开单人。第 491 帧直接载入第 70 关，第 540 帧设置关末计时、分数和击杀数，随后由原逻辑处理统计、奖励、通关和最高分。第 1390 帧重新开局，用指定的随机值触发敌人转向与射击，第 1508 帧击毁一辆敌坦克。正式游戏不用这些输入或固定随机数。

本机实测：1,800 帧的 24 列记录（含帧号、场景、计时、1P、首敌、首枚子弹和分数等）与 56 次音效触发的名称、顺序和所在帧一致。58 张画面中 27 张逐像素相同；4,454,400 个像素中 3,771 个有差异，25 个像素的最大通道差超过 8，峰值 48。差异主要在透明边缘、爆炸和叠色处。音频比对的是事件而非有损转码后的波形。`tank_tests` 另检查 70 关载入和模拟、碰撞、复活、道具、计分与结局。这不是连续打通 70 关，也不能证明所有随机路径和每个像素完全一致。

## 从 SWF 重建资源

另需 PATH 中的 FFmpeg（含 libopus）。沿用上面的 `$tools`、`$work`，在仓库根目录执行：

```powershell
java '-Djava.awt.headless=true' -jar "$work/ffdec.jar" -export script,sound "$work/export" examples/tank_gpt63/tank.swf
python "$tools/data.py" "$work/export"
foreach ($mode in 'art','hover','down') {
    python "$tools/reference.py" $mode "$work/$mode" --ffdec "$work/ffdec.jar" --player 'D:\Softs\flashplayer.exe'
}
python "$tools/pack.py" $work
cmake --build build/tank-native --target tank_gpt63 tank_tests
```

`hover` 和 `down` 只在临时副本中切换 `DefineButton2` 的默认显示状态，不移动系统鼠标。Flash 的设备字体受本机字体及抗锯齿设置影响，重新采集时应让图集和参考回放使用相同环境。
