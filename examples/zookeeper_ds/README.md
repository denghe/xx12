# zookeeper_ds (xx12 example)

C++23 / DirectX 12 重制版 Flash 游戏 **ZOO KEEPER**（ROBOT Communication Inc., 2002；原始文件 `zookeeper.swf`，350×360 舞台，15 FPS）。

## 运行

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # 需在 MSVC 开发者环境中执行
cmake --build build --target zookeeper_ds
.\build\examples\zookeeper_ds\zookeeper_ds.exe
```

- 窗口 700×720（350×360 逻辑分辨率 ×2），资源在 `examples/zookeeper_ds/assets/`，运行时按以下顺序查找：当前目录 `assets/`、可执行文件附近、编译期写入的源码目录。
- 首次进入为 ROBOT 开场 → 标题画面（GAME START / HOW TO PLAY? / STORY / HI-SCORE / CREDIT）。

## 操作

- **游戏内**：点击一个动物方块（出现黄角与高亮），再点击上下左右相邻方块交换；成三连（横/竖）即消除、得分并连锁下落；无解时自动重排。
- **特殊面板**：粉色滚动图标格，点击后按当时停下的动物炸掉全场该动物并计分。
- **HUD**：左上分数、等级；右上 8 种动物的收集进度（灰色 = 未达标，彩色 = 已达标）与升级所需数量；底部时间条（≤15% 变红闪烁并报警）；右下 音效开关 / PAUSE / QUIT。
- **升级**：所有动物进度达标后自动升级（LEVEL UP!! → LEVEL n 过场 → 新棋盘），最高 10 级后所需数量变为 ∞（无尽模式）。
- **计时归零**：方块震动、飞散，进入老板训话结算画面（按等级随机 30 句日语台词之一），可 RETRY / SUBMIT SCORE / TITLE。
- **键盘** 操作包括 `Esc` 返回、暂停或退出标题画面，`F7` 开关垂直同步，`F8` 截图，`F9` 显示或隐藏渲染状态，`F10` 开关 120 FPS 限帧，`F11` 切换 HDR，`Ctrl+Shift+Tab` 打开或关闭控制台。

## 与 Flash 原版的对应关系

- 游戏逻辑逐帧移植自 SWF 时间轴和 ActionScript（主时间轴约 239 帧、15 FPS）：所有状态以 15 FPS tick 推进（`ZooScene::Tick`），包括下落 / 平移 / 消失动画、连锁得分公式、升级与 "no more move" 判定、炸弹、暂停、退出幕布、结算等。
- 计时条逻辑按原 timer clip 脚本实现：`xwidth` 0..100，`ftime = (55 - level*5) 秒` 线性消耗，消除时 `timeup = 消去数 × 连锁数` 回复。
- 画面素材由 SWF 原角色导出（FFDec：shape / bitmap / sprite / button / frame / sound），按原放置矩阵与包围盒坐标在 C++ 中用 `Shader_Quad` 绘制；HUD 数字（分数 / 等级 / 结算大数字）用原 SWF 内嵌像素字体 `Onesize` 预渲染为位图图集。
- 结算台词文本（30 句，乱码风险已规避）与 HI-SCORE 面板使用引擎内建系统字体（`sysFontChars`）。
- 原版 HI-SCORE / SUBMIT SCORE 依赖外部 JavaScript 高分榜，这里替换为本地榜单（Top 10，保存在当前目录 `zookeeper_highscores.txt`）。
- CREDIT 页的官网链接按钮仍会用系统浏览器打开 `http://kiteretsu.robot.co.jp/`。

## 目录结构

| 文件 | 说明 |
|---|---|
| `main.cpp` / `game.h` / `game.cpp` | 入口、命令行参数、`GameBaseEx` 场景管理 |
| `zoo_scene.h` / `zoo_scene.cpp` | 场景状态机、棋盘逻辑、动画 tick、输入、计时、高分榜、自动化调试 |
| `zoo_draw.cpp` | 各界面绘制（标题、翻页、故事、游戏盘面、HUD、暂停、结算、过场） |
| `zoo_assets.h` / `zoo_assets.cpp` | 贴图与 Opus 音效加载（206 张 PNG、31 个 24 kbps Opus） |
| `zoo_text.cpp` | 结算台词表与系统字体字符集（`BuildZooFontChars`） |
| `assets/img`, `assets/snd` | 导出后的运行资源 |
| `tools/build_assets.py` | 从 FFDec 导出目录生成 `assets/`（复制裁剪图、生成 tints/数字图集、ffmpeg 裁静音并编码 24 kbps Opus） |
| `tools/run_hidden.py` | 在隔离的隐藏 Win32 桌面上运行 GUI 进行冒烟/截图验证 |

## 资源重建（可选）

1. 用 JPEXS FFDec 导出原 SWF：`-export image,shape,sprite,button,frame,sound,font,script`（建议 `-charset Shift_JIS`）。
2. `python tools/build_assets.py <ffdec导出目录> assets`（需要 Pillow、numpy、带 libopus 的 ffmpeg）。

## 调试 / 自动化参数

- `--state <name>` 直接进入指定界面/状态：`opening`、`title`、`howto1`、`howto2`、`story[:phase]`、`credit`、`hiscore`、`lvupview[:level]`、`levelup[:level]`、`game[:score]`、`pause[:score]`、`bom`、`quit`、`shake`、`gameover[:score]`、`gameover_hi[:score]`。
- `--shot out.png [--shot-frame N | --shot-time S]` 抓取一帧后退出（`--sdr` 输出普通 PNG）；`--seconds N` 定时退出；`--hidden` 隐藏窗口。
- `--autoplay` 由脚本 AI 自动游玩（验证消除/连锁/炸弹/计时耗尽/重试）；`--tour` 自动巡览全部界面与暂停/退出流程。
- `--xwidth N` 覆盖初始时间条，`--board 111.../222...` 覆盖初始棋盘，`--mouse x,y` 虚拟光标，`--seed N` 固定随机数。
