# CPU Snake

按 `terra_star_ship` 的示例结构移植。棋盘、移动、碰撞、成长、蜕皮、落果和回退都在 [simulation.cpp](simulation.cpp) 中执行。`snake_tests` 只编译模拟和测试代码，无需创建窗口或初始化显卡。

## 构建和运行

在 xx12 根目录执行：

```powershell
cmake -S . -B build -DXX12_BUILD_EXAMPLES=ON
cmake --build build --config Release --target snake snake_tests -j 8
.\build\examples\snake\Release\snake_tests.exe
.\build\examples\snake\Release\snake.exe
```

也可以使用 `cmake -S examples/snake -B build/snake-standalone` 单独配置。图片、图标、19 个音效和 24 首背景音乐均嵌入程序。音频由原项目的合成代码导出并编码为 24 kbps Opus。

## 操作

| 按键 | 功能 |
| --- | --- |
| 方向键 / WASD | 开始、转向或从静止画面继续。普通模式自动前进，最多缓存 14 次转向。 |
| 空格 | 开始、暂停、继续、失败后重试或进入下一关。 |
| Tab | 切换安全模式。点按走一格，按住连续走，松开停下，碰到障碍会停在原处。 |
| Q / E / 退格 | 回退一步，长按连续回退。回退后停在棋盘上，保留本次运行的最高分和安全模式。 |
| Esc | 打开或收起菜单。收起后按空格或方向键继续。菜单内用上下选择、左右调速、回车确认。 |
| F / M / P | 切换全屏、切换静音、截图。 |

可点击底栏按键。手柄用十字键或左摇杆控制方向，B 或 Start 开始或打开菜单，X 暂停，A 回退或确认，Y 切换全屏，Back 截图。

## 规则和验证

- 棋盘为 33 × 17，初始长度 5，首关默认每格 300 毫秒。直行五格即可吃到第一颗白苹果。
- 每成功走五格，各树检查移动前半径三格的正方形区域。附近已有红苹果的树跳过本轮。移动结算后，先按树的顺序落果，再补进食奖励；每吃三颗白苹果额外补一次。落到已有苹果上会升一级，红色封顶。白、绿、蓝、紫、橙、红分别值 1、2、4、8、16、32 分。
- 长度第一次达到 10 时蜕皮，保留头部五节。之后每次目标长度增加 2。新蛇皮在蜕皮当步不会被落果覆盖；再走 20 步后，从下一步开始由尾部逐节变成可吃的白色蛇皮。吃蛇皮得 1 分，不计入白苹果奖励。
- 前六关分别需要蜕皮 2 至 7 次。过关保留得分，每关增加一棵树，第七关为无尽模式。当前关最多回退 1000 步，回退会一并恢复随机种子。
- 游戏进度自动保存到 `%LOCALAPPDATA%\xx12\snake\progress.mdb`。启动时会优先恢复移植版自己的进度；该文件为空时，会只读导入 `%LOCALAPPDATA%\PureGpuSnakeResLang\progress.mdb` 中的原版进度，导入后两边独立保存。原版的双检查点、1001 个环形历史槽、校验和、旧版本记录及 `.bin` 历史格式均可读取。准备、暂停、失败、过关、失焦、回退、重新开始和退出都会保存，恢复活动或冻结中的棋局时会先打开暂停菜单。
- 语言和四个滑块、静音状态保存到 `%LOCALAPPDATA%\xx12\snake.ini`。首次启动会尝试读取原版 `settings.ini`，已有 xx12 设置优先。普通 `--capture` 不读取或写入进度；需要检查存档画面时使用 `--resume-capture`。
- 草地使用原版六套 Spine 3.8 植物资源，按关卡缩放散布并处理根部排序、棋盘裁剪和植物遮挡。原版光照和距离场效果仍未接入，当前渲染使用 xx12 的精灵缓存和 SDR 颜色映射。
- `snake_tests` 检查固定种子的树和落果位置、连续转向、安全阻挡、回退重放、苹果升级、蜕皮、关卡切换、自动存档、原版进度导入、分支保存、历史环绕和损坏检查点恢复。运行 `snake.exe --seconds 1 --capture ready.png` 可静音运行并将退出前的画面保存为 PNG。

[scene_play.cpp](scene_play.cpp) 处理输入、音效和自动保存，[progress.cpp](progress.cpp) 负责原版兼容的 LMDB 进度，[grass.cpp](grass.cpp) 负责 Spine 植物，[view.cpp](view.cpp) 用 xx12 精灵和文字绘制棋盘及中英文界面。
