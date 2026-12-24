# Storm the House 3 (`stickmantd3.swf`) — xx12 C++ 翻写

把 `stickmantd3.swf`（原 SWF 内标题 **STORM THE HOUSE 3 — "Let's Tri This Again"**，650×400 / 32fps /
AS1+AS2 共 10 帧时间轴）用 C++23 + xx12 引擎重写。玩法数值、敌人配置、武器/防御塔升级表、动画帧、
界面布局与音效均来自对 SWF 的反编译和原版静默运行抓帧。

## 数据来源

| 内容 | 来源 | 产物 |
|---|---|---|
| 全局状态、12 把武器、7 种塔、10 种敌人、7 种模式 | `tools/export/scripts/scripts/frame_1/DoAction_3.as`、`frame_3/DoAction.as`、`frame_4..9/DoAction.as` | `src/game.cpp` |
| 敌人动画帧（sword/gunner/jeep/term/tank/truck/jet/apache/plane/mech） | FFDec `-zoom 4` 导出（约 4K 宽 man 帧，如 213 为 3951×1802）→ wrapper 矩阵变换 → Lanczos 降到 2× 运行时图集 | `assets/sprites/enemy_*.png` |
| 背景、地面 3 态、房子、墙 6 级、塔位 9 帧、HUD、爆炸/火焰/血液/碎片/弹道 | FFDec `-zoom 4` sprite 导出（4× 像素）+ SVG 根矩阵还原注册点 | `assets/sprites/s*.png`（4×）；少量菜单/装饰件保留 1× |
| 图标（12 武器 + 7 塔） | SWF symbol 1576 各帧 alpha 裁剪 | `assets/sprites/icons/icon_*.png` |
| 主菜单 6 页、读盘界面、开场动画 | 主菜单用 `1477` 的 `-zoom 4` 6 帧叠到 4× 场景上；读盘页用 `-zoom 4` 主时间轴 frame 1；frame 2 开场动画用 `-zoom 4` sprite 导出（1061 地面、1127 STORM 标题 27 帧、1094 房子包装 18 帧、1093 蚂蚁 KONGREGATE 图标 138 帧）；隐藏桌面 live probe 抓帧仅作对照 | `assets/sprites/s1477_*.png`、`assets/menu/load.png`、`assets/sprites/s1061_0.png`、`s1127_0..26.png`、`s1094_0..17.png`、`s1093_0..137.png` |
| 所有文字 | 原 SWF 内嵌 `DefineFont3 "impact"` 同款系统 Impact（14/18/24/32/38/44/64/88/120/160/224px）与右上信息框使用的 Arial Bold（12..224px）烘焙字模图集；按 `字号×窗口缩放` 选最近档；菜单难度 4 行用 `DrawTextBox` 贴合原版字形框（x13 起，行高 37px） | `assets/sprites/FontImpact*.png`、`assets/sprites/FontArialBold*.png`、`src/data_font.h` |
| 音效 64 个 | FFDec 导出 WAV → ffmpeg `libopus -b:a 24k` | `assets/snd/*.opus` |
| 动画/静态精灵元数据 | `tools/build_assets.py` 生成的锚点/尺寸/帧数 | `src/data_assets.h` |

## 目录

```
stickmantd3_ds/
├── main.cpp                 # wWinMain + 开发/回归参数
├── src/game.h/.cpp          # 全部玩法、状态机、渲染
├── src/data_assets.h        # 生成物：图集/精灵锚点与帧数
├── assets/                  # menu / sprites / snd（构建后复制到 exe 旁）
├── tools/
│   ├── build_assets.py      # 一键重建 assets 与 data_assets.h
│   ├── live_probe.py        # 隐藏桌面运行原版并回读画面（AS2 注入）
│   ├── live/                # 抓菜单/商店/战斗参考帧的 probe 脚本
│   └── export/              # FFDec 反编译脚本、PNG/SVG、原版参考帧
└── CMakeLists.txt
```

## 构建

```powershell
cmake -S examples\stickmantd3_ds -B examples\stickmantd3_ds\build -G "Visual Studio 18 2026" -A x64
cmake --build examples\stickmantd3_ds\build --config Release --target stickmantd3
```

`assets/` 在 POST_BUILD 阶段复制到可执行文件旁。

## 运行参数

| 参数 | 作用 |
|---|---|
| 无参数 | 从读盘画面（`frames/1`）开始，读盘完成（约 3.5s 或点击/空格/回车）后播放原版 frame 2 开场动画（约 6.7s），再进入主菜单 |
| `--hidden` | 隐藏窗口（回归/自动截图用） |
| `--native` | 以原版 650×400 渲染（默认窗口 975×600，按 1.5× 居中铺满；对照截图建议加 `--native`） |
| `--sdr` | 强制 SDR 交换链（抓帧不发灰） |
| `--seconds N` / `--shot <file>` / `--shotat T` | N 秒退出；T 秒异步回读 PNG（文件不带扩展名） |
| `--menu` | 直接进入主菜单 |
| `--gametype N` | 直接进入模式 N（1 战役、2 Flag、3 Sparta、4 Zombies、5 Music、6 Sandbox、7 JeepPunch/Fisty） |
| `--day N` / `--cash N` / `--diff 1..4` | 覆盖初始天数 / 金币 / 难度（1=Easy..4=WhyGod） |
| `--sunpos X` | 覆盖战斗开始时太阳位置（`>4.205` 前一点可快速触发结算/进入商店） |
| `--click T,X,Y`（可重复） | 在全局时间 T 注入一次舞台坐标点击（与真实鼠标同一条处理路径） |
| `--window W,H` | 覆盖默认窗口尺寸（如 `--window 2600,1600` 做 4K 级采样观感验证） |
| `--hold T,X,Y` | 从全局时间 T 起在 (X,Y) 按住左键（测试连发/蓄力武器） |
| `--allguns` / `--weapon N` | 解锁全部武器 / 指定主武器（0=Pistol..11=Minigun，便于逐个验证） |
| `--hover X,Y` / `--press` | 虚拟光标 / 持续按下，用于 hover/press 截图 |

## 操作

- **读盘 / 开场动画**：读盘完成出现 `PLAY` 后（或等待自动跳转）播放原版点击 PLAY 后的 frame 2 动画：
  1127 标题淡出 26 帧 → 1093 KONGREGATE 蚂蚁动画 138 帧 → 1093 末帧 alpha 每帧 −3 淡出 33 帧 →
  1094 小房子从右侧滑入 16 帧 → 进入主菜单（`--menu` 可直接跳过）。
- **主菜单**：左侧 `EASY / NORMAL / HARD / WHY GOD!?` 选难度；`PLAY!` → 战役页；`CAMPAIGN` 开始新战役；
  第 5/10/15/20/25/30 天后依次解锁小游戏（Flag / Sparta / Zombies / Music / JeepPunch / Fisty）。
  `INSTRUCTIONS`、`ABOUT`、`CHEATS` 页可点；CHEATS 页点击条目切换全部作弊项。
  第 30 天解锁 mini6 后进入 Sandbox 设置页（START AT DAY / INFINITE DAY / BLITZ 三种模式）。
- **战斗**：鼠标左键开火（半自动武器逐发点击，自动武器按住连发）；`Z` 切换主/副武器；
  `Space` 换弹；`X` 释放 Fisty 铁拳（战役第 40 天后/作弊解锁）；`P` 或 `Esc` 暂停；`M` 静音切换。
- **商店**：右上 `Towers / Guns` 切页；点击武器/塔按钮查看信息，`BUY` 购买或拿起；
  点击底部主/副武器槽或地面虚线塔位完成放置（再次点击目标确认）；点击已有塔位可升级（三条升级条）或 `SELL` 90% 返还；
  左侧可购买 Gunman、Repairman、升级墙（+100 上限，价格 ×2.5）、修房（+50，$100）；`DONE` 进入下一天。
- **JeepPunch**：点击或 `X` 在光标处出拳，普通吉普 +$100 并生成红色坏吉普，打中坏吉普 -$100；60 秒倒计时结束结算。
- **Music**：按时间轴刷出带音符的剑士，击毙最靠前者累计命中；漏掉扣 10 血；最后一音符结算命中率。

## 已实现内容

- 启动/读盘、6 页主菜单、难度 4 档（伤害倍率 2 / 1.5 / 1 / 0.75，金币倍率 1.5 / 1 / 1 / 1）
- 战役循环：`fade`（DAY N）→ `fight`（按天生成敌人）→ 日终结算 → `buy`（商店）→ `DONE` 天数 +1 → 下一天
- 敌人 10 类：Sword、Gunner、Jeep、Term、Tank、Truck、Jet、Apache、Plane、Mech；每类有逐帧动画、攻击/受击/击倒/重生时间轴事件
  （水枪兵火球额外伤害、坦克/卡车/喷火兵/直升机/机甲导弹、卡车定时冲撞自爆、机甲离场淡出等）
- 武器 12 把及完整升级：Pistol/Uzi/Scar/Shotgun/DAO-12/Flamer/Para/Chainsaw/Grenade/Satellite/Quaker/Minigun；
  Ammo/Accuracy/Reload/Damage/Spread/Fire Rate 等升级曲线与价格按源码（`cost = round(cost*0.1*1.2)*10`）
- 防御塔 7 种：Missile Battery、Fan（减速）、Tesla Coil（闪电）、Quake（击倒）、Laser（光束）、Flame Trooper（点燃）、Shield（减伤）；
  建造/升级/出售、每塔三条升级、独立索敌与开火状态机
- 法术/支援：Gunman 自动射击、Repairman 自动修房、Fist 铁拳（范围伤害）、Grenade/Satellite 弹道
- 模式：Campaign、Flag Defense、Sparta（300 杀）、Zombies（2:00/3:00 生存）、Music（节拍小游戏）、Sandbox、JeepPunch
- 特效（按原 SWF 符号与参数）：命中红雾 `puffblood`(248) 放大/上飘/每帧 alpha-8、脱靶土雾 `puffdust`(245)、
  爆炸 `missileboom`(589 38 帧)、`explosion2`(658)、火焰 `flame`(478)/`flamesprite`(549)/`twrflamesprite`(548)、
  喷火兵火焰流、枪手枪口火光、燃烧叠加、`laserpew`(525)、卫星 `satring`(662 65 帧/第 29 帧起爆)、
  步兵爆炸碎裂 `bitbody0/1` `bitleg0/1` `bitspartan` 物理弹跳与 `bitblood` 血迹(180 tick 后淡出)
- HUD：生命/弹药条、金币、护盾/人员/天数信息框、音量按钮、倒计时、击杀计数、结算与败北遮罩、暂停遮罩
- 窗口缩放：按 `windowSize/650×400` 分别计算 `uiScaleX/uiScaleY` 填满客户区（16:9 全屏无左右黑/白边；等比例窗口保持原样）
- 数值核对：敌人血量与 12 把武器基础伤害逐项对照原 SWF `frame_1/DoAction_3.as` 与 `frame_3/DoAction.as`；普通难度伤害倍率 1.5，修复了 Flamer/Grenade/Quaker 伤害升级上限、DAO-12 自动射速、霰弹/Quaker 装填节奏、Chainsaw reloadto 及喷火/爆炸类对 Jet/Apache 的目标集合；HUD 金币改为原版右对齐
- 敌人动画：重映射 FFDec 子剪辑错帧（sword/gunner 全时间轴取干净黑盔/持剑帧，避免红缨/绿盔闪烁），walk/attack 区间跳过 `remove/gotoAndPlay` 空白帧（剑士 walk 0..19 等），修复奔跑时周期性闪现/消失
- 存档 `st_save.txt`：记录天数、金币、墙等级、主副武器与 12 把武器拥有/升级状态
- 64 个音效（Opus 24kbps）按动作触发；战斗环境 `birds` 循环、胜负音效、菜单/商店/武器/爆炸/换弹音

## 与原版的差距（未做到逐像素/逐项 100% 的部分）

数值、流程、所有武器/塔/敌人/模式均可玩，菜单/商店/战斗基准帧与原版静态对照见 `COMPARE.md`。仍有以下已知差异：

1. **4K 采样覆盖范围**：战斗场景（天空/地面/房子/墙/塔位）、全部敌人帧、特效/碎片/血液、武器图标、HUD 图标、
   主菜单 6 页（`1477` 4×）、读盘页（`-zoom 4` frame 1）、购买面板（`1777` 4×）以及全部动态文字均已按 4× 采样/烘焙；
   敌人图集以 4× 样本经 Lanczos 存为 2× 运行时图集（兼顾显存），静态/特效/菜单/文字按高分辨率原样入包。
   仅少量未参与当前渲染的辅助素材（旧 live 菜单抓帧、部分未接入的长动画精灵）仍保留 1×。
2. **界面文字渲染**：动态文字使用系统 Impact 与 Arial Bold（右上信息框）烘出的 11/12 档字模
   （`tools/gen_font.py`），按目标屏幕像素选最近档，4× 窗口下命中 48..224px 字模；
   菜单/读盘/商店底图文字随 4× 图源采样；读盘页 `load.png` 已合并 4× 广告占位文字、擦除烘焙 0%；
   商店左栏直接保留 `1777` 4× 烘焙的 Gunman/Repair man/Upgrade Wall/Repair House 文字，仅覆盖价格数字。
   位置已对照原版抓帧逐项校准（HUD 生命/弹药/金币/信息框、商店信息面板、菜单难度 4 行、读盘百分比与 PLAY），
   错误余量约 0~1px；仍非 Flash 逐字 hinting，个别面板换行/字距略有差异；
   商店信息面板的武器介绍为对应功能的简述，非逐句原文。
2. **部分视觉特效**：爆炸/火焰/弹道使用了原版 PNG 帧或简化几何体；粒子（血/尘/碎片/机械臂）为近似；
   菜单背景的太阳/云动态、Boss 级装饰动画未逐帧移植。
3. **Music 小游戏**：使用 frame_3 的 M 表（1195 tick）完整音符时间轴与钢琴音效，但“命中/漏拍”的判定为近似实现。
4. **Sandbox 设置页**：通过战役第 30 天解锁的 mini6 进入；墙等级、起始金币、起始日（1..40）、无限天 8 种敌人数量
   （swords/jeeps/jets/tanks 与 gunners/terms/apaches/mechs，每格左右半区 -/+）、Blitz 敌人类型与速度、God mode、
   无限金币、额外塔位、Fisty 均已接入。原版 MX NumericStepper 的微调按钮外观用自绘盒代替。
5. **Fisty / 彩蛋**：铁拳和 JeepPunch 可玩；普通吉普 +$100 并刷出红色坏吉普、坏吉普 -$100，均有飘字反馈；
   第 40 天解锁提示等细节从简。
6. **外部链接**（Kongregate、Mochi、广告、More Games）不访问网络，点击为无操作。
7. **原版 Flash 广告/统计/成就上报**（Kongregate/Mochibot）按要求未移植。

## 验证（不弹窗）

```powershell
# 主菜单
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --menu --seconds 3 --shot menu --shotat 1.5
# 商店（Flag 模式进入，带 $70000）
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --gametype 2 --seconds 3 --shot buy --shotat 1.5
# 战役第 6 天，等待敌人走到房子前
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --gametype 1 --day 6 --seconds 26 --shot late --shotat 24
```

`--shot` 生成的是无扩展名 PNG 文件，可直接改名为 `.png` 查看或用 PIL 读取。
