# 交接说明（HANDOFF）— Kingdom Rush 1.2.141 的 C++ 翻写

> 面向接手的 AI/人。本文描述**当前真实状态**（2026-12-24 本轮已推进），包含构建方式、数据来源、
> 已经逐像素验收的部分、已知缺陷与踩坑。`README.md` 是项目早期写的，个别参数已过时，以本文与 `COMPARE.md` 为准。
> 最新一轮过程记录见 `COMPARE.md` 第 **18–23** 节（第 12–17 节是上一轮记录）。
> **接手第一注意**：大百科/解锁暂停弹窗（`COMPARE.md §25`）已接入并逐像素验收；**18/18 专精主动技全部接线**（`§26` 六项、`§27` 十一项、`§28` 元素召唤），专精投射物/Tesla 闪电弧（`§28.2`）与敌人状态叠加层（中毒/灼烧/猎网/电击/圣击/狙击准星，`§29`）已回接。
> Paladin 治疗已补测拿到运行证据（`COMPARE.md §30`）。**英雄系统前两步已完成**：§31 Gerald 按关卡出生点部署/点选移动/参战；§32 经验与升级（`masterXp` 阈值、`heroGeneral` 10 级成长、`lvlUp` 帧 30..55 动画、升级回满血），冒烟通过（`hero_levelup_trace.txt` + `hero_levelup_frame.png`：`hero level up lvl=2 xp=320 hp=420 regen=105 armor=30 dmg=12..20`）。
> §33 Gerald 两个技能已接：**勇气 Courage**（2/5/8 级解锁，≥2 名近战士兵在 180×126 内触发，回血 15%+护甲/攻击增益 6s）已冒烟（`hero_courage_trace.txt` + `hero_courage_frame.png`）；**格挡反击 Block Counter**（4/7/10 级解锁）已用新增 dev 参数 `--hero-level 4` 冒烟验证（`COMPARE.md §34`：`hero block lv=1 chance=20 hit=2 xp=292` → `hero block counter lv=1 pct=100 dmg=2`，截图 `hero_block_frame.png`）。
> §35 英雄头像 HUD 已接（`HeroPortrait` 图集 9 帧 52×60：血条/经验条/等级数字/选中/悬停/重生遮罩；点头像=选英雄），冒烟通过（`hero_portrait_trace.txt` + `hero_portrait_frame.png`）。
> 下一步按 §11 做其余 8 个英雄图集与本体、英雄阵亡/重生实跑、HeroRoom 菜单，或菜单层与剩余通知弹窗。

---

## 0. 一句话状态

`kingdom-rush-12141.swf`（700×600 / 30fps，Kingdom Rush 1.2.141）的**核心玩法可玩**（19 关 × 3 模式、波次、敌人、
四类塔三级 + 8 专精数值、兵营士兵、三法术、HUD、建塔菜单、胜负、存档），数值与美术来自 SWF 反编译产物。
本轮完成了 **P0 三项美术/交互对齐**（法术钮四态、教程面板全套状态/出入场/PauseLayer 压暗与关卡暂停、
二层通知卡 hover/退场动画与音效）、**P1-4 敌人逐帧播放修正与尸体生命周期**、**P2-11 HUD 字体步进标定**、
以及 `SignNewPower`(382) 气泡牌。图集、区间表全部由 SWF 标签/AS 源码/原版真机帧配准生成。
  大百科/解锁暂停弹窗（`sendPauseNotification` 模态弹窗：Goblin / Reinf / Fireball / Tip）**本轮已接入 C++**：
  PauseModal 状态机（IN/ENABLED/OUT、PauseLayer 压暗、`butClose` 悬停/按下补丁、`close()` 严格 ①音效→②onExit→③OUT 顺序），
  法术解锁改由弹窗 `onExit` 触发并生成 `SignNewPower`，二层卡点卡开弹窗/关弹窗 `closeSelected()`，英雄/铁人开局弹 `TipChallenges`；
  顺带按源码修正 `SignBuildHere` 生命周期（教程关闭创建、首座塔建成移除）。详见 `COMPARE.md §25`。
  另新增**专精主动技系统**（`src/data_specials.h` 由 `tools/gen_specials.py` 生成；径向菜单可购买/升级技能；已接线游侠毒箭+荆棘、火枪狙击+霰射、Tesla 连锁+超载；dev 参数 `--cash N` / `--trace <file>`），详见 `COMPARE.md §26`。

**仍未实现**：英雄系统其余部分（仅 Gerald 可部署、1 级、无头像/升级/技能/英雄房间，其余 8 个英雄未打包图集）、百科/升级/成就/设置/存档槽菜单层、敌人 debuff/特效叠加层动画；
其余通知（`NotificationEnemyFatOrc` / `TipArmor` / `TipRallyPoint` / `GameSettings.NOTIFICATION_*` 字面量）尚未接入。

---

## 1. 硬约束（违反即返工）

1. **绝不弹窗**。任何 GUI 程序（游戏、Flash 播放器、截图工具）都必须跑在 `CreateDesktopW` 出来的隐藏桌面上；
   不抢焦点、不移动鼠标、不截前台桌面。本工程 exe 入口：`tools/run_hidden.ps1`。
2. **抓帧必须带 `--sdr`**。引擎 `DXOutputMode::Auto` 在 HDR 显示器上建 scRGB 交换链，回读未做映射，整帧发灰。
3. **数值/美术禁止猜测**。常量、坐标、尺寸都要能指到 `.as` 源码、SWF 标签或 FFDec/真机配准结果。
4. 文件操作只在 `C:\Codes\xx12` 内（原版注入工具链自身的 `C:\Soft\kr_live`、`C:\Soft\kr_clips` 除外，沿用原流程）。
   构建输出不要用 `Select-Object -First N` 截断（会提前杀掉 msbuild）。不要未获许可执行 git 提交。

---

## 2. 环境与外部依赖

| 项 | 路径 / 说明 |
|---|---|
| 引擎根 | `C:\Codes\xx12`（C++23 + DX12，`xx12::xx12`） |
| 本项目 | `C:\Codes\xx12\examples\kingdomrush_db` |
| 原始 SWF | `examples\kingdomrush_db\kingdom-rush-12141.swf` |
| 全量反编译产物 | `C:\Soft\krdb_export`（994 个 `scripts/*.as`、images、`sounds`（`.flv` 音频）、`symbolClass/symbols.csv`） |
| FFDec CLI | `C:\Soft\tools\ffdec\ffdec-cli.jar` + JRE `C:\Soft\tools\jre\jdk-21.0.13.1+2-jre\bin\java.exe` |
| Flash 播放器 | `C:\Soft\flashplayer_32_sa_32.0.0.465.exe` |
| 注入版 SWF | `C:\Soft\kr_live\game.swf`（**已重编包含 `pressc`/`hoverc`/`evp`/`mkpowersign` 新指令**；改前的备份在 `game_pre_pressc_backup.swf`） |
| Shell | **在 Git Bash 里 `pwsh` 不在 PATH**；用 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File ...`（Windows PowerShell 5.1 完全够用） |
| Python | `C:\Users\xx\AppData\Local\Python\pythoncore-3.14-64\python.exe`（PIL + numpy；**无 cv2/scipy**） |
| ffmpeg | `C:\Softs\ffmpeg\ffmpeg.exe`（支持 `libopus`） |

> Windows 上 Python `open(...)` 默认编码是 **GBK**，读写源码/含 `§` 的文本必须显式写 `encoding='utf-8'`。
> PowerShell 5.1 读 `.ps1` 按 ANSI 解码，`.ps1` 里不要直接写 `§`（用 `[char]0xA7`）。

---

## 3. 工程结构与构建

- `main.cpp`：`wWinMain` + 命令行解析（新增 `--hover x,y`、`--press` dev 测试参数）。
- `src/game.h` / `src/game.cpp`：全部运行时数据、玩法、渲染、UI、存档（单文件，未拆分）。
- `src/data_levels.h` / `src/data_stats.h`：关卡与敌人/塔数值（生成物，重跑生成脚本会覆盖手工条目）。
- `src/data_sprites.h`：`kSpriteSheets` 图集定义（`SpriteSheetDef` 第 7 字段是 **`anchorY`**，第 8 字段 `anchorX` 默认 `0.5`，
  `anchor` 指在 cell 内的注册点比例 `(0..1)`）。文件里另有旧标签表和 `kEnemyPoses`（其中 `kEnemyPoses` **无代码引用且部分值过时**，别拿它当区间依据）。
- `src/data_specials.h`：专精主动技参数表（`tools/gen_specials.py` 从 `tools/settings.json` 生成；18 项，全部已接线）。
- `src/data_clips.h`：敌人 `ClipSet`（walking/walkingUp/walkingDown/fighting/dead/idle 各 `{start,count,loop}` + `deadTime`），
  由 `tools/gen_enemy_clips.py` 生成。
- `src/data_font.h`：4 套 SWF 内嵌字体的字模图集。
- `assets/sprites/*.png`、`assets/levels/*.png`、`assets/snd/*.opus`（**全部 Opus，目标码率 24 kbps**，符合 AGENTS.md）。
  新增音效：`notifOpen.opus`(116)、`notifClose.opus`(117)、`notifOver.opus`(115)、`notifPopup.opus`(113)、`mouseOver.opus`(209)。

构建（增量）：

```bash
cd /c/Codes/xx12/examples/kingdomrush_db
cmake --build build --config Release > build_log.txt 2>&1
grep -E " error |kingdomrush.vcxproj ->" build_log.txt
```

`assets/` 由 POST_BUILD 复制到 `build\Release\assets\`（改了 `assets` 后增量构建会自动拷贝）。

---

## 4. 数据管线（本轮新增/确认）

| 产物 | 生成脚本 | 说明 |
|---|---|---|
| 法术钮 36 帧图集 `PowerFireball.png`/`PowerReinforcement.png` | `tools/pack_power_buttons.py` | 6926/6915 全 36 帧 6×6 打包（`--from-dir` 可复用已导出目录）。**不要再跑旧的 2 帧打包覆盖它们** |
| 教程图集 `TutorialA/B.png`、`TutBtnNext/Skip/GotIt.png` | `tools/build_tutorial_assets.py` | 370 索引 0..43 按 `(127,52)` 裁 700×600 后 4 列打包；按钮子符号 270/276/281 的 over/press 2 帧。替代了旧 `TutorialP1/P2/P3` |
| 敌人 `src/data_clips.h` | `tools/gen_enemy_clips.py` | 从 SWF `FrameLabel` + 各 `<Class>.as` 的 `addFrameScript` 方法体（`gotoAndPlay` 循环 vs `stop()`）与 `deadTime` 计算区间和 `loop` |
| 敌人叠加层剥离 SWF | `tools/strip_enemy_effects.py` | 删除敌人 DefineSprite 里 11 种 `effect_*`/`debuff_*` 命名子剪辑的 PO/Remove 标签（本轮验证现有 53 张敌人图集本身已全部干净） |
| `SignNewPower.png` | `tools/pack_sign_new_power.py` | 382 的 9 帧横排（144×54/格） |
| 专精主动技表 `src/data_specials.h` | `tools/gen_specials.py` | 读取 `tools/settings.json` 的 archers/mages/engineers/soldiers 专精字段，生成 8 条分支 18 项技能（cost1/costNext/maxLevel/cd/p[0..5]，帧 @30Hz） |
| SWF 标签解析小工具 | `tools/swf_sprite_tags.py` | 注意 `DefineSprite` 体只有 `SpriteId UI16 + FrameCount UI16 + ControlTags`，**没有 RECT 头** |

**重生成警告**：`gen_cpp_data.py` 整体覆盖 `data_*.h`；`pack_enemy_atlases.py` 会按 `frames.json` 改敌人条目与 `data_clips.h`。
改手工条目优先用专用脚本或手改 `data_sprites.h`。

---

## 5. 原版静默试玩 / 抓帧系统（`tools/capshell`）

原理见 `tools/capshell/README.md`（已补最新指令说明）。跑法：

```bash
python tools/capshell/play.py C:/Soft/kr_live/runXX --game C:/Soft/kr_live/game.swf --direct \
  --steps "w8;press|but_play;w24;map;w3;go|1|0;w3;pressi|0.0.8.7.2;w1;cap|l1" --timeout 110 --idle 35
```

- `--steps` 中 `|` 代表空格，`w<秒>` 支持小数（如 `w1.2`），`--gap` 改命令写入间隔（默认 0.4s）。
- 常用指令：`cap` / `press <name>` / `pressi <a.b.c>` / `pressg <Class> <x> <y>` / `map` / `go <level 1起> <diff 0/1/2>` /
  `level <n> <d>` / `tree` / `tree2` / `stclick` / `stmove`。
- **本轮新增**（已在 `game.swf` 内）：
  - `pressc <类名子串>`：无视坐标按 `getQualifiedClassName` 子串找首个实例派发 DOWN/UP/CLICK（抓施法指针 `PowerPointer*` 必用，因为指针跟 OS 真实光标）。
  - `hoverc <类名子串>`：派发 `ROLL_OVER`。
  - `evp <MouseEvent常量名> <子索引路径>`：对指定子索引路径派发事件。常量名写 `ROLL_OVER`/`ROLL_OUT`/`MOUSE_DOWN`/`MOUSE_UP`/`CLICK`
    （内部映射成 `"rollOver"`/`"mouseDown"` 等真实串——直接构造 `"CLICK"` 大写串不会触发任何 AS 监听）。
  - `mkpowersign <x> <y>`：在 `Level1` 上直接生成 `SignNewPower` 气泡。
  - `sendnote <Name>`：按 `Level.sendPauseNotification` 原逻辑打开大百科/解锁弹窗（支持 PowerReinforcement / PowerFireball / TipChallenges / TipArmor / TipRallyPoint）。
    注意重编的 `Defense` 内 `flash.utils.getDefinitionByName` 字符串查类会抛 **#1065**，所以脚本里改用了直接 `new NotificationXxx(...)` 构造。
  - `evn <MouseEvent常量名> <instanceName>`：按实例名（如 `butClose`）深度优先找首个对象派发鼠标事件（不受弹窗子索引变化影响，很好用）。
- 实用路径备忘（战役第 1 关真机实测，但关卡/弹窗增减子节点后索引会变，跑之前先 `tree` 核对）：
  - `TutorialIntro` 在根下 `0.0.8.7`；其内部页 1/2 NEXT=`...1`、SKIP=`...2`，页 3 GotIt=`...1`（或 `butNext2` 原始路径见日志）。
  - 二层卡片容器常见 `0.0.8.0.0`，`notificationBase` 为 `...0`，`notificationClose` 为 `...1`（不可见但 `evp CLICK` 仍可触发它的监听）。
  - `MenuBottom` 下一波按钮常见 `0.0.8.5.1`（`_-2s`）。
- **性能/时间坑**：每次 `cap` 的 `krShot` 在 AS3 里做 42 万像素 RLE 编码会阻塞主线程约 0.5s，连续 `cap` 在真机时间线上隔得很开，
  抓不住 0.4s 入场动画的相邻帧；注入指令逐个核对 `xlog/*.txt` 里的 `ok` / `nog` / `noc` 日志。

---

## 6. 本项目的静默抓帧（自己的 exe）

推荐用 `powershell.exe` 调用（Git Bash 下 `pwsh` 不存在）：

```bash
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/run_hidden.ps1 build/Release/kingdomrush.exe \
  --hidden --sdr --native --level 1 --seconds 12 --click 3.0,265,485 --shot outname --shotat 6.5
```

- **`--shot` 一定要搭配 `--seconds`**，否则本轮实测拿不到预期退出/产物。`--shot <name>` 不补 `.png`，落在 `build/Release/`（子进程 cwd = exe 目录），事后转 PNG。
- `--shotat` 与 `--click t,x,y` 的 `t` 都是**进程全局 `time`**（含启动加载时间）。本轮加载变大后第 1 关教程约在全局 `t≈1.6~2.2s` 才进入 ENABLED：
  教程点击验证稳定时间点：SKIP 用 `t=3.0`（坐标 `(265,485)`，命中框已收紧为 `(174..360, 461..512)`），NEXT 用 `(450,485)`（P1）/`(450,440)`（P2），
  间隔 ≥1.2s（翻页动画 15 帧 = 0.5s，但点击落在 IN 未 ENABLED 窗口内会被忽略，与原版一致）。
- 新增 dev 参数：`--hover x,y`（覆盖内部鼠标位置用于 hover 截图，不动 OS 光标）、`--press`（保持左键按下态用于 press 截图）。
  其它参数：`--level`（1 起）、`--mode`（0/1/2）、`--auto`（自动开战+自动建塔）、`--nobuild`（配 `--auto` 只自动开战不建塔）、
  `--map`、`--panel N`、`--native`、`--hidden`、`--sdr`、`--seconds`、`--shot`、`--shotat`。
  本轮新增 dev 参数：`--cash N`（覆盖开局金币，测专精购买用）、`--trace <file>`（追加 `[levelTime] 事件` 文本日志，如 `buy poison lv=1 ...`、`sniper ... headshot=1`、`thorn ... rooted=2`、`shrapnel ... bombs=6`、`tesla chains=5/5`、`overcharge ... hits=2`、`healing lv=3 healed=1 hp=60`、`soldier low kind=2 hp=120/200`、`soldier kind=2 engages EnemyTrollSkater ...`）、`--burst prefix,t0,t1,...`（按进程时间连拍 `prefix_i`，用于抓短暂特效帧）、`--hero-level N`（1..10，直接以指定等级+对应技能等级部署英雄，验证高等级技能用）。

---

## 7. 已实现 / 已逐像素验收的部分

### 7.1 玩法（沿用上一轮 + 本轮修正）
- 19 关 × 3 模式；星级/进度 `kr_save.txt`；折线路径多变体；`node >= 10` 才可锁定（`active`）；波次 spawn/interval/aux/提前召唤奖励。
- 四类塔三级 + 8 专精数值、升级/出售（返还 60%）、护甲/魔抗/闪避/减速/中毒/燃烧、兵营士兵阻挡、增援与火球法术。
- **法术解锁时序**（本轮按源码改）：
  - 第 1 关战役 `power1/power2=false`：增援在第 3 波预通知 `"NotificationPowerReinforcement"`、火球在第 7 波预通知 `"NotificationPowerFireball"` 解锁
    （`StartWave` 按 `WaveDef.note1` 匹配，**未做大弹窗关闭后的 `onExit` 等待**）；开战后 `mode_->power1`（增援）/`mode_->power2`（火球）为真时（英雄/铁人模式）直接解锁。
  - 按钮解锁后依次 `opening`（等 15 帧 + 播 17 帧 opening）→ `refresh` 帧段；`isActive` 在 opening 结束即可点选（含 `refresh` 播放中）。提前召唤波次会缩短冷却中法术的剩余冷却（`§_-9p§`）。

### 7.2 逐像素对齐部件清单（残差为 0–255 平均绝对差）

| 部件 | 做法/位置 | 残差（详见 COMPARE.md） |
|---|---|---|
| HUD 木牌 | 真机取源抹动态字，`DrawSprite("Hud", 0, {88,37})` | 旧记录 6.77（§14） |
| HUD 数字与 WAVE 行 | `FontSGP11` / `FontSGPM10`；lives `pen 52` tracking `-1`，cash `pen 106` tracking `-1`，wave `pen 63.2` tracking `0.25` | 数字左墨迹列与 ref06 逐字对齐（107/113/120、53/59）；HUD 整区 **6.61 → 3.89**（§22） |
| 法术钮四态 | 6926/6915 36 帧图集，整数左上角 `(47,529)` 与 `(112,529)`，`MenuBottom` 顶左 `(0,543)`（画 `{350,571.5}` anchor .5）；锁门画帧 20，idle 帧 0，over 18，selected 红叉 19；冷却叠 6842 双黑罩（mask alpha 114、bar alpha 127，高 `37.25*cd/cdMax`，相对左上 `x+12.5`、底 `y+46.0`） | 锁门 ROI **0.018**（max 1.0）、双钮就绪 **0.10**、真实冷却整钮框 **0.41**（对原版英雄模式真机帧，§18） |
| 世界地图顶栏 / 规则块 / 气泡牌 | 见 §7.2 旧记录（§12–16） | — |
| 波次勋章 | `WaveMedallion.png` 整数 `(326,37)` anchor .5 | 勋章区 **2.30**（§15.4） |
| NEXT WAVE 气泡 | `SignCallNextWave` 218 格帧 `lf%9` 贴 `(344,20)` | 4× 对照几近一致 |
| NEW ENEMY 二层卡（idle） | `NotificationCardBaked.png` 贴 `(-7,51)` | 通知区 **3.06**；本轮 idle ROI **2.98** |
| 二层卡 `over` / open / close | `NotificationCardOverBaked.png`（辉光真机烘焙）贴 `(-7,51)`；`open`/`close` 按 7377 子节点 7376 矩阵精确缩放绕 `(51.5,97)`；open 11 帧，close 8 帧后第 9 tick 移除 | `over` ROI 对原版 `n_over` **1.74**（§20） |
| 教程面板 | `PauseLayer` 20 帧 `Strong.easeOut` 0→0.25 压暗黑罩 + 关闭后 20 帧淡退；370 帧 0..43 播头（IN 12 tick 后 ENABLED；NEXT 播 13..27 / 28..42；OUT 1 tick 后 `destroyThis`）；按钮 over/press 用遮挡线下 `Frame` 子矩形覆盖；整帧左上 **`(-2,1)`** | P1 全图 **2.76**（含压暗背景；原 18.36）、P2 **2.54**、P3 **2.65**、关闭后 **2.17**；按钮 over/press ROI **2.9~3.4**（§19） |
| 专精主动技（18 项全：游侠毒箭/荆棘、火枪狙击/霰射、Tesla 连锁/超载、Arcane 死亡射线/传送、Sorcerer 变形/元素召唤、BFG 集束/导弹、Paladin 治疗/神圣打击/盾、Barbarian 投斧/双持/猎网） | 径向菜单技能钮购买升级；`UpdateTowers` 专用状态机 + 投射物 kind 3/4/5（破片/载具/追踪导弹）+ 定身 `rootT` + 电场 `ShockRing` + 元素 `SoldierElemental` 图集/范围攻击 + 士兵回复与重生按 kBarracks；投射物/BoltSorcerer/Bomb*/RayTesla 闪电弧图集绘制 | 行为日志 + 截图验证（`COMPARE.md §26/§27/§28/§30`；无原版战斗参考帧，未做像素对照；Paladin 治疗已在 §30 拿到触发证据） |
| 英雄头像 HUD | `§_-2n§`(symbol 10189) 9 帧 52×60 → `HeroPortrait.png`；(35,60) 绘制；血条/经验条(masterXp 段)/等级数字(FontSGPM10)/选中与悬停描边/重生遮罩进度；点头像选英雄；`DrawHeroPortrait()` | 冒烟 trace `hero_portrait_trace.txt`（portrait 选中→移动→升 2 级）+ 截图 `hero_portrait_frame.png`/`hero_portrait_zoom.png`（等级框显示 2、经验条 3%）（`COMPARE.md §35`） |
| Gerald 技能：勇气 Courage / 格挡反击 | `SoldierHeroGerald`（upgradeCourage/evalCourage/doCourage/dodgeHit/evalBlockCounterAttack）+ `DebuffSoldierCourage`；180×126 椭圆 ≥2 战斗士兵触发、回血 15%/+5×lv 护甲/+2×lv 攻 6s；格挡 20×lv% 免伤+反击 100/150/200% | 勇气冒烟 trace `hero_courage_trace.txt`（`hero courage start` → `buffed=3`）+ 截图 `hero_courage_frame.png`/`hero_courage_zoom.png`；格挡反击未实跑（`COMPARE.md §33`） |
| 英雄经验与升级（Gerald 1→10 级） | `SoldierHero.§_-SB§/gainXpByDamage/§_-AB§` + `SoldierHeroGerald.levelUpWithAnimation`；`kHeroMasterXp[10]`、`kHeroGeneral` 10 级数组、`HeroAddXp`、`lvlAnim` 26 tick 升级动画 | 冒烟 trace `hero_levelup_trace.txt`（`hero level up lvl=2 xp=320 hp=420 regen=105 armor=30 dmg=12..20`）+ 连拍 `hero_levelup_frame.png`/`hero_levelup_zoom.png`（`COMPARE.md §32`） |
| 英雄系统第一步（Gerald） | `settings.json heroes.heroGeneral` 1 级数值；`LevelN.as §_-0i§[0]` 出生点表 `kHeroSpawn[19]`；`Soldier.kind=6` + `SoldierHeroGerald` 帧表；`SpawnHero/ChangeHeroRally`；点选→点地图移动集结点；通用士兵 AI 参战与重生 | 冒烟 trace `hero_smoke_trace.txt`（spawn/select/move/kind=6 engages）+ 截图 `hero_smoke_frame.png`/`hero_spawn_frame.png`（`COMPARE.md §31`；死亡重生分支未实跑） |
| 敌人状态叠加层 + 专精投射物绘制 | `FxPoison/FxBurn/FxTeslaHit/FxSniper/FxHolyStrike/FxNet` 图集（anchor 0.5,0.5）；`DrawEnemy`/`DrawScene` 按状态画叠加层；`BoltSorcerer/BombCommon/BombShrapnel/BombBfg/RayTesla` 图集绘制弹道与闪电弧 | 截图 `ranger_fx`、`tesla_arc`（`COMPARE.md §28.2/§29`；叠加层锚点为身体中心近似） |
| 暂停弹窗 Goblin/Reinf/Fireball/Tip | `ModalAnim*`/`NotificationPower*` 图集 + 8 张 `butClose` 补丁；`PauseModal` 状态机、PauseLayer 压暗共用、`onExit` 解锁与气泡 | idle 掩膜 **0.003~0.039**、over/press 按钮框 **0.000**、拦截点击/建塔移除 BUILD HERE 均验证（§25） |
| 敌人逐帧与尸体 | 干净图集（已验证 53 张全 0 差异）+ 30Hz 播头（循环段不含 `gotoAndPlay` 脚本帧，`fighting/dead` 含 `stop()` 末帧）+ `getFacing` 角度阈值 55/135/240/315 与 `scaleX` 规则 + `deadTime` 尸体停留（整数左上 `Frame anchor(0,0)`，翻转 `(1,0)`） | 走路匹配残差 **0.0**、中弹提亮匹配 **0.41**、尸体帧匹配 **0.0**（§21） |
| `SignNewPower`(382) 气泡 | 144×54×9 帧图集，贴 `(113,477)`（增援）或 `(48,477)`（火球），`lf%9`，画在 `MenuBottom` 之前（`decals` 层）；点选法术进入 `pendingPower_` 时关闭 | 开启态 ROI 对原版 **3.19**（§23） |

---

## 8. 未实现 / 已知差距（更新后的优先级）

> **更新**：P0-1（大百科/解锁暂停弹窗）已完成并验收，见 `COMPARE.md §25`；同时修正 `SignBuildHere` 生命周期。下面 P0-1 文字保留为历史记录。

**P0（现在最值得做的衔接块）**

1. **大百科/解锁暂停弹窗（`sendPauseNotification`）——素材已备齐的半成品，按 `COMPARE.md §24` 接手最快**：`Level.as:1419` 的 `pause(true)` + 大弹窗 MovieClip（`NotificationEnemyGoblin`、
   `NotificationPowerFireball`、`NotificationPowerReinforcement`、`NotificationTip*`、`NotificationTipChallenges` 等）及 `butClose` 关闭流程。
   这是目前多处时序近似的共同根源：
   - 法术解锁本应在 `NotificationPower*.onExit()` 里触发（连带生成 `SignNewPower`），而非波开始即解锁；
   - 点二层通知卡本应在 `click()` 关气泡并打开对应百科暂停弹窗，弹窗 `onExit` 里 `notificationHolder.closeSelected()` 才 `closeMe()` 卡片
     （当前近似为点卡即关气泡并对卡执行 `closeMe()`）。
   - `NotificationTipChallenges` 在英雄/铁人模式开局也会弹（`Level.as:728` `challengeShow` 只弹一次）。
   **本轮已完成该块素材准备**（未写 C++ 逻辑，详见 `COMPARE.md §24`）：
   - 已抓齐 4 类弹窗（`NotificationEnemyGoblin`、`NotificationPowerReinforcement`、`NotificationPowerFireball`、`NotificationTipChallenges`）的原版真机 idle/over/press 参考帧（`build/Release/ref_gob_*.png` / `ref_rei_*.png` / `ref_fb_*.png` / `ref_tip_*.png`）。
   - 已生成静态 idle 烘焙（修好了拍立得照片子剪辑在 FFDec 导出里错位的问题，模拟残差 box 0.67~1.62）和动画图集 `ModalAnimGoblin.png` / `ModalAnimTip.png`，并把两张现有 Power 50 帧图集的第 33 格 idle 更新为烘焙版。
   - 已生成 8 张 `butClose` over/press 按钮补丁 PNG，并精确测好了舞台落位、`inTime/outTime`、按钮框（全部参数列在 `COMPARE.md §24.2/24.3`）。
   - `tools/build_pause_modals.py` 已修好可完整重跑（参数 JSON 在 `tools/pause_modals.json`）。C++ 接入步骤照 `§24.4` 执行即可。

**P1**

2. **英雄系统 P1-5（第一步已完成，见 `COMPARE.md §31`）**：Gerald 已能按关卡出生点部署、点选移动、参战与重生，并有经验/升级（`COMPARE.md §32`：masterXp 阈值、heroGeneral 10 级数组成长、lvlUp 帧 30–55、升级回满血；1→2 级已冒烟）。仍缺：其余 8 个英雄的图集与数值、~~Gerald 格挡反击/勇气技能~~（已接并验证，见 `COMPARE.md §33/§34`：勇气 2 级已冒烟；格挡反击用 `--hero-level 4` 冒烟通过）、~~英雄头像 HUD~~（已做，见 `COMPARE.md §35`；`heroRallyPoint` 插旗实体仍未做）、升级 `MenuUpgradeItemBuyAnim`、`heroRoomEnabled/selectedHero` 状态与 `HeroRoom` 菜单、模式部署条件（`§_-Gb§`）与 `NotificationTipHeroes`、英雄阵亡/重生实跑。
3. **专精主动技 P1-6（18/18 完成）**：见 `COMPARE.md §26`（游侠/火枪/Tesla 六项）、`§27`（Arcane/Sorcerer 变形/BFG/Paladin/Barbarian 十一项）、`§28`（Sorcerer 元素召唤 + 投射物/闪电弧绘制）。
   Paladin 治疗已补测（`COMPARE.md §30`，L19 战役压测拿到 ≤70% 低血与 `healed=1` 日志+截图）；原按“蓄力结束再判低血”导致的 `healed=0` 已改为蓄力开始即锁定对象。
   （原文提到的「工程师地雷」在本版 settings 里没有对应字段，实际是 BFG missile/cluster 与 Tesla 两项。）
4. **敌人 debuff / 特效叠加层**：叠加剪辑 depth/符号已在敌人 SWF 里找齐（§21.1），尚未作为运行时特效层接回（中毒/灼烧/减速/眩晕等视觉目前是简单 tint）；
   特殊死亡自爆（`EnemyDemon` 等 `explodeDamageTime`）和 `thorn`/`teleport` 标签段也未接。飞行单位不应被近战兵阻挡的问题未改。
5. 其余气泡牌与 `NotificationSecondLevel` 变体：TIP/ALERT 黄标变体（7377 `type` 的 `tip`/`alert` 标签与对应 `portrait` 帧）、`moveTo` 多卡补位动画。

**P2**

6. 菜单层 P2-8：百科 / 升级 / 成就 / 设置 / 存档槽界面（`ref/03_slots.png` 参考）；地图 `0/62` 总星进度逻辑与世界地图云层动画（当前只显示 `0/62`）。
7. 音效触发点逐关/逐动作核对；`assets/snd` 只挑了代表性音效。
8. 世界地图顶部 `MapTopClamp` 真实符号 id（`§_-5t§`）未定位（仍是真机 matte 产物）。
9. 细节美术残留：教程内嵌教学小地图内部子元件偏移；选中法术红叉内部高光与 FFDec 导出的细微差异（真机小区域烘焙即可消掉）；
   移动敌人是预栅格化位图，已按整数左上消除双线性糊边，闪避/位置分数像素与原矢量渲染仍可能有极轻微差别。

---

## 9. 踩坑清单（照抄，别重走）

1. **`--sdr` 不能漏**（漏了最大通道 ~148 全灰）。
2. `--shot` 不加 `.png`，**且必须配 `--seconds`**；抓帧前确认 `--shotat` 在加载完成之后。
3. 构建日志别截断（`Select-Object -First` 会提前杀 msbuild）。
4. 子进程 cwd 是 `build\Release\`；stderr 在隐藏桌面被吞，排错写文件后记得删（本轮临时日志已清理）。
5. FFDec `sprite:png` 在缩放 <1 时会丢 1px 描边；导出尺寸 ≠ 舞台尺寸时先量包围盒求比例或做真机帧烘焙。
6. **不要假设 `notificationClose` 可见**：7378 里 `notificationClose.visible = false` 且从不改 true，这版卡片没有关闭小叉。
7. 半像素/奇数宽 cell 坑：`DrawSprite` 用 cell `anchor` 反推左上角，奇数宽 + `anchorX=0.5` 会得到 `.5` 左边界 → linear 采样糊边。
   要像素 1:1 就用整数左上角 + `Frame anchor=(0,0)`（水平翻转用 `anchor=(1,0)` 配负 scaleX）。
8. AS3 `MouseEvent` 构造器事件类型字符串是 `"click"`/`"mouseDown"`/`"rollOver"`（驼峰），不是 `"CLICK"` 大写常量名。
9. 隐藏桌面上窗口级抓图无效、`SetCursorPos`/`mouse_event` 禁止；原版只能 AS3 注入 `BitmapData.draw`。
10. FFDec 重编译注入后 `flash.utils.getQualifiedClassName` 必须文件顶部 import（`build_patch.ps1` 已自动加）；脚本内类若同根 package 可直接短名引用。
11. `.ps1` 里不要写 `§`（用 `[char]0xA7`）；Python 在 Windows 默认 GBK 读写源码 → 必须 `encoding='utf-8'`。
12. 舞台 `getObjectsUnderPoint`/`hitTestPoint` 在该游戏上常取不到对象（`mouseEnabled=false`），交互一律用注入指令派发事件。
13. 前三关战役有教程遮罩；教程打开时 `level.pause(true)` 是**开关切换暂停**，关卡逻辑（`Tick` 内 updateEntities 等）停止，关闭时再调一次恢复。
14. `data_sprites.h` 里 `SpriteSheetDef` 第 7 个 float 是 `anchorY`（不是 anchorX）；`kEnemyPoses` 是无代码引用的旧表，数值过时勿用。
15. SWF `DefineSprite` 标签体 = `SpriteId + FrameCount + ControlTags`（无 `RECT`）；AS3 循环段尾帧 `gotoAndPlay` 会在渲染前跳走，该脚本帧不计入可见循环帧数。
16. 重编后的 `Defense` 里 `getDefinitionByName("类名")` 会抛 #1065；改注入代码需要类实例时直接写 `new XxxClass(...)` 构造。
17. Python 做模板匹配不要用纯 Python 大窗口双重循环（会跑几分钟超时），也不要用 `[::2][:N]` 只取前几行像素当掩膜（全是假匹配）；
    用 numpy 向量化分块 + `linspace` 均匀抽样粗筛、再全不透明像素精修。

---

## 10. 命令速查

```bash
cd /c/Codes/xx12/examples/kingdomrush_db

# 构建
cmake --build build --config Release > build_log.txt 2>&1
grep -E " error |kingdomrush.vcxproj ->" build_log.txt

# 教程三页流转 + 关闭（每页间隔 ≥1.2s，前段教程 loading 在 ~2s 完成）
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/run_hidden.ps1 build/Release/kingdomrush.exe \
  --hidden --sdr --native --level 1 --seconds 10 \
  --click 3.0,450,485 --click 4.2,450,440 --click 5.4,360,440 --shot done --shotat 6.5

# hover / press 截图（不碰用户鼠标）
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/run_hidden.ps1 build/Release/kingdomrush.exe \
  --hidden --sdr --native --level 1 --seconds 8 --hover 450,485 --shot hov --shotat 3.4

# 地图 / 关卡面板
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/run_hidden.ps1 build/Release/kingdomrush.exe \
  --hidden --sdr --native --map --seconds 6 --shot map --shotat 2.5

# 原版英雄模式解锁法术并施法冷却真机帧（pressc 抓指针）
python tools/capshell/play.py C:/Soft/kr_live/runP_new --game C:/Soft/kr_live/game.swf --direct \
  --steps "w8;press|but_play;w24;map;w3;go|1|1;w4;pressi|0.0.8.5.1;w4;pressg|PowerFireball|75|561;w1;pressc|PowerPointer;w2;cap|cool" \
  --timeout 140 --idle 40
```

Paladin 治疗补测场景（L19 战役、6 次点旗起 15 波、圣骑士 spot1 + 游侠/火枪/Tesla 辅助；日志 `paladin_heal_trace.txt`、截图 `paladin_heal_frame.png`）：
```bash
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/run_hidden.ps1 build/Release/kingdomrush.exe \
  --hidden --sdr --native --level 19 --cash 50000 --seconds 48 \
  --trace C:/Codes/xx12/examples/kingdomrush_db/build/Release/trace_pd12.txt \
  --burst palb,29.0,29.35,29.7,30.05,30.4,30.75,31.1,31.45,31.8,32.15,32.5,32.85,33.2,33.55,33.9,34.25,34.6,34.95,35.3,35.65,36.0,36.35,36.7,37.05,37.4,37.75,38.1,38.45,38.8,39.15,39.5,39.85,40.2,40.55 \
  --click 3.6,322,166 --click 3.95,256,160 --click 4.3,322,166 --click 4.65,322,94 --click 5.0,322,166 --click 5.35,322,94 \
  --click 5.7,322,166 --click 6.05,322,94 --click 6.4,322,166 --click 6.75,322,94 --click 7.1,322,94 --click 7.45,322,94 \
  --click 7.8,322,226 --click 8.15,322,226 --click 8.5,322,226 --click 8.85,50,400 \
  --click 9.2,392,139 --click 9.55,392,67 --click 9.9,392,139 --click 10.25,392,67 --click 10.6,392,139 --click 10.95,392,67 \
  --click 11.3,392,139 --click 11.65,392,67 --click 12.0,392,139 --click 12.35,392,67 --click 12.7,392,67 --click 13.05,392,67 --click 13.4,50,400 \
  --click 13.75,519,224 --click 14.1,519,152 --click 14.45,519,224 --click 14.8,519,152 --click 15.15,519,224 --click 15.5,519,152 \
  --click 15.85,519,224 --click 16.2,519,284 --click 16.55,519,224 --click 16.9,519,152 --click 17.25,519,152 --click 17.6,519,152 \
  --click 17.95,519,284 --click 18.3,519,284 --click 18.65,519,284 --click 19.0,50,400 \
  --click 19.35,422,281 --click 19.7,422,341 --click 20.05,422,281 --click 20.4,422,209 --click 20.75,422,281 --click 21.1,422,209 \
  --click 21.45,422,281 --click 21.8,422,341 --click 22.15,422,281 --click 22.5,422,209 --click 22.85,422,209 --click 23.2,422,209 \
  --click 23.55,422,341 --click 23.9,422,341 --click 24.25,50,400 --click 24.6,620,545 \
  --click 25.15,310,42 --click 25.45,310,42 --click 25.75,310,42 --click 26.05,310,42 --click 26.35,310,42 --click 26.65,310,42
```
> 注：脚本点击按真实时间落点，每局加载 ~0.5s 的抖动会让低血/治疗时刻在 29–52s 之间漂移，复跑时以 trace 里的 `soldier low` / `healing lv=` 时刻为准再用 `--burst` 取帧。

英雄部署/战斗冒烟（L1 战役，跳过教程 → 选英雄 → 移动集结点 → 开战；日志 `hero_smoke_trace.txt`，截图 `hero_smoke_frame.png`）：
```bash
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/run_hidden.ps1 build/Release/kingdomrush.exe \
  --hidden --sdr --native --level 1 --seconds 42 \
  --trace C:/Codes/xx12/examples/kingdomrush_db/build/Release/trace_hero3.txt \
  --click 3.8,265,485 --click 4.8,672,346 --click 5.4,520,330 --click 6.0,620,545 \
  --shot hero_combat --shotat 29.6
```

---

## 11. 建议的接手顺序

1. 按 §10 跑一张构建+抓帧冒烟，确认环境（Git Bash 用 `powershell.exe`，必须 `--sdr` 与 `--seconds`）。
2. ~~P0-1 大百科/解锁暂停弹窗体系~~ —— 本轮已完成（`COMPARE.md §25`）。
3. ~~敌人 debuff 特效叠加层~~ —— 本轮已回接中毒/灼烧/猎网/电击/圣击/狙击准星（`COMPARE.md §29`）；剩余未接的叠加层：`debuff_Cursed`、`effect_Stun`、`effect_Healing`、`buff_shield`/`buff_rage`（对应机制本身也尚未实现）。
4. 英雄系统后续（P1-5，见 `COMPARE.md §31` 第一步已完成）：其余英雄图集/数值、英雄升级与技能、英雄头像 HUD、HeroRoom 菜单；以及百科/升级/设置等菜单层（P2-8）。

每完成一块，继续往 `COMPARE.md` 追加一节（真值来源 / 做法 / 残差数字 / 未做），并在 `build\Release\` 留 `<部件>_cmp*.png` 对照图。
