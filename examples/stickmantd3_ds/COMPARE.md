# 原版 vs 移植：对照记录

原版真机帧全部通过 `tools/live_probe.py` 在隐藏桌面运行 `stickmantd3.swf` + 注入 AS2 probe（`BitmapData.draw(_root)` 回读）
取得，保存在 `tools/export/live_menu/`、`tools/export/live_buy/`；移植侧帧来自 `build/Release/*.png`
（`--native --sdr --hidden`，650×400，与 SWF 舞台 1:1）。

## 1. 结构 / 数据对照（全部取自反编译）

| 项 | 原版 (AS2 / SWF) | 移植侧 | 结论 |
|---|---|---|---|
| 舞台 / 帧率 | 650×400, 32 fps, 10 帧时间轴 | `designSize={650,400}`, `kTickRate=32` | 一致 |
| 主时间轴 | 1 读盘, 3 主菜单, 4 fade, 5 fight, 6 buy, 7 graph, 8 keyboard, 9 fisty, 10 blank | `Screen::{Loading,Menu,Fade,Fight,Buy,Stats,Fisty}` | 一一对应 |
| 初始全局 | `day=2 money=1400 walllvl=1 health=100` | `day_=2 money_=1400 wallLvl_=1` | 一致 |
| 难度 | Easy 2/1.5, Normal 1.5/1, Hard 1/1, WhyGod 0.75/1（伤害/金币倍率） | `ApplyDifficulty` 同值 | 一致 |
| 敌人重置 | `swordreset/gunnerreset/jeepreset/...` 的随机范围、Tx 透视公式、血量 | `ResetEnemy` 逐项照搬，`wall.x=452.45 y=240 h=116` | 一致 |
| 12 武器 | `DoAction_3.as resetguns()`：价格/伤害/弹药/精度/装填/射速/散布/弹药种类/升级增量 | `ResetGuns()` 逐项输入 | 一致 |
| 7 塔 | `DoAction.as` 的 twr* / missile*/tesla*/fan*/quake*/laser*/flamefag* / shield* | `kTower[]` + `UpdateTowers` 同公式 | 一致 |
| 敌人攻击事件 | 213/454/507/521/546/810 等 sprite 帧脚本（如剑士帧37 扣血、坦克帧44、卡车帧10） | `TickEnemyAnim` 以 0 基帧号触发 | 方向一致，动画因 FFDec 烘焙方式略简化 |
| 时间轴参数 | 太阳 `2.08→4.205`，速度 `0.00085-day/150000`（下限 .0005，daylights ×2） | `sunSpeed_` 同式 | 一致 |
| 敌人数量公式 | `setguys()`：`sword=round(day*3)+4` ... 上限 60/35/6/20/15/10/10/8/1/20 | `SetGuys()` | 一致 |
| 波次/Blitz | Flag 每 60 tick 刷 gunner、Sparta 每 60 tick 刷 sword、Zombie 每 40 tick 刷 sword | 同参数，`blitzCount_` | 一致 |
| 音效 | SWF 64 个 DefineSound | 64 个 Opus 24kbps | 全量转码 |

## 2. 画面/交互对照（真机参考帧 vs 本工程）

| 画面 | 原版参考 | 移植侧 | 结果 |
|---|---|---|---|
| 主菜单动态背景 | `live_menu/menu70.png`、`live_menu_live/later80..740.png` | `build/Release/menu_final.png` | 左侧 10 个剑士从左侧分带随机走出（开场即有小人），房子每 51 tick 开枪击杀最靠前者并播放 1222 枪口火光；中下红框内 1410 蚂蚁 69 帧完整播放一次后停在末帧，返回第 1 页重播；房前仅显示 3 个 1299 帧 0 塔位，房子 1223 按 SWF 矩阵 (0.7612, 1.0) 绘制，地面影子恢复 45/255 半透明（修复右下角黑色方块） |
| 主菜单 6 页 | `tools/export/live_menu/menu70.png`, `menu_p2..p6.png` | `build/Release/menu4x.png` (650×400), `menu4x_hd.png` (2600×1600), `menu2_4x.png`, `sandbox_4x.png` | 改为用 4× 采样的 `1477` 主菜单 6 页叠到 4× 场景上，难度面板/解锁/作弊覆盖文字用 120–224px Impact 字模；2600 窗口下全部菜单文字为高分辨率 |
| 读盘页 | FFDec `frames/1.png` | `build/Release/loading4x.png` | 底图改为 FFDec `-zoom 4` frame 1（2600×1600）；进度数字用高分辨率 Impact 字模 |
| 4K 文字 | 原 SWF 内嵌 Impact / Arial Bold | `menu4_hd.png`, `buy4_hd.png`, `fight4.png`, `load4.png` | Impact 11 档 + Arial Bold 12 档字模，按 `字号×uiScale` 选档；2600×1600 下 HUD、商店、标题、读盘页均清晰 |
| 16:9 全屏铺满 | — | `menu_16x9.png`, `buy_16x9b.png`, `fight_16x9b.png` (1920×1080) | 改为 `uiScaleX/uiScaleY` 独立缩放并铺满客户区，不再出现左右黑边/白边；650×400、975×600、2600×1600 等等比窗口仍保持原比例渲染 |
| 怪物血量 / 枪械伤害核对 | `frame_1/DoAction_3.as` resetguns、`frame_3/DoAction.as` 敌人全局与 fire/hittest/quakerfire/flamerhittest/satboomtest、`frame_5` tick | `flamer_up2.png`, `chainsaw_info.png`, `fight_16x9b.png` | 敌人 HP：Sword 2(Sparta 35/Zombie & Music 1)、Gunner 4、Jeep 12(Fisty 5)、Term 55、Tank 220、Truck 6、Jet 10、Apache 30、Mech 400；枪械基础伤害：Pistol/Uzi 1、Scar 2、Shotgun 1.5/弹丸、DAO-12 1/弹丸、Flamer 0.03/跳、Para 6、Chainsaw 1、Grenade 4、Satellite 50、Quaker 5、Minigun 4（普通难度 ×1.5）。修复了 Flamer/Grenade/Quaker 伤害升级上限、Quaker 装填上限、DAO-12 自动射速、霰弹/Quaker 装填节奏、Chainsaw reloadto 与 4 类敌人目标集合（喷火/榴弹/导弹/卫星可正确命中 Jet/Apache 等）；金币改为右对齐，避免大额金币压到弹药条 |
| 文字位置逐项校准 | 原版抓帧 `live_fight/live_fight_170.png`、`live_buy/buy55.png`、`live_menu/menu70.png`、`load20.png` | `buy4.png`, `fight4.png`, `menu4.png`, `load4.png` | 黑底像素包围盒对照：HUD 生命(7..21行)/弹药/金币(x351起)、信息框 Arial Bold 四行、商店标题/升级行/价格/Owned、菜单难度 4 行(y191/228/265/302, x13起)与读盘 100%/PLAY 框均与原版对齐到 0~1px；商店左栏复用 4× `1777` 烘焙标签，HUD 信息框改用 Arial Bold 字模 |
| 商店（Guns 页，默认） | `live_buy/buy55.png` | `build/Release/buy_font.png` | 面板/按钮网格/图标位置一致；动态文字使用 Impact 字模图集，字形风格对齐，字距/换行略有差异 |
| Sandbox 设置页 | `live_menu/menu_p5.png` | `build/Release/sandbox.png`, `sandbox_inf.png`, `sandbox_buy.png` | 原版用 MX NumericStepper/RadioButton/CheckBox，本工程在同一批白框位置自绘控件；8 项敌人数量、三种模式与 PLAY→商店流程已通 |
| 商店（买 Uzi 后） | — | `build/Release/buy_gun.png` | 金币 70000→69200，主武器 Uzi 20/20，副武器保留 Pistol，与脚本按钮逻辑一致 |
| 商店（塔页 + 放塔） | `live_buy/buy_towers.png` | `build/Release/buy_tower.png` | 选 Missile Battery（$6000）→点塔位→HP 上塔显示，信息栏显示三条升级、SELL，金币扣减正确 |
| 战斗（地面/天空/房子/塔位） | `live_buy/fight90.png` | `build/Release/fight_test.png` | 背景 1051、地面 1514、房子 1223、墙 1232、塔位 1299 使用同一注册点/矩阵，构图对齐 |
| 敌人在场 | `tools/export/live_fight/live_fight_170.png`, `live_fight_220.png` | `build/Release/fixed_fight.png`, `late_test.png`, `sword_frames_new.png` | 原版普通关剑士/枪手为纯黑剪影；FFDec 扁平导出会推进停止的 2 帧头盔/武器子剪辑，导致原始帧在正常黑盔与红缨/绿盔缺剑之间交替（且在 remove/gotoAndPlay 帧后奇偶翻转）。已按“腿部轮廓最接近的干净帧”重映射 sword/gunner 全时间轴（普通图集 0 红色/绿色像素），并把各动画区间截止在空白的 remove/gotoAndPlay 帧之前：剑士 walk 0..19（修复每 ~0.66s 闪现/消失一次）、attack 21..44、term walk 0..41 等；另烘 `enemy_sword_sparta.png` 仅在 Sparta 模式使用 |
| 鼠标点击 | 32fps 时间轴 | `fixed_fight.png` | 真实鼠标按下沿锁存 `mousePressLatch_`，直到下一次 32Hz Tick 消费，修复“按几下不响应” |
| 命中血液特效 | 原版 `puffblood`(248) 帧脚本、用户 4K 放大参考图 | `mist_test.png`, `mist_zoom.png`, `mist_hd_zoom.png` | 命中点出现红色血雾：起始 scale 10%、每 tick +5%、y-1、alpha-8；首枪精准命中后可见，不再是小方块 |
| 4× 采样清晰度 | 原版 SWF 矢量任意缩放 | `hd_fight.png` (975×600), `hd_2600.png` (2600×1600 窗口，4× 舞台) | FFDec `-zoom 4` 采样（man 帧约 3951×1802）；静态/特效直接 4× 入包，敌人图集 4×→2× Lanczos；`hd_2600.png` 中云层、地面、房子、塔位、敌人轮廓均为高分辨率 |
| 其他特效 | `frame_3` 的 `puffduster` / `enemyboomhit` / `flamerhittest` / `satring` / `missileboom` 等 | `flamer_test.png`, `gore_test.png`, `day12.png` | 土雾、火焰(478/549)、火焰流、枪口火光、爆炸、卫星 65 帧、碎肢物理+血迹、燃烧叠加已接入 |
| 射击/击杀 | 原版 AS 的 `redicle.sized`（初值 0，每 tick `*=0.92; -=3`） | `build/Release/fire_test.png`, `kill_test2.png` | 首枪无散布、连射准星扩散；两发 Pistol（1.5×2=3 > 剑士 2 HP）击杀剑士，金币 1400→1420，弹药 7→5；`cmp_flash_vs_port.png` 为原版 frame170 与移植侧 day6 并排图 |
| 日终→商店→下一天 | `dayover`/`nextday` probe | `build/Release/dayover.png`, `nextday.png` | 太阳到 4.205 自动 `dayover` 进商店；`DONE` 后 day+1 并显示 “DAY 5” 过场 |
| Flag 模式 | live probe `--gametype 2` | `build/Release/tow_fight.png` | 地面切到球场、红蓝旗、Gunner 连刷、计时器、导弹塔在场 |
| Music 模式 | live probe `--gametype 5` | `build/Release/music_test.png` | 地面切到五线谱背景，M 表音符随时间刷出 |
| JeepPunch | `frame_9` | `build/Release/fisty_test.png` | 10 辆吉普双向穿行、0:60 倒计时、$ 分数；点击/`X` 出拳 |

## 3. 复现命令

```powershell
cd examples\stickmantd3_ds

# 主菜单 / 商店
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --menu --seconds 3 --shot menu --shotat 1.5
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --gametype 2 --seconds 3 --shot buy --shotat 1.5

# 主菜单点击流程：PLAY! -> CAMPAIGN -> DAY 1
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --menu --click 1.0,320,110 --click 2.0,320,80 --seconds 7 --shot flow --shotat 5.5

# 商店点塔页 -> 选导弹塔 -> BUY -> 点 0 号塔位 -> 关闭帮助 -> DONE -> Flag 战斗
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --gametype 2 `
  --click 1.0,270,58 --click 1.4,393,100 --click 1.8,421,348 --click 2.4,495,222 --click 3.0,500,300 --click 3.5,92,373 `
  --seconds 14 --shot tow_fight --shotat 13

# 命中血雾（点击 11.40s 时位于 (204,233) 的剑士，11.56s 截帧）
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --gametype 1 --day 6 `
  --click 11.40,204,233 --seconds 12.2 --shot mist_test --shotat 11.56

# 2600×1600（4× 舞台）高分辨率观感验证（去掉 --native）
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --window 2600,1600 `
  --gametype 1 --day 6 --seconds 13 --shot hd_2600 --shotat 11.5

# Sandbox：day30 菜单 → PLAY! → mini6 → INFINITE DAY → PLAY → 商店
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --menu --day 30 `
  --click 1.0,320,110 --click 1.7,325,300 --click 2.2,338,87 --click 2.8,425,355 --seconds 4.5 --shot sandbox_buy --shotat 4.0

# 日终快速验证（--sunpos 4.19 让太阳在进战斗后约 18 tick 落山）
powershell -File tools\run_hidden.ps1 build\Release\stickmantd3.exe --hidden --sdr --native --gametype 1 --day 4 --sunpos 4.19 --seconds 7 --shot dayover --shotat 4.2
```

## 4. 未闭环 / 已知差异

见 `README.md` 末节：动态文字已换成 Impact 与 Arial Bold 字模图集并对齐原版包围盒（余量约 0~1px），
但与 Flash 逐字 hinting/字距仍非逐像素一致、武器介绍为功能简述、
部分粒子/菜单动态、Music 判定、Sandbox 控件外观、Fisty 彩蛋细节、外链与广告/统计上报。
这些属于“能玩但非逐像素/逐句一致”的范围，未达到严格意义的 100% 内容等价。
