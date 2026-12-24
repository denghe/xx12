# Kingdom Rush 1.2.141 — xx12 C++ 翻写

把 `kingdom-rush-12141.swf`（Kingdom Rush 1.2.141，700×600 / 30fps）的玩法与内容用
C++23 + xx12 引擎重写。所有关卡、波次、敌人、塔、价格、法术数值都来自对 SWF 的反编译结果，
没有手填或估算的数字。

## 数据来源

| 内容 | 来源 | 产物 |
|---|---|---|
| 关卡路径 / 出生点 / 出口 / 塔位 / 三模式波次 | SWF 里的 `Level` 类实例 | `tools/levels.json` → `src/data_levels.h` |
| 敌人 53 种、四类塔各等级与专精、士兵、法术 | `GameSettings` 类 | `tools/settings.json` → `src/data_stats.h` |
| 图集切分、帧标签、敌人姿态 | FFDec 精灵导出 + `FrameLabel` tag | `src/data_sprites.h`、`assets/sprites/*.png` |
| 地形 | 关卡位图 | `assets/levels/level1..19.png` |
| 音效 | SWF 音频流 | `assets/snd/*.opus`（24kbps Opus，符合 AGENTS.md） |

## 目录

```
kingdomrush_db/
├── main.cpp              # wWinMain + 命令行
├── src/game.h/.cpp       # 全部玩法、渲染、UI、存档
├── src/data_levels.h     # 19 关 × 3 模式（生成）
├── src/data_stats.h      # 敌人/塔/士兵数值（生成）
├── src/data_sprites.h    # 图集元数据（生成）
├── assets/sprites|levels|snd
├── tools/                # 反编译与生成脚本（FFDec 调用、提取、打包）
└── CMakeLists.txt        # add_subdirectory(../..) 链接 xx12::xx12
```

## 构建

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --target kingdomrush
```

`assets/` 会在 POST_BUILD 复制到可执行文件旁。

## 运行与调试参数

| 参数 | 作用 |
|---|---|
| `--level N` / `--mode N` | `--level` 从 1 开始（1..19），`--mode` 为 0/1/2（campaign/heroic/iron） |
| `--seconds N` | N 秒后自动退出（冒烟测试） |
| `--shot <path>` `--shotat N` | 第 N 秒用引擎异步回读截一张 PNG |
| `--auto` | 自动建造（测试用，按塔位轮流建弓/兵/法/工） |

## 操作

- 左键点空塔位 → 弹出建造菜单；四个方向键选择弓/兵/法/工
- 点已有塔 → 升级 / 专精 / 出售（返还 60% 投入）
- 底部三个法术：火球、增援、闪电；先点法术再点落点
- `Space` 暂停，`Esc` 返回关卡选择，`F9` 引擎自带截图

## 已实现

- 19 关 × 3 模式（campaign / heroic / iron）、星级与存档 `kr_save.txt`
- 折线路径移动（每关多组多变异路径）、node≥10 才可被锁定、逃脱扣血并给金币
- 波次：按 spawn 顺序推进、`interval` 出怪、`intervalNext` 等待、`interval=0` 连锁、`aux` 交替、提前召唤奖励
- 四类塔三级 + 8 个专精的数值、造价、射程、图集；目标选择按路径进度最靠前者
- 物理/魔法护甲、爆炸半甲、闪避、减速、中毒、燃烧
- 兵营 3 人小队、集合点、阻挡、互殴、阵亡重生、增援
- 法术：火球（12s）、增援（10s）、闪电（18s）
- HUD、建造径向菜单、胜负结算、关卡选择菜单

## 与原版的差距（未完成 / 已知差异）

- **英雄系统未实现**：原版 12 个英雄、英雄技能与升级未移植。
- **专精主动技部分实现**：法师 2 级小范围爆发已实现；游侠毒箭、火枪狙击、工程师地雷、
  Tesla 连锁闪电、圣骑士神圣打击、野蛮人飞斧等专精技能尚未补齐。
- **敌人动画**：FFDec 导出的敌人精灵帧除首帧外普遍带有运行时才隐藏的准星/光效叠加，
  当前统一使用首帧静态图 + 程序化浮动/受击缩放，没有逐帧动画。
- **UI 细节**：原版菜单是世界地图 + 云层动画，当前用关卡地形图 + 节点；部分原版图标/字体排版未逐一还原。
- **音效**：只挑取了代表性音效与环境音乐，未逐关配置全部语音/音效触发点。

## 验证方式（不弹窗）

GUI 冒烟测试全部在 `CreateDesktop` 出来的独立 Win32 桌面上运行，不抢焦点、不动鼠标：

```powershell
powershell -File tools/run_hidden.ps1 -Exe build\Release\kingdomrush.exe `
    -Arguments "--level 0 --mode 0 --auto --seconds 30 --shot shot.png --shotat 26" `
    -WorkDir build\Release -WaitSeconds 34
```

截帧走引擎的异步回读（`RequestAsyncCapture` → `DX12ReadbackOutput`），必须在 `ShaderEnd()`
之后触发；在 `Draw()` 内同步调用 `CaptureBackbuffer` 只能拿到清屏色。

## 与原版的逐项对照

数值核对表、画面/交互差距清单与复现命令见 [COMPARE.md](COMPARE.md)；原版真机参考帧在 tools/capshell/ref/。

