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

鼠标点菜单选择单人、双人或说明。片头点击跳到第 20 帧，通关动画停住后点击继续。

| 玩家 | 上 / 下 / 左 / 右 | 开火 |
| --- | --- | --- |
| 1P | I / K / J / L | 主键盘 0 |
| 2P | W / S / A / D | 主键盘 1 |

`P` 暂停或继续。双人时，一方耗尽生命且另一方还有至少两条命，按 `B` 借命。按住 `Ctrl` 拾取道具只增加库存并计分；原脚本没有取用库存的按键。`Esc` 退出原生窗口。

## 实现与原作对应关系

- `game.cpp`：根时间轴和 `CGLOBAL`，包括菜单、关卡幕布、暂停、失败、结算、双人奖励、通关和本次运行的最高分。`levels.h` 来自 `loadlevel` 两组字面量：35 张 26×26 地图循环两次，前 35 关按原表出兵，36–70 关随机选敌型。每关只使用 20 辆敌人。
- `combat.cpp`：`CGAME`、`Sprite` 和 `Map` 的移动、生成、开火、碰撞、地形、六种道具和计时。保留 8 像素格坐标与偏移量、转弯对齐、按敌人再玩家的子弹顺序、暂停期间仍推进的爆炸和修墙。基地图像与碰撞格分开。双人失败后直接开单人，旧 2P 图像仍可能留在地图上，但不参与操作；原播放器回放第 482 帧也如此。
- `main.cpp`：xx12 窗口、输入、声音、固定步长和 DX12 批量绘制。`Update()` 构建可绘制数据，`Draw()` 只提交。`atlas.h` 和 `assets/tank.png` 来自原播放器渲染的符号、动画帧、按钮状态和字形；战场按当前地图和实体实时组装。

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
