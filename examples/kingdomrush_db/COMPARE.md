# 原版 vs 移植：逐项对照记录

对照方式：`tools/capshell` 在**隐藏桌面**上跑原版 `flashplayer_32_sa`，通过注入进 `Defense` 的 AS3 代码抓帧（700×600）、派发点击。所有原版画面在 `tools/capshell/ref/`，都是真机截下来的，不是导出的素材拼的。

## 一、数值（全部由反编译数据生成，已在原版里实测复核）

第 1 关 · 战役 · 普通：

| 项 | 原版实测 | `src/data_levels.h` | 结论 |
|---|---|---|---|
| 生命 | 20 | `kL1_Modes[0].lives = 20` | 一致 |
| 起始金币 | 265 | `cash = 265` | 一致 |
| 波数 | 7（HUD `WAVE 0/7`→`1/7`） | `nwaves = 7` | 一致 |
| 塔位数量 | 8 | `ntowers = 8` | 一致 |
| 塔位坐标 | (241,164) (177,186) (252,285) (323,342) (248,343) (466,355) (387,440) (586,415) | 同上，y 统一 +56 | 一致（+56 是贴图底边锚点差，渲染位置对得上，见 `ref/06` 与 `build/Release/shot_clean.png`） |
| 建塔价 | 弓 70 / 兵 70 / 法 100 / 炮 125 | `archers.level1 = 70`、`mages.level1 = 100` 等 | 一致 |
| 哥布林 | 20 HP、伤害 1–4、护甲 None、赏金 3 | `{"EnemyGoblin", … 20, 0, 0, 0, 3, 1, 1, 4, 30, 1.2f}` | 一致 |
| 第 1 波 | 3 只哥布林 | `kL1_campaign_W0_S` = 3× `EnemyGoblin` | 一致 |
| 建塔扣钱 | 265 → 195（建一座弓塔） | 建塔逻辑扣 `cost` | 一致 |

> 说明：一口气建 3 座塔后金币显示 25（265−100−70−70），之前 `shot_clean.png` 的“金币 25”是**花过钱之后**的状态，不是初始值错。

## 二、画面/交互差距（还没做到 100% 的地方）

按影响排序：

0. **（已补）HUD 原版化**。左上血/钱/波数改成导出库符号 `Hud`(DefineSprite 10162) 的真图（金属框 + 木牌 + 心/金币/骷髅），并把它自带的三处占位数字清掉，再用真值叠在原来的文字位；顶部不再有整条黑带，敌人从地图上边缘进场不会再被挡。右上补了 `ButtonEncyclopedia`(10222)、暂停(10208)、设置(10215) 三枚原版按钮（悬停帧 2）。底部补了 `MenuBottom`(10126) 底板 + `PowerFireball`(6926)/`PowerReinforcement`(6915) 两枚原版法术按钮（帧 1 = 可用、帧 22 = 灰锁），右下骷髅按钮回到原版位置 (663,573) 并接到暂停。开战提示也由木牌改成原版的羊皮纸气泡（尾巴指向骷髅按钮，(546..698)×(518..578) 点击开波）。仍是简化：无 `NEW ENEMY`/`CLICK HERE!` 引导气泡、书与设置点了没反应（原版分别是百科与选项菜单）。

1. **（已补）敌人逐帧动画**。原版敌人是矢量逐帧，没有位图图集；`Enemy*` 每个 sprite 在 **depth 1** 放身体（部分类在另一 depth 逐帧换图），其余静态 depth 是 8 个共用状态特效片（治疗/圣击/燃烧/眩晕/诅咒/特斯拉/中毒/狙击）。按 depth 删会误删狼/恶魔的身体，正确规则是**按 character id 删**：`_-O.buff_* / _-O.effect_* / _-O.debuff_*` 一共 12 个 id（含 `buff_shield_wolf_78`、`buff_shield_73`、`effect_Net_75`、`buff_rage_110` 这四个不在原来 8 个里的），把这些 placement 整 depth 丢掉才是干净帧。53 个敌人全部按此重导出并回写了 `data_clips.h`（walking/up/down/fighting/dead/idle），`game.cpp` 按 `blocker/dead/dirY` 选 clip、按 `dirX<0` 水平翻转、15 姿/秒推进，脚底锚点只用 walking 帧 alpha bbox 底边。踩过的坑：重写 CWS 头时 `FileLength` 必须写**未压缩**长度（`8 + len(body)`），否则 FFDec 读到的帧数是 0。**补漏（本轮）**：`EnemySheepGround/Flying` 不在 `data_stats.h` 的敌人表里（它们是 `EnemyCommon.polymorph()` 变形羊专用类），所以上一轮漏导，图里带着 `_-O.effect_Sniper_56`(10807) 的红色狙击准星和燃烧/中毒叠加；现在按同样规则重导（`python tools\build_all_clip_atlases.py EnemySheepGround EnemySheepFlying` 只跑这两类，`pack_enemy_atlases.py` 带同样参数只替换这两条 clip），准星与特效全消。剩下第 45 帧起的紫色魔法球/符文是**原版 teleport 段**（`EnemySheepFlying.as` 的 `addFrameScript(44,...)` → `teleport` 标签），不是污染。

2. **HUD 还差引导气泡与书/设置菜单**（其余见第 0 条，已补）。原版还有 `NEW ENEMY`、`CLICK HERE!`、`BUILD HERE!`、`INCOMING NEXT WAVE!` 这类气泡；书（百科）与设置（选项菜单）目前点了没反应。**（已补）**提前开波旗：原来画在 (610,25) 会被暂停钮压住，现已移到原版位置 (310,42)，倒计时数字在旗下方，点击区域同步改到 (310,42) r=24。
3. **（本轮已换成原版真零件）世界地图 + 关卡面板**（`ref/04`）。世界地图：底图直接用导出图 `images/4719.png`（与真机逐像素同色），19 个旗标坐标取 `Map.as:698` 的 `§_-Bg§`（0 基、与 `kLevels` 同序），底栏六钮取 `Map.as` 的 `§_-El§`，星星牌 `MapStarProgress`(4630) 里设计期的 `64/64` 用扩散填充抹掉后改画真实 `已得/62`，`START HERE!` 取 `§_-74§`(374) 的 9 帧。关卡面板：`LevelSelect`(3664) 其实是**完全模块化**的，不必手绘——按 depth 把 12 个子件逐个导出即可复用：木牌 `3529`（551×356 干净金属框+木纹+缩略图凹槽）、金丝带 `3473`（335×89）、19 关手写体标题 `3576`、19 关缩略图 `3621`（165×142）、星条+勋章 `3540`（7 帧，第 1 帧就是三颗空星）、关闭钮 `3450`（`butClose` 3 帧）、`TO BATTLE` 牌 `3556`（118×53，三帧分别是战役/英雄/铁人）、难度下拉 `4202 LevelSelectDificulty`（174×90，`NORMAL` 与箭头都烤在图里）、`REWARD/COMPLETED` 条 `3663`、规则块 `3634/3659`。位置不是猜的：`C:\Soft\kr_clips\ls_svg\DefineSprite_3664_LevelSelect\1.svg` 给出每个子件的 matrix，`m2` 真机帧上再用模板拟合复核（木牌原点 (76,118)，丝带 (114,-32) scale 0.9653/0.9203、标题 (170,-14)、星条 (46,58)、关闭 (506,16)、缩略图 (34,86)、难度框 (20,236)、模式钮底边 y=341、TO BATTLE (410,288)），面板整体与原版对齐误差 <2 px（`cmp_panel5.png`）。模式钮按 `LevelSelect.as` 的规则处理：战役未通关时英雄/铁人是锁帧（4/5），不是灰掉的真图。**剩余差距**：面板文字用系统字而非原版 Yikes 手写体，换行位置略有差异；HERO ROOM 用 idle 帧而非英雄头像帧；存档槽界面（`ref/03`）仍缺。**（本轮已补）**英雄/铁人模式的规则块 `3634/3659` 已按 SVG matrix 画在面板局部 (205.5,162.85)（`LevelRulesHeroic` 318×111 / `LevelRulesIron` 318×112，按关取帧），任务简报在非战役模式下换成 `Defense.as` 的 Locale 原文（`LEVEL_MODE_HEROIC_DESCRIPTION` / `LEVEL_MODE_IRON_DESCRIPTION`），`TO BATTLE` 与 `GAME MODE` 钮随模式换帧（`ph2_crop.png` / `pi_crop.png`）。

    **地图顶部 UI 对齐（本轮）**：音乐/音效钮真机模板匹配在 (56,13)/(92,13)，移植侧一致；星牌原来的 `y×0.9` 压扁是错的——按木纹像素做最小二乘拟合得到 **scale 1.0、原点 (498,-68)**（残差 7.7），`0/62` 文字改 21 号、位置 (571,55)（`cmp_plaque2.png`）。原版屏幕顶部中央那块半截灰色金属卡扣属于 `Map.as:179` 的 `§_-5t§`（`public dynamic class`，没有 symbolClass 链接，8022 张导出图里也没有），所以改用 `tools/build_map_top_clamp.py`：拿真机 1:1 帧对照我们自己的纯背景渲染做 matte（alpha 取色差、颜色用 unmix 复原），导出 `MapTopClamp.png`（176×18）画在 (244,0)，该区域与原版残差 3.24（`cmp_top3.png`）。
4. **（本轮已补）关卡背景点缀层**。`LevelN.as` 的 `init()` 用 `addBackground(new X(new Point(x,y)))` 撒背景元素，全 19 关共 66 个、11 类。这些类其实都登记在 `symbolClass/symbols.csv`（`§_-AV§`=1665、`§_-5e§`=1648、`§_-SC§`=1816、`BackgroundElementFish`=1839、`§_-GP§`=1954、`§_-S7§`=2212、`§_-OP§`=1842、`§_-KV§`=1844、`BackgroundElementMillBig`=1804、`BackgroundElementMillSmall`=1787；`§_-52§`=1840 是空符号，不画），按 id 直接导出，不用"按帧特征反查"。锚点规则来自 `§_-Hm§`/`BackgroundElementSheep`：元素以 Point 为自身原点、无额外矩阵，而 FFDec 帧 SVG 的根 `<g matrix(1,0,0,1,tx,ty)>` 满足 `(tx,ty) = -boundsMin`，所以 `png 左上 = P - (tx,ty)`；`BackgroundElementSheep` 还有 `scaleX=-1` 的随机镜像，按坐标哈希烘了一张镜像图集还原"半群朝左"的观感。全部由 `tools/build_background_elements.py` 生成（图集 `assets/sprites/Bg*.png`，表格 `src/data_backgrounds.h`），30 fps + 每元素固定相位播放。实机复核：拿原版 `06_l1_prebattle.png` 里的羊做模板匹配，最佳位移 **(0,0)**、残差 2.5~5.3，位置与原版逐像素同源。
4. **没有英雄系统 / 专精主动技**。原版 HUD 有英雄头像、`HERO ROOM`、`UPGRADES`、`ENCYCLOPEDIA`、`ACHIEVEMENTS`。
5. **教程流程缺失**。原版前三关有 `TutorialIntro` 分步教学（OBJECTIVE → 建塔 → 放兵），能 SKIP；我们直接开打。
6. **（已补）法术图标**换成原版 `PowerFireball` / `PowerReinforcement` 剪辑，并按原版只放两枚（闪电 `PowerLightning` 是内购技能，战役默认不出现）；开战前显示灰锁帧，开波后变可用帧。
7. **（已补）开战提示**：`preBattle_` 阶段不自动推进、`WAVE 0 / n`，右下是原版样式的羊皮纸气泡，点它开第一波；`--auto` 仍会在 1.5s 自动按下以便回归测试。

## 三、复现对照的方法

并排图：`build/Release/cmp_map.png`（左＝原版真机 `C:\Soft\kr_live\run_map1\m0.png`，右＝移植侧 `wm3.png`），`build/Release/cmp_map_diff.png` 是两侧像素差。关卡面板 `build/Release/cmp_panel5.png`（左＝原版 `m2.png`，右＝移植 `qa.png`，都是 700×600 原尺寸并排）：木牌/丝带/标题/星条/缩略图/难度框/三枚模式钮/TO BATTLE 位置一致。关卡内 `build/Release/cmp_l1.png`（左＝`ref/06_l1_prebattle.png`，右＝`ui4.png`）。
—— 整条交互链也能静默复现（`--click t,x,y` 可重复，走的是和真鼠标按下同一个 `HandleMenuClick`）：

```powershell
.\kingdomrush.exe --hidden --click 0.6,104,450 --click 2.4,545,432 --shot ui4 --shotat 5.0 --seconds 7
# 0.6s 点 Southport 旗（84×115 的旗面矩形判定）→ 面板 0.7s 上滑 → 2.4s 点 TO BATTLE → 第 1 关开打
```

HUD 对照：`build/Release/cmp_hud.png`（左＝原版 `ref/10_l1_archer.png`，右＝移植侧 `hud7.png`，同一关同一时刻的 HUD：木牌血/钱/波数、右上书/暂停/设置、底部底板 + 两枚灰锁法术 + 骷髅、羊皮纸开战气泡）。另一张 `cmp_prebattle.png` 是旧版对照（左＝`ref/06_l1_prebattle.png`，右＝`pre_l1.png`）。

地图素材的复现（全部来自 SWF，不手绘）：

```powershell
# 旗标/底栏/星牌/START HERE 图集 + map.png（内含抹掉 64/64 的扩散填充）
python tools\build_map_plate.py
python tools\build_map_assets.py
# 19 关标题与任务简报（Defense.as 的 Locale 表）
python tools\gen_level_text.py
# 原版真机地图与关卡面板
python tools\locate_map_widgets.py   # 把每个控件在真机上的落点量出来
```

```powershell
# 1) 重新编译注入版（会打出 compiled krTick/krShot True）
powershell -File tools\capshell\build_patch.ps1
# 2) 跑一遍：8s 等预载 → PLAY → 24s 等开场动画结束 → 开地图 → 进第 1 关 → 跳教程 → 抓两帧
python tools\capshell\play.py C:\Soft\kr_live\runNN --game C:\Soft\kr_live\game.swf --direct `
  --steps "w8;press|but_play;w24;map;w3;go|1|0;w3;pressi|0.0.8.7.2;w2;cap|a;w6;cap|b" --timeout 60 --idle 40
```

命令表与踩坑记录见 `tools/capshell/README.md`。

移植侧的静默截图（窗口 `visible=false`，不会弹到桌面上）：

```powershell
cd build\Release
.\kingdomrush.exe --hidden --map --shot wm3 --shotat 2.0        # 世界地图
.\kingdomrush.exe --hidden --panel 0 --shot p4 --shotat 2.0    # 第 1 关的关卡面板
.\kingdomrush.exe --hidden --level 1 --seconds 14 --shot lv1b --shotat 13
```

`--shot` 不会自动补 `.png`，要 `Copy-Item <name> <name>.png`。

## 12. 战斗内两块牌（本轮）——换成 SWF 真符号，逐像素对齐

之前 `START BATTLE!` 和 `BUILD HERE!` 都是自绘圆角矩形 + 自绘文字，所以在 diff 图里是两块成块的洋红（面积 6253 和 4798）。它们其实都是库里导出得到的正常符号：

| 类 | 符号 id | 帧 | 导出 cell | 源码实例化 | PNG 左上 |
|---|---|---|---|---|---|
| `FirstWaveSign` | **10154** | 9 | 136×53 | `Level.as:276 new FirstWaveSign(new Point(652,543))` | (561,493) = P − (91,50) |
| `SignBuildHere` | **389** | 9 | 144×54 | `Level1.as:228 new SignBuildHere(new Point(253,280), level)` | (180,230) = P − (73,50) |

- PNG 左上与 P 的偏移不是从 SVG 根 `matrix()` 推的（这两个符号有滤镜/阴影，FFDec 导出的位图 bbox 比 SVG viewport 大：10154 是 136×53 对 129.35×46.55，389 是 144×54 对 137.85×47.7），而是把导出的 PNG 直接按 alpha 掩膜贴到真机帧上搜出来的。
- `FirstWaveSign` 在 `Level.as` 里构造后 `visible=false`，`initTime=12` 帧后才显示；移植侧按 `levelFrame >= 12` 再画。
- `SignBuildHere` 只在第 1 关出现，玩家造出第一座塔后撤掉（`Level1` 里只有声明与 `destroyThis()`，实际撤除由造塔流程触发）。

验证（native 700×600，`--level 1 --shotat 6.0`，隐藏桌面出图 `nat3.png`）：把导出的 9 帧逐帧反向贴到**我们自己的抓帧**上，最佳为第 5 帧、位置分别是 (180,230) / (561,493)、残差 **1.95 / 1.47** —— 说明位置、尺寸、像素都对，和原版帧的差只是「播放到了不同动画帧」。

整图指标：mean diff **7.06 → 5.06**，`>28` 的像素 **39191 → 26272**。

剩下成块差异的性质：
- **HUD 数字/文字**：牌面是 SWF 真符号（10162 `Hud`，162×60，数字已离线清空），但数值是我们引擎字体画的，字形与原版内嵌字体不同 —— 要消掉必须把 SWF 内嵌字体导出成图集。
- **羊群朝左/朝右**：`BackgroundElementSheep` 构造时 `if (Math.random() > 0.5) scaleX = -1`，每次开局随机；移植侧用坐标哈希固定，所以单帧比对永远会有「某几只羊朝向不同」的差异，位置本身是 (0,0)。
- **星牌 0/62、开波旗**：同样是文字字体差异 + 状态相位。

## 13. 字体（本轮）——把 SWF 内嵌字体烘成图集，HUD 三位数字改用真字模

之前 HUD 的 `20 / 265 / WAVE 0/7` 是引擎默认字体画的，所以「字大了点」且字形完全不同。字号不是猜的：SWF 里 `Hud`(10162) 的三个动态文本框本身就是 `DefineEditTextTag`，标签里带着字体、字号、颜色、字距、对齐：

| 字段 | characterID | 字体 (fontId) | fontHeight | HTML `<font>` | 颜色 | 字距 | 定位 translate | 父级缩放 |
|---|---|---|---|---|---|---|---|---|
| 生命 `txtLives` | 10158 | Soho Gothic Pro (3454) | 320tw = 16px | size 16 | `#f3eccf` | 1.0 | (-4.45, 8.15) | 0.6776428 |
| 金币 `_-GA` | 10156 | Soho Gothic Pro (3454) | 320tw = 16px | size 16 | `#f3eccf` | 0.5 | (50.10, 8.00) | 0.6776428 |
| 波数 `txtWaves` | 10157 | Soho Gothic Pro Medium (3396) | 300tw = 15px | size 15 | `#c8ba9d` | 1.0 | (6.75, 31.70) | 0.6776428 |

⇒ 屏幕上实际字高 = 16 × 0.6776428 = **10.84px**（波数 15 × 0.6776 = 10.16px），这就是「我们写 16 号偏大」的根因。

做法：
- `ffdec -export font` 把 SWF 里的 12 个内嵌字体全导出成 TTF（`C:\Soft\kr_clips\fonts_all`，含 `3454_Soho Gothic Pro.ttf`、`3396_Soho Gothic Pro Medium.ttf`）。
- 新增 `tools/gen_font.py`：按需要的像素尺寸把 ASCII 32..126 逐字栅格化成横排网格图集（一个字一格），并把每字的 `cell/宽高/左留白/上留白/步进` 写进 `src/data_font.h`。当前烘了 4 套：`FontSGP11`(10.84→11)、`FontSGPM10`(10.16→10)、`FontSGP16`、`FontSGPM15`。
- `Game::DrawFontText(s, pen, font, color, tracking)`：按 `pen + (bx-1, by-1)` 贴每字格，并把位置取整到整像素（图集是 1:1，任何小数都会让 linear 采样发虚）。
- HUD 三处文字改成 `DrawFontText`，颜色/字距/字高全部照上面的表；`pen.x` 用真机帧上首字墨迹左边实测值（53 / 107 / 63）——比用 `bounds.Xmin` 推算的 39.3/93.8/50.5 各偏 ~13px，说明文本框定位还叠了父级偏移，实测更可靠。
- HUD 木牌：`DrawSprite("Hud", 0, {88,37})`（原 81,30）。验证：拿 `Hud` 图集的左右两段金属把（x<34 / x>=128）在真机帧和我们的帧里各做一次拟合，两边都落在 **(7,7)**、残差 6.35 / 5.19 ⇒ 木牌完全对齐。
- 右上三钮：中心改成实测的 **(579.5, 27.5) / (624.5, 27.5) / (669.5, 27.5)**、间距 45、scale 1.0（原 568/616/663 @ y37 scale 1.08，即「低了 9px」）。

结果（native 700×600，隐藏桌面抓帧 `nat8.png`）：整图 mean diff **5.06 → 3.88**，`>28` 的像素 **26272 → 19113**；HUD 区 9.39，右上三钮区 4.96。

已知残留：Soho 的数字步进我们按 TTF 取 7px/字，真机（Flash hinting 后）约 6px/字，所以 `265` 右边缘会溢出 2~3px；要完全消掉得把字距按 `真机实测/理论` 逐字重标定。

## 14. HUD 木牌：FFDec 位图导出丢 1px 描边 → 改为「参考帧取源 + 抹掉数字」

现象：我们画出来的 HUD 牌内圈没了那两道 1px 浅色描边、分隔条也没了高光，整块发闷。
根因：`Hud`(10162) 里的内框是子符号 **10155**，在 0.6776 缩放下 1px 描边被压到 0.68px，FFDec 的 `sprite:png` 栅格化直接把它糊掉了；改用 SVG + 6× 超采样重渲染也不是原样（丢渐变/混合层，颜色整体发灰，与真机残差反而更大：20.16 → 23.38）。

最终做法（保留原图像素，最可靠）：
1. 从真机参考帧 `ref/06_l1_prebattle.png` 直接取 `[7,7]-[169,67]` 这块（162×60），与旧图集配准得到偏移 **(7,7)**（左右金属扣件残差 5.19，木牌 chrome 残差一致）。
2. 牌面上有三个动态文本框的数字是"烤"在图里的，必须抹掉：live/cash 两行 14..27、wave 行 37..51 三块矩形，用同高度干净行的实测底色 **RGB(27.6,22.5,15.9)**（标准差异 4.9/3.6/1.0，即近乎纯色）填充，加 σ=1.5 的细噪点保住胶片颗粒感。
3. 透明度沿用旧图集的 alpha（外形与柔和投影完全一致），边缘不做任何重采样——所以贴回原位置后位置零误差。

结果：HUD 区 mean diff **8.59 → 6.77**，整图 **3.88 → 3.80**（`>28` 像素 19113 → 18442）。内圈双描边、分隔条上下高光、四角铆钉全部与原版一致。

经验：凡 FFDec `sprite:png` 导出后"细节线条丢失"的 UI 件（缩放 <1 的 1px 描边），不要试图用 SVG 重渲染补救（渐变/混合层会失真），直接从真机帧抠那块 + 抹掉动态文字最稳。

## 15. 法术冷却真值 / `--sdr` 发灰事故 / NEXT WAVE 气泡 / 波次勋章

### 15.1 法术冷却取 SWF 真值
`GameSettings.as`：`powers.fireball.coolDown = 80 * framesRate`（minDamage 30 / maxDamage 60 / range 100），
`powers.farmers.coolDown = 10 * framesRate`；`PowerFireball`/`PowerReinforcement` 构造时
`reloadTimeCounter = reloadTime`，所以**开局就是满冷却**。代码改为
`kFireballCooldown = 80.f` / `kReinforceCooldown = 10.f`，删掉波次旗下方自绘的倒计时数字（原版帧没有）。

### 15.2 抓帧全局发灰（重要，必须带 `--sdr`）
现象：所有抓帧对比度塌陷、最大通道只有 148，草地 `(211,184,87) → (133,129,99)`；
用 `b ≈ 0.35..0.44·a + 52..63` 拟合确认是"压到约 40% 再抬灰"。
逐项排除（注释掉新符号绘制仍灰、移走新图集仍灰）后定位到引擎侧：`DX12OutputMode::Auto` 在
`RequestHDR` 时自动建 HDR scRGB 交换链（`outputStatus = "HDR scRGB"`），抓帧读回该 back buffer 未做
PQ/scRGB→sRGB 映射。修法：`main.cpp` 加 `--sdr` → `outputConfig.mode = DXOutputMode::SDR`。
验证：`--sdr` 后取样点与事故前 `nat9.png` **逐像素相同**。**结论：此后所有对比抓帧必须带 `--sdr`。**

### 15.3 `SignCallNextWave`(386) 气泡
`Level1.as:144`：`indexWaves == 1 && mode == campaign` 时 `new SignCallNextWave(new Point(345,41), this)`。
图 218×56、9 帧；在 ref08 上逐帧 matte，最佳 frame 1、PNG 左上 (344,20)。拼成
`assets/sprites/SignCallNextWave.png`(1962×56)，绘制条件 `canCall`，帧 `lf % 9`。4× 对照几近一致。

### 15.4 波次按钮：图集 ico ≠ 整颗按钮，改为"真机帧烘焙"
`WaveFlag`(10132) 导出的 50×35 只是"骷髅 + **朝右**金属尖刺"的 ico，盘径约 30，且整体偏暗；
原版按钮是深黑圆盘 + 粗亮橙环（外径 32，中心约 (326,43)）+ 清晰灰白骷髅，盘径约 35。
试过 `DrawRing` 画橙环：颜色/软度参数下弧几乎不可见，残差 19.5 → 18.1 改善微弱，放弃。
最终做法（同 Hud 木牌）：从 ref08 直接裁 40×50（左上 (306,12)）作底，几何掩膜
（圆盘 r=17.8 心 (20,31) ∪ 尖刺 `|x-20.2| ≤ 1.0+0.22y`）作 alpha，存为
`assets/sprites/WaveMedallion.png`，`kSpriteSheets` 加 `{"WaveMedallion", 40, 50, 1, 1, 1, 0.5f}`
（**anchor 必须 0.5，写成 0 会整体右下偏半格**），`canCall` 时按 scale 1.0 / 整数位 (326,37) 贴图
（半像素会双线性糊掉），不可召唤时退回原 ico 旋转 −90°。
结果：勋章区残差 19.5 → **2.3**。

## 16. 第二层通知卡（NEW ENEMY）+ `CLICK HERE!` 气泡

### 16.1 真值
- `NotificationSecondLevelHolder.as`：`initNotificationPoint = (23,5)`（无英雄时），
  `notifiactionYDistance = 65`，第 n 张卡放在 `(23, 5 + 65n)`；第 1 张卡（n=1）即 `(23,70)`。
- 同一 `addNotification` 里，**仅在 `level.data.levelIndex == 0`** 时创建
  `SignNewNotification(new Point(85,100), level)` 并挂到 `level.bullets`，且 `signShowed` 只置一次。
- 卡片 `NotificationSecondLevel`（symbol **7378**）只在点击/关闭后销毁（`status == CLOSING` 才有 8 帧
  淡出计时），所以整场会一直挂着；`SignNewNotification`（symbol **378**，9 帧循环气泡）同生命周期。

### 16.2 尺寸陷阱（重要）
FFDec 直接导出的 7378 第 1 帧是 **82×86**，但舞台上的卡是它的 **1.24 倍**：
用黄色像素包围盒量，参考帧 x25..78 / y76..119（54×44），导出图 x26..69 / y20..54（44×35），
比例 1.227 / 1.257 ⇒ 统一 1.24。**导出 PNG 的尺寸不等于舞台尺寸时，先量包围盒求比例，再按比例烘焙。**
气泡 378 导出 158×41 与舞台 1:1（不需要缩放）。

### 16.3 落位与烘焙
- 卡片：82×86 ×1.24 → `NotificationCardBig.png`(102×107)，以 anchor 0,0 贴到 `(-7,51)`，
  使黄色包围盒落在 x25..78 / y76..119。
- 再把 Big 版的 alpha 当掩膜、颜色从 ref08 取（`alpha>=128 → 不透明`），烘成
  `NotificationCardBaked.png`(102×107)，同一落位 —— 这一步让卡片区残差从 **14.9 → 2.3**。
- 气泡：`SignNewNotification.png`(158×41×9 帧横排) 贴 `(80,79)`，帧 `lf % 9`。
- 实测：通知区 ROI(0..260 × 55..175) 残差 **30.9 → 3.06**，整图 7.25 → **5.77**。
- 触发：`UpdateWaves()` 里第一次 `StartWave(0)` 且 `levelIndex_==0` 时置 `notifActive_`。

### 16.4 未做
点击关闭卡片、点击后跳转百科对应词条（`NotificationSecondLevel.click → level.openEncyclopedia`）、
卡片悬停/按下三态、`NotificationClose` 关闭按钮、音效 `playGUINotificationPopup`。

## 17. 教程面板 TutorialIntro(370) 与通知卡交互

### 17.1 真值
- `Level.as:721`：`levelIndex == 0 && mode == campaign` 时 `gui.addChild(new TutorialIntro(new Point(0,0), this))`
  且 `level.pause(true)`。symbol **370**，55 帧，帧脚本停在 13 / 28 / 43 / 55
  （`addFrameScript(12,frame13, 27,frame28, 42,frame43, 54,frame55)`），即三页静态页 + 出场动画。
- 关闭（SKIP/最后页按钮）→ `destroyThis()`：`level.pause(true)`、播放关闭音效、生成
  `SignBuildHere(new Point(253,280))`。我们的 BUILD HERE / START BATTLE 本来就是这个时序，直接接上。
- 三页内容：Objective / Tower Construction / Basic Tower Types；第 3 页只有一个
  `Got it! I'M READY! NOW BRING IT ON!` 按钮，没有 SKIP。

### 17.2 导出与落位
FFDec 导出 830×616，但 symbol 在 PNG 内的注册点偏 (127,52) —— 以 ref05 的纸面矩形对齐验证：
导出帧纸面 x111..606 / y71..494，与 ref05 完全一致，所以按 `(127,52)` 裁成 700×600 后直接贴 (0,0) 即可，
**不需要缩放也不需要烘焙**（和通知卡不同：那个 symbol 内部是真有 1.24 缩放）。
`kSpriteSheets` 加 `{"TutorialP1/P2/P3", 700, 600, 1, 1, 1, 0.0f, 0.0f}`。

### 17.3 交互
- `tutPage_`：-1 关闭，0..2 = 三页；`ResetLevel()` 里按 `levelIndex_==0 && modeIndex_==0` 置 0。
- 每页的 SKIP / NEXT 是**烘在同一帧里的图**，位置随页变化，命中框按页各存一套
  （P1 NEXT 364..551×454..514 / SKIP 106..393×460..513；P2 NEXT 364..551×408..470 / SKIP 106..440×413..469；
  P3 只有 Got it 265..461×408..471，SKIP 置空）。
- 面板打开时吞掉所有其它关卡点击，并抑制 FirstWaveSign / SignBuildHere 的绘制。

### 17.4 通知卡交互
`NotificationSecondLevel.click` → `closeMe()`；点击卡片 (25..78 × 76..119) 或气泡 (88..231 × 82..114)
即 `notifActive_ = false` 并播点击音（原版此处还会打开百科对应词条，未移植）。

### 17.5 现状与残差
- 面板贴图 = 导出帧，除内部教学小地图外**逐像素一致**；小地图子符号相对纸面有 (2,-1) 的偏移
  （FFDec 扁平化精度），带偏移时该区残差 4.05，不带 14.62 —— 暂不单独补偿。
- 未做：进入/退出动画（第 1..12 帧与 out 段）、SKIP/NEXT 的 idle/over/press 三态、
  `TutorialIntro` 的 pause 行为（原版会暂停关卡）、百科跳转、通知弹窗音效。

## 18. 法术钮四态对齐（P0-1）：opening 锁门 / idle 就绪 / selected 红叉 / 真实冷却遮罩

### 18.1 真值来源
- `MenuBottom.as:38-39`（无闪电战役分支）：`MenuBottom` 位于舞台 `(0,543)`（`Level.as:275`），内部
  `PowerFireball` 局部 `(75,18)`、`PowerReinforcement` 局部 `(140,18)`。
  符号 6926/6915 注册点在 55×63 PNG 中心 `(27.5,31.5)`；在 ref06 上对闭门窗框做像素拟合，两钮精确左上角
  为整数 **(47,529)** 与 **(112,529)**（原码写 `(90,562)/(167,562)`，分别偏右 +15/+28px，蓝宝石中心偏 +14/+28px）。
- `PowerFireball`(6926) / `PowerReinforcement`(6915) 共 36 帧，标签（`tools/labels.json`）：
  `0 idle`（图标帧 0）、`1 refresh`（1..17 帧，索引 17 处 `frame18` 脚本 `stop()`）、`18 over`、`19 selected`
  （红叉）、`20 opening`（20..35 帧，**索引 20 = 灰石双门扉闭合浮雕**，PNG 21）。
- 锁门来源：战役第 1 关 `Level1.as` `power1=false, power2=false`，`Level.as` `§_-3v§` 里
  `if(power2) unlockPowerFireball(); if(power1) unlockPowerReinforcement()` 不会触发；
  火球与增援分别由波次预通知 `note1 == "NotificationPowerFireball"`（第 7 波索引 6）和
  `"NotificationPowerReinforcement"`（第 3 波索引 2）关闭时 `onExit()` 调 `unlockPower*` 解锁。
  因此 ref06/07/08 全程灰门是**未解锁的 opening 首帧**，不是冷却帧；冷却帧是 `idle` 图标叠暗色遮罩。
- 父类 `§_-B5§` 状态机：`unlock()` 后先等 `§_-GR§=15` 帧，再 `activate()` 播 opening，计 `§_-AP§=17` 帧后
  `isActive=true` 并进入 `§_-m§()`（`gotoAndPlay("refresh")` 播 1..17，停在索引 17）；就绪态 hover 播
  `over`(18)，移出回 `idle`(0)；选中 `gotoAndStop("selected")`(19)；再点已选中按钮 `§_-3J§::intro` 调
  `cancelPower` 取消选中；施法 `§_-79§()`：`gotoAndStop("idle")` + `notLoadedMask.visible=true`
  + `reloadTimeCounter=reloadTime`，每 tick `--reloadTimeCounter` 并把 `§_-48§.scaleY` 设为
  `reloadTimeCounter/reloadTime`（`§_-7U§` symbol **6842**，32×38 黑块，fill alpha=127/255≈0.498，注册点在底边中心）；
  倒数到 0 再 `§_-m§()` 播 `refresh`。原版**没有按钮下方的自绘进度条**，也没有选中圆环。
- 遮罩实例在按钮局部 `(0,14)`（即 PNG 局部 `(27.5,45.5)`）；`notLoadedMask` 实例 alpha=0.9（有效 alpha
  `0.9*0.498=0.448`），`§_-48§` 实例 alpha=1（0.498）。两层叠合后剩余亮度 `0.552*0.502≈0.277`，与原版冷却
  真机帧逐像素采样比值 `0.275` 一致。

### 18.2 做法
- 新增 `tools/pack_power_buttons.py`：用 FFDec 导出 6926/6915 全部 36 帧打成 6×6 图集（330×378），
  `data_sprites.h` 两条改为 `{55, 63, 6, 6, 36, anchorY=0, anchorX=0}`，左上角精确整数贴图。
- 新增 `PowerPhase { Locked, UnlockDelay, Opening, Refresh, Ready, Cooling }` + `PowerSlot` 复刻上述计数器。
- 解锁接入：`StartWave` 检查 `WaveDef.note1` 是否 `"NotificationPowerReinforcement"` / `"NotificationPowerFireball"`；
  `!preBattle_` 时按 `mode_->power2`（火球）/ `mode_->power1`（增援）解锁（对应 `§_-3v§` 的 `power1/power2` 分支）。
  提前召唤下一波时按剩余倒计时缩减处于 `Cooling` 的冷却秒数（对应 `menu.§_-d§` → `§_-9p§`）。
- 冷却绘制：在 `idle`(0) 上叠两块圆角 0 的黑矩形 `{0,0,0,114}`（notLoadedMask 全高）和 `{0,0,0,127}`（bar，高 `37.25*cd/cdMax`）。
  用原版真实冷却帧 `p_cool0` 反解拟合 4 条边界，最优为相对左上 `(dx, w, 底, 高)` =
  **`x = tl.x + 12.5`、宽 `31.25`、底 `tl.y + 46.0`、全高 `37.25`**（拟合内区误差 0.41）；删掉自绘底部 `DrawBar` 与选中 `DrawRing`，
  选中改画第 19 帧（红叉）。点击热区同步改为 `(47,529,102,592)` / `(112,529,167,592)`，未就绪不可选、再点可取消。
- `MenuBottom` 底栏落位由 `{350,571}` 改为 `{350,571.5}`（anchor 0.5 下使左上角正好落在整数 `(0,543)`，消除 0.5px 双线性糊边）。
- `capshell` 增强：`patch_block.as` 新增 `pressc <类名子串>`（无视坐标按类名首个匹配直接派发 MOUSE_DOWN/UP/CLICK）
  与 `hoverc <类名子串>`（派发 ROLL_OVER），解决 `PowerPointer*` 指针跟随 OS 光标、按坐标匹配不到导致无法注入施法的问题。
  用 `go 1 1`（英雄难度）+ `pressi 0.0.8.5.1`（MenuBottom `§_-2s§` 开战）+ `pressg PowerFireball` + `pressc PowerPointer`
  抓到了原版真实就绪 / 选中 / 冷却帧（`ref_h_ready.png` / `ref_h_sel.png` / `ref_p_cool0.png`）。

### 18.3 残差（700×600 1:1 native `--sdr`）
| 状态 | 对比参考 | ROI | 旧残差 | 新残差 mean / px>8 |
|---|---|---|---|---|
| 锁定双门（ref06 教程已关） | `ref/06_l1_prebattle.png` | (40..170, 524..596) | ~43.9（错位+错帧） | **0.018 / 0**（max 1.0） |
| 双钮就绪（图标帧 0） | 原版英雄真机 `h_ready` | (40..170, 524..596) | — | **0.104 / 21**（单钮 0.08 / 0.20） |
| 火球冷却（notLoadedMask+bar） | 原版英雄真机 `p_cool0` | 整钮框 (47..102, 529..592) | — | **0.41 / 12** |
| 火球选中（红叉帧 19） | 原版英雄真机 `h_sel` | 钮体 (47..102, 529..588) | — | 2.48（红叉中心框内 FFDec 子元件高光扁平化差异，位置 0 偏移） |

对照图：`build/Release/powers_cooldown_cmp.png`（每行左原版、右本工程，行序 锁定/就绪/选中/冷却）。

### 18.4 未做
- 施法指针 `PowerPointer*` 原版外观（当前仍是自绘范围圆环）、选中时 `MenuBottomPowerInfo` 说明面板、tooltip。
- 第 3/7 波的 `NotificationPowerFireball` / `NotificationPowerReinforcement` 大弹窗（`sendPauseNotification` 暂停 + `butClose` 关闭）
  本身尚未做；当前近似为对应波开始时直接解锁（故锁门态像素仍一致，解锁时点晚于原版的「弹窗关闭时」）。
- `SignNewPower`(382) 解锁后指向法术钮的气泡牌（P1-7）；闪电钮 `PowerLightning`（非 PC 闪电配置不显示）。
- 选中帧红叉内部高光可用真机帧小区域烘焙消掉（属嵌套子元件逐帧差异）。

## 19. 教程面板 P0-2：入场/翻页/关闭时序、PauseLayer 压暗与暂停、按钮三态与音效

### 19.1 真值来源
- `TutorialIntro.as`（symbol **370**，55 帧，SWF `FrameLabel` 实测只有 4 个：`0 in`、`12 enabled`、`27 enabled2`、`42 enabled3`，
  **没有 `"out"` 标签**；帧脚本索引 12/27/42/54 调 `stop()`）：
  - 构造时 `currentStatus = IN` 并播 `playGUINotificationOpen()`；`init` `gotoAndPlay("in")`，三个按钮子 MovieClip 停 `idle`。
  - `eFrameEvents`：`IN` 状态 `inTimeCounter` 计到 `inTime = 12`（12 个 30fps tick）后才给三个按钮加事件监听并进入 `ENABLED`。
    播头在索引 12 被 `frame13` 停住 → **入场播帧索引 0..12**。
  - NEXT（`§_-Lu`，`cid 270`，类名 `instructionsStep1ButOk_913`）点击 `§_-3Q§`：`++§_-97§`（页计数立即 +1），
    若 `§_-97§ <= 1` 播 `playGUINotificationOpen()`，若 `>1`（第 2 次 NEXT 去第 3 页）**不播音效**并移除 NEXT 的全部监听、
    移除 SKIP（`§_-CU`，`cid 276`，`instructionsButSkip_914`）的 ROLL_OVER/ROLL_OUT/MOUSE_DOWN/MOUSE_UP（SKIP CLICK 保留但页 3 已移除 SKIP）。
    `this.play()` 依次播到索引 27（P1→P2 索引 13..27 共 15 帧）、42（P2→P3 索引 28..42 共 15 帧）。
  - SKIP（`§_-CU`）与页 3 GotIt（`butNext2`，`cid 281`，`instructionsStep3ButOk_915`）点击 → `currentStatus = OUT`，`§_-4z§()` 里
    `gotoAndPlay("out")`（标签不存在）；`eFrameEvents` 在 **OUT 的下一个 ENTER_FRAME 立刻 `destroyThis()`**（`outTime=18` 根本没比较，
    即只过 1 tick 就销毁，不播完整 out 段）。`destroyThis()` 调 `level.pause(true)`、播 `playGUINotificationClose()`、
    在 `(253,280)` 生成 `SignBuildHere`（START BATTLE 牌）。
  - 三钮子符号均只有 3 帧，标签 `0 idle / 1 over / 2 press`；每个子 MovieClip 由 `ROLL_OVER`→`over`（音量 0.6 的
    `playGUINotificationOver`，即 `Sound_NotificationPaperOver`）、`ROLL_OUT`→`idle`、`MOUSE_DOWN`→`press`、`MOUSE_UP`→`idle`。
- `Level.as:587` `pause(param1=true)` 是**开关切换**：未暂停时 `block()`（在 `gui` 里加 `PauseLayer` `§_-Ja§`）并置 `LEVEL_PAUSED`；
  已暂停时再调则 `§_-6I§()` 隐藏遮罩层并置回 `LEVEL_NORMAL`。`LEVEL_PAUSED` 下 `Level` 主循环跳过 `updateEntities` / `menu.updateMenu` 等。
  `Level.as:721` 第 1 关战役先 `level.pause(true)` 再 `gui.addChild(TutorialIntro)`，所以遮罩层在 `gui` 内位于 HUD/底栏之上、教程面板之下。
- `PauseLayer.as`：纯黑 `700×600` 矩形，`show()` 用 `fl.transitions.easing.Strong.easeOut`（5 次方 `(t/20-1)^5+1`）在 **20 帧**
  从 alpha 0 淡入到 **0.25**，`hide()` 在 20 帧从 0.25 淡回 0（Strong.easeOut 初速极陡，关闭 2~3 帧后几乎回到 0）。真机 ref05 与
  `runT2/p1_idle` 草地采样 `(114,140,35) → (85,105,26)`（恰好 ×0.75）验证。
- 子按钮在 `TutorialIntro` 内 `getChildAt` 索引（由 SWF 时间轴 depth 计算并经真机 `tree`/`evp` 验证）：P1/P2 的 NEXT=1、SKIP=2；
  第 3 页 `butNext2`=1（depth 16）。根影片到 `TutorialIntro` 路径实测为 `0.0.8.7`（`0.0.8.7.2` 即 SKIP）。

### 19.2 落位与遮挡规律（新发现）
- 之前 `TutorialP1.png` 画在 `(0,0)`，相对真机整页偏了 `(+2,-1)`：统一画在整数左上角 **`(-2, 1)`**（等价于 830×616 原始导出
  裁 `(127,52)` 后左上角贴 `(-2,1)`，即原图像素 `(x,y)` → 舞台 `(x-129, y-51)`）后，三页 `TutorialP1/P2/P3` 与真机页的不透明像素
  平均差均降到 **3.58~3.84**（此前直接比 12+）。
- 按钮在 `TutorialIntro` 时间轴里 depth 很低（6/11），**顶部约 14~30px 被前景纸面/图元遮挡**：单独导出的按钮 PNG 整张贴上去会把
  上方不该出现的蓝条盖住纸面。因此悬停/按下覆盖层用 `Frame` 子矩形只画按钮未遮挡的下段，`idle` 不覆盖（沿用整帧里的原 idle 按钮）。
  由原版真机 over/press 帧与按钮导出 PNG 配准得精确整格左上角与裁切行 `cropY`：
  - NEXT：`TutBtnNext`（188×71，2 帧 over/press），P1 格左上角 `(362,447)` `cropY=24`，P2 为 `(362,403)` `cropY=24`；
  - SKIP：`TutBtnSkip`（188×84），P1 `(172,435)` `cropY=33`，P2 `(172,391)` `cropY=33`（P1→P2 整钮平移严格 −44px）；
  - GotIt：`TutBtnGotIt`（198×89），P3 `(263,389)` `cropY=24`。
- 命中框按真机可见按钮实体收紧（替换旧版过宽的 106..393 SKIP 框）：P1 NEXT `(363,460,550,514)` / SKIP `(174,461,360,512)`；
  P2 NEXT `(363,416,550,470)` / SKIP `(174,417,360,468)`；P3 GotIt `(264,411,460,472)`。仅当 `ENABLED` 且播头停在 12/27/42 时响应点击。

### 19.3 工具链改动（不碰前台桌面）
- `tools/build_tutorial_assets.py`：把 370 的索引 0..43（共 44 帧：入场 0..11、P1 静态 12、过渡 13..26、P2 静态 27、过渡 28..41、P3 静态 42、
  出场首帧 43）按 `(127,52)` 裁成 700×600，打成两张 4 列图集 `TutorialA`(24 帧) / `TutorialB`(20 帧)（替代 `TutorialP1/P2/P3`），
  另打 `TutBtnNext/TutBtnSkip/TutBtnGotIt` 三张 2 帧 over/press 图集。三张音效从 SWF 导出的 flv 经 ffmpeg `libopus -b:a 24k` 转码为
  `assets/snd/notifOpen.opus`（symbol 116）、`notifClose.opus`（symbol 117 `§_-Qm§`）、`notifOver.opus`（symbol 115）。
- `main.cpp` 新增 dev 测试参数 `--hover x,y`（内部鼠标位置覆盖）与 `--press`（内部左键按住覆盖），配合隐藏桌面抓 hover/press 不碰用户鼠标。
- `capshell`：`patch_block.as` 新增 `evp <MouseEvent常量名> <子索引路径>`（内部用 `flash.events.MouseEvent[常量名]` 取驼峰事件串，
  之前直接传 `"CLICK"` 大写不触发监听）与 `pressc`/`hoverc`；`play.py` 加 `--gap` 控制命令间隔。
- 运行时行为：`Tick()` 顶部 `if (tutPage_ >= 0) return;` 实现关卡暂停（`LEVEL_PAUSED`），`UpdateTutorial(delta)` 以 30Hz 推进播头、
  PauseLayer 透明度与按钮 hover/press 状态（不在 `Draw()` 改状态）；`DrawTutorial()` 在 `DrawScene` 末尾（`DrawPowers()` 之后）统一画
  压暗矩形 + 面板 + 按钮覆盖。第 2 次 NEXT 不播 open 音效、hover 进入播 0.6 音量 over 音效、关闭销毁时播 close 音效（音量均按 AS 常量 1.0 / 0.6）。

### 19.4 残差（700×600 native `--sdr`，与原版真机 `runT2` 同状态帧对比）
| 状态 | 对比原版帧 | 指标 | 结果 |
|---|---|---|---|
| 第 1 页静态（含压暗背景） | `p1_idle`（亦与 ref05 一致） | 全图 mean diff / 草地像素 | **2.76** / `(85,105,26)` 完全一致（改动前 18.36） |
| NEXT 点击进第 2 页静态 | `p2_idle` | 全图 mean | **2.54** |
| 再点 NEXT 进第 3 页静态 | `p3_idle` | 全图 mean | **2.65** |
| 点 GotIt 关闭后 1.1s | `after_close1` | 全图 mean / 草地像素 | **2.17** / `(114,140,35)`（压暗已退、恢复关卡） |
| P1 NEXT `over` | `p1_next_over` | 按钮 ROI mean | **2.90** |
| P1 SKIP `over` | `p1_skip_over` | 按钮 ROI mean | **3.37** |
| P1 NEXT `press` | `p1_next_press` | 按钮 ROI mean | **3.26** |

对照图：`build/Release/tutorial_buttons_cmp.png`（三行 NEXT over / SKIP over / NEXT press，左原版右本工程）。
复现抓帧时间参考：本工程加载完成后关卡约 1.8~2s 才创建教程，脚本点击翻页用 `3.0 / 4.2 / 5.4s` 较稳（早 2.2s 的点击会落在 IN 未 ENABLED 窗口内，与原版一致——原版 12 帧内未挂监听同样不响应）。

### 19.5 未做
- 页 1 内嵌教学小地图内部仍比原版纸面偏移（FFDec 扁平化子元件位置精度，非面板级偏移；面板纸面与文字已对齐）。
- 关卡 `LEVEL_PAUSED` 期间除逻辑 tick 外的细粒度特效/音效冻结（战役第 1 关教程本就在 `preBattle_`，无敌军推进）。
- 教程期间关卡的背景音乐/环境音开关（原版 `pause(true, param2=true)` 会 `stopAllFxSounds`）。

## 20. 二层通知卡（NotificationSecondLevel）P0-3：hover 辉光态、open/close 缩放序列、气泡生命周期与音效

### 20.1 源码复核（纠正交接文档两处假设）
- `NotificationSecondLevel.as`（symbol **7378**，仅 **1 帧**，内部子元件 `notificationBase` 位于 depth 1，`cid=7377` 矩阵为单位阵）：
  - `notificationClose = new NotificationClose()`（symbol **7348**，14.3×14.3 小圆叉，3 帧 idle/over/press）放在卡片局部 `(2,41)`，
    构造函数里设 `this.notificationClose.visible = false`，且**全工程源码再没有任何地方把它设为 `true`**。Flash 不可见对象不接收鼠标事件，
    因此原版此版本的卡片**根本没有可见/可点的关闭小叉钮**（交接 P0-3 预期的小叉外观不适用）。
  - 卡片主体监听器全挂在 `notificationBase` 上：`ROLL_OVER`→`notificationBase.gotoAndStop("over")` 并播 `playGUIMouseOverCommon()`
    （音效串 `"gui_mouse_over_tower_common"`，symbol **209** `Sound_GUIMouseOverTowerIcon`，音量 `V_FX_GUI_SOUNDS_LOW = 0.4`）；
    `MOUSE_DOWN`→`"press"`，`MOUSE_UP`→`"over"`，`ROLL_OUT`→`"idle"`（但若命中 `notificationClose.hitTestPoint` 则跳过）。
  - 点卡片主体 `click()`（`status == NORMAL`）：先调 `notificationSign.closeMe()` **立即销毁 CLICK HERE 气泡**（`SignNewNotification` symbol 378，
    9 帧循环气泡本身无任何点击监听、只在卡片点击或关卡销毁时关闭），再 `level.sendPauseNotification(pauseNotification)` 开百科暂停大弹窗
    （`Level.as:1419`：`pause(true)` + 加入 `gui`）。百科弹窗关闭时由 `NotificationEnemyGoblin` 等的 `onExit()` 调
    `notificationHolder.closeSelected()` → 对选中卡片执行 `closeMe()`。即完整生命周期是「点卡片开百科 → 关百科 → 卡片才 closeMe」。
  - `closeMe()`：`removeNotification(position)` + `notificationClose.visible=false` + `status=CLOSING` + `notificationBase.gotoAndPlay("close")`；
    `update()` 中 `outTimer = 8`（`if (outTimerCounter < 8) ++counter else destroyThis()` → **第 9 个 tick 才销毁**）。
    注入实测 `evp CLICK` 到不可见的 `notificationClose`（路径 `0.0.8.0.0.1`）触发 `closeMe()` 后，卡片消失而 **CLICK HERE 气泡仍留在原地循环**
    （`runN2/cl_a..c` 已证实 `closeMe` 本身不关气泡）。
  - 卡片首次出现时在 `NotificationSecondLevel` 构造函数播 `playGUINotificationPopup()`（音效 `"gui_notification_popup"`，symbol **113**
    `Sound_NotificationSecondLevel`，音量 `0.4`）。

### 20.2 `notificationBase`（symbol 7377，22 帧）帧标签与真机状态
- SWF 标签：`0 open`（索引 0..10 共 11 帧打开动画）、`11 idle`、`12 over`、`13 press`、`14 close`（索引 14..21 共 8 帧关闭段）。
- FFDec 对 7377 的扁平 PNG 导出受内部 `type` / `portrait` 子时间轴帧位置影响，部分帧画成了 TIP/ALERT 图标（非运行时的哥布林 NEW ENEMY），
  因此静态 `over`/`press` 外观继续采用**真机帧烘焙**（与 §16 方法一致）：
  - 真机 `over`（`runN1/n_over`，对卡片 `notificationBase` 注入 `ROLL_OVER`）相对 `idle` 有白色外发光，黄标包围盒从 `54×43` 变为 `60×47`（中心固定在舞台 **`(51.5,97)`** 的 1.1 倍放大）；真机 `press` 与 `idle` 几乎相同（内部差 1.06，视觉上即 idle）。
  - 用原 `NotificationCardBaked`（102×107，左上 `(-7,51)`）的 alpha 加外扩光晕掩膜，颜色取 `n_over` 像素生成 `NotificationCardOverBaked.png`。
    在干净草地底图上模拟合成对原版 `n_over` 卡片 ROI `(0..95, 50..135)` 残差 **2.38**（未悬停 idle 卡同区基线 25.17；单纯把 idle 卡贴图缩放 1.1 的方案是 15.2，被否）。
- 缩放动画参数直接取 `7377` SVG 中子节点 `7376` 每帧矩阵的 scale（不手造曲线）：
  - `open` 索引 0..10：`0.8, 0.9, 1.0, 1.1, 1.125, 1.15, 1.0667, 0.9833, 0.9, 0.95, 1.0`；
  - `close` 索引 14..21：`1.0, 1.05, 1.1, 1.025, 0.95, 0.875, 0.8, 0`（索引 21 的 SVG 里没有 `7376` 节点 → 缩放 0 不可见）。
  运行时以 30Hz 推进 `notifOpenTick_`（0..11）与 `notifCloseTick_`（>8 销毁卡），非整数 scale 绕实测舞台缩放中心 `(51.5,97)` 摆位；整数 1.0 保持左上角 `(-7,51)` 不糊边。
- 音效新增 24kbps Opus：`notifPopup.opus`（symbol 113，卡片出现播 0.4 音量）、`mouseOver.opus`（symbol 209，卡片 hover 进入播 0.4 音量）。

### 20.3 交互与残差（700×600 native `--sdr`）
- 行为：第 1 关首波开始 → 卡片与气泡一起出现（带 open 缩放与 popup 音效）；hover 卡身显示 `OverBaked` 辉光放大态（`press` 用 idle 外观）；
  点击卡身 → 气泡立即消失 + 卡片进入 `closeMe()` 8 帧缩放退场（约 9 tick 后移除）并播 open 音效。气泡不可点击关闭（与原版一致）。
  顺带补上了 `ResetLevel()` 对 `notifActive_/notifBubble_/notifStatus_` 等字段的重置（旧版重开关卡可能残留卡片状态）。
- 实测结果（与原版 `runN1` 同状态帧比，ROI `(0..95, 50..135)`）：
  - 卡片 `idle` 对原版 `n_idle`：**mean diff 2.976**；
  - 卡片 `over`（`--hover 50,95` 抓帧）对原版 `n_over`：**mean diff 1.743**；
  - 点击卡身后：卡片原位置恢复草地，气泡像素也变回草地（均正确消失）。
- 对照图：`build/Release/notif_card_cmp.png`（四行依次：原版 idle、本工程 idle、原版 over、本工程 over）。

### 20.4 未做
- 点击卡片打开的大百科暂停弹窗（`NotificationEnemyGoblin` 等 `sendPauseNotification` 弹窗与百科跳转）及弹窗关闭后 `closeSelected()` 回关卡片：
  当前因百科弹窗未移植，点卡片直接关气泡并对卡片执行 `closeMe()`。
- 多卡片并存时移除一张后其余卡片 `moveTo` 0.7s 上移补位（当前运行时只生成第 1 张哥布林卡）。

## 21. 敌人逐帧动画 P1-4：复核图集干净度、30Hz 时间轴播头、朝向规则与尸体生命周期

### 21.1 先纠正 HANDOFF P1-4 的过时描述：图集本身已全部是干净帧
- 用新写的 `tools/strip_enemy_effects.py` 直接从原 SWF 剥离敌人时间轴上的 `effect_*` / `debuff_*` 子剪辑放置标签
  （共 11 个名字：`debuff_Cursed/Poison/rage/shield`、`effect_Healing/HolyStrike/Net/Sniper/TeslaHit/burn/stun`；
  依据 `EnemyCommon.as:408-475` 它们运行时全部 `stop()` 在 `"off"` 空白帧，FFDec 静态导出推进子时间轴才把它们画上去）。
  剥离时只按精确 depth（固定字节偏移读取）删除对应 `PlaceObject2/3`（含后续 Move）和 `RemoveObject`，不改动其他标签字节。
- 生成全敌人干净 SWF `build/enemies_clean.swf`（55 个 sprite，剥离 1028 个叠加标签），一次 FFDec `-selectid` 导出干净帧。
  与当前 `assets/sprites/Enemy*.png` **逐格比较全部 53 种已打包敌人图集，结果全部 CLEAN（0 帧差异）**——此前 `batch` 脚本已经把图集洗干净了，
  真正的问题在运行时的动画播放参数与死亡尸体逻辑，而不在贴图。图集 PNG 与对应 cell 尺寸未改动。

### 21.2 源码真值（`Enemy.as` / `EnemyGoblin.as` 等）
- 舞台 fps = **30.0**（`labels.json` meta），敌人本体是原生 MovieClip：`getFacing()` / `chargeAttack()` / `dead` 用 `gotoAndPlay` 播放时间轴。
  走路各段帧在 SWF 里已按「每姿势两帧」排好（实测干净帧 `f0==f1, f2==f3, ...`），所以正确播放推进是 **30Hz 每 tick 前进 1 帧**，
  原代码用 `int(e.animT * 15.f) % count`（15 poses/s 再取模）等于又慢一倍，且方向/段切换时没有 `gotoAndPlay` 的重置行为。
- **帧脚本语义决定区间开闭**（由 `addFrameScript` + 方法体精确生成，见新脚本 `tools/gen_enemy_clips.py`）：
  - `walkingEnd` 类帧（如 Goblin 索引 21）脚本体是 `gotoAndPlay("walking")`——Flash 在进入该帧执行脚本时立刻跳回段首，
    **该脚本帧本身不被渲染** → 循环段可见帧数为 `scriptIdx - labelStart`（Goblin `walking` = 索引 `0..20` 共 21 帧，`walkingUp` = `22..42`，`walkingDown` = `44..64`）。
  - `idle` / `fightingEnd` / `deadEnd` 处脚本体是 `stop()`——播头停在该帧并渲染它 → `fighting` 含末帧（如 Goblin `67..81` 共 15 帧，播完停在 81）、
    `dead` 含末帧（`105..119` 共 15 帧，播完停在 119）。
  - 旧 `kClips` 多处区间不符（如 Wolf `dead` 旧 `{68,13}` 截断在 85 之前，新表 `{68,18,false}`；飞行单位 `fighting`/`idle` 缺标签时原表给 `{0,0}`）。
- **方向与翻转 `getFacing()`**（`Enemy.as:530`）：
  `a = round(atan2(-dy, dx)*180/PI)`（负数 +360）：
  - `55 < a < 135` → `walkingUp`（`scaleX` 保持上一方向值不变）；
  - `135 <= a <= 240` → `walking` 且 `scaleX = -1`（向左）；
  - `240 < a < 315` → `walkingDown`（`scaleX` 不变）；
  - 其余 → `walking` 且 `scaleX = +1`（向右）。
  只有方向状态变化时才 `gotoAndPlay` 重置段内播头。替换旧版 `dirY < ±0.45` 近似阈值。
- **死亡与尸体（`Enemy.as` `onFrameUpdate` / `deadTime`）**：`isDead` 后第一次 `onFrameUpdate` `gotoAndPlay("dead")`，
  `dead` 播到末帧 `stop()` 停住，`deadTimeCounter` 到 `deadTime` 才 `destroyThis()`。`deadTime` 默认 **50**（30fps 下 1.67s），
  子类覆盖（已提取进 `data_clips.h` 每行最后一列）：`Wolf/WhiteWolf/WolfSmall/OrcWolfRider = 15`、`BossGoblinChieftain/TrollBoss/YetiBoss = 90`、
  `Juggernaut/RottenBoss = 200` 等。旧代码 `DrawScene` 直接 `if (!e->dead)` 过滤死亡敌人，导致敌人一死立刻消失、从不播死亡段。

### 21.3 运行时实现（不在 `Draw()` 改逻辑）
- `Enemy` 新增预计算字段 `animSeg_/animTick_/frame_/scaleX_/dirState_/deadTicks_/showCorpse_`；`UpdateEnemyClip()` 在 `Tick()`（30Hz）里更新播头与缓存帧号，
  `DrawEnemy` 只读 `e.frame_` / `e.scaleX_`。
- 走路段按 `count` 循环；`fighting` 段播一次后停在末帧（或回 `idle`），每次攻击出手（`atkTimer` 重置时置 `animSeg_=-1`）重播一次（对应 `chargeAttack`）。
  无 `fighting` 标签的飞行单位回退到走路段；无 `idle` 回退到段末帧。
- `KillEnemy` 置 `deadTicks_=0`、`showCorpse_ = !escaped`、`hitFlash=0`；死亡敌人继续留在 `enemies_`（**不 erase**，避免 `Shot`/`Soldier` 里的裸 `Enemy*`
  指针悬空），在 `UpdateEnemies` 顶部推进 `deadTicks_` 与 `dead` 段播头（停最后帧），满 `deadTime` 后 `showCorpse_ = false` 不再绘制（逻辑对象仍按原逻辑保留）。
- `DrawScene` 把 `!e->dead || e->showCorpse_` 加入 y 排序绘制列表；尸体不画血条、不带中弹提亮/减速燃烧染色。
- 去掉原来自造的 `sin(animT*9)` 上下浮动和阻挡黄光圈（原版敌人位置就是路径点，动作由逐帧贴图表现）。
- **半像素糊边修复**：奇数宽 cell（如 45px）配 `anchorX=0.5` 使左边缘落在 `.5` 像素上，linear 采样横向发虚（中弹哥布林局部残差 ~18）。
  现先算整数左上角 `tl = floor(pos - anchor*cell + 0.5)`，正向用 `Frame anchor=(0,0)` 画在 `tl`，翻转用 `anchor=(1,0)` 画在 `tl+cellW`、scale `(-uiScale_, uiScale_)`，
  两种朝向都精确落在整数像素且翻转不漂位。
- 旧的 `kEnemyPoses`（`data_sprites.h` 中未被代码引用的次表，数值如 `walkingUp 38` 与 SWF 标签 22 不符）未被 `game.cpp` 使用，保持原样未动。

### 21.4 实测验证（700×600 native `--sdr` 隐藏桌面抓帧）
- 干净哥布林走路帧对抓帧像素做全不透明像素模板匹配：
  - 走路下行段（非提亮）：frame **55** 匹配残差 **mean = 0.0**；另一张 frame **0** 匹配残差 **mean = 0.0**；frame 53 在 `cm=1.9` 中弹提亮态下匹配残差 **0.41**。
  - 修复半像素落位前同区域走路帧最小匹配残差约 **18~21**，取整并精确落 `anchor(0,0)` 后降到 **0.0**。
- 尸体段（`dead` 105..119 后段躺地姿势）在塔击杀抓帧中匹配残差 **mean = 0.0**，尸体平躺路面且无血条、无提亮，约 1.67s（狼类 0.5s）后按 `deadTime` 消失。
- 对照图：`build/Release/enemy_anim_cmp.png`（左：原版 ref07 哥布林，中：本工程干净走路哥布林，右：本工程尸体帧）。

### 21.5 未做 / 说明
- 中毒/灼烧/冰冻/眩晕等 `effect_*`/`debuff_*` 叠加特效剪辑本身未接到运行时（当前用短暂颜色 tint 表示减速/燃烧；叠加层已验证位置与素材可另建干净特效表）。
- `EnemyDemon` / `EnemyVeznan` 等特殊死亡自爆/多段死亡覆盖（`explodeDamageTime`）未单独移植，统一按 `deadTime` 播 `dead` 段。
- 飞行单位若被 `blocker` 阻挡属另一玩法规则（原 KR 飞行不被近战士兵阻挡，本工程阻挡逻辑本次未改）。

## 22. HUD 数字与 WAVE 行步进标定（P2-11）：消掉 ~10% 过宽字距与右溢出

### 22.1 问题
`DrawFontText` 按 `x += g->adv + tracking` 逐字推进（`g->adv` 已是栅格化图集字宽），而原调用还在上面加了正的 tracking
（lives/wave 传 `+0.6776`、cash 传 `+0.3388`）。`FontSGP11` 烘焙出的数字 `adv` 被取整为 `2/5=7`、`6/0=8`，叠加正 tracking 后步进达 `7.7~8.7px`，
导致 `265` 右溢出、`20` 间距 8px。原版实测（`ref/06_l1_prebattle.png`）：
- `20` 数字左墨迹列在 **53、59**（步进 6）；`265` 在 **107、113、120**（步进 6、7）。
- `WAVE 0/7` 各字符左墨迹在 **W=63, A=73, V=80, E=87, 0=99**，`/` 与 `7` 在 106..115。

### 22.2 标定方法与数值
- 字形格内墨迹左边 `inkLeftInCell` 从 `FontSGP11.png` / `FontSGPM10.png` alpha 实测：`FontSGP11` 数字均在格内第 **2** 列（`bx=0, by=1, cellW=11, cellH=10`），
  `DrawFontText` 画格左上角在 `floor(x + bx - 1 + 0.5)`，故墨迹左列 = `floor(x - 0.5) + 2`。WAVE 字体 `FontSGPM10` 的 `W/A/V` 在格内第 1 列、`E/0/7` 在第 2 列、`/` 在第 1 列。
- 按上述精确取整公式直接对齐目标墨迹列：
  - lives `pen = {52.f, 23 - inkTop}`，`tracking = -1.0f` → `2` 格左落 51 → 墨迹 53，`0` 格左落 57 → 墨迹 59（与 ref06 完全一致）；
  - cash `pen = {106.f, 23 - inkTop}`，`tracking = -1.0f` → `2/6/5` 格左依次落 105 / 111 / 118 → 墨迹 **107 / 113 / 120**（与 ref06 完全一致）；
  - WAVE 行 `pen = {63.2f, 46 - inkTop}`，`tracking = 0.25f`（保留双空格 `"WAVE  %d/%d"`）→ `0` 墨迹落 99、`W/A/V` 落 63/73/80（E、7 差 1px 内）。

### 22.3 残差变化（对 ref06 同预战画面）
| ROI | 改前 mean diff | 改后 mean diff |
|---|---|---|
| lives 数字框 (48..70, 18..32) | 38.49 | **10.08** |
| cash 数字框 (104..130, 18..32) | 48.08 | **14.35** |
| wave 文字框 (60..118, 43..57) | 32.79 | **19.18** |
| HUD 左上整区 (0..170, 0..70) | 6.61 | **3.89** |

- `lives` 与 `cash` 所有数字左墨迹列已逐个对齐真值；残留主要是栅格化字形与 Flash 矢量字体内部笔画的 1px 抗锯齿/明度差。
- 对照图：`build/Release/hud_font_cmp.png`（三行自上而下：ref06 原版、改前 t_closed、改后 hud_font）。

## 23. `SignNewPower`(382)「NEW POWER!」气泡牌（P1-7 之一）与法术可点选时点微调

### 23.1 真值来源
- `NotificationPowerReinforcement.as` `onExit()`：关闭增援解锁大弹窗时创建 `new SignNewPower(new Point(140,527), level)` 放进 `level.decals`
  （无闪电战役分支；有闪电时在 `(107,527)`）。`NotificationPowerFireball.as` `onExit()`：火球对应 `new Point(75,527)`（`powerSign` 已存在时改其 x/y）。
  因此该气泡只在 **`Level1`**（第 1 关）由这两处 `onExit` 生成，英雄/铁人模式开局 `§_-3v§` 直接 `unlockPower*` 不会生成它。
- `SignNewPower.as`：symbol **382**，9 帧循环 MovieClip，`onFrameUpdate` 为空（按原生 30fps 循环播 9 帧），`closeMe()` 直接 `destroyThis()`。
- 关闭时机：`§_-B5§::§_-Cj§`（法术选中指针时）里 `if (level.data.levelIndex == 0 && Level1.powerSign != null) Level1.powerSign.closeMe()` ——
  点任意一个**可施放且非取消**的法术钮生成施法指针时关闭该气泡；取消选中（`cancelPower` → `§_-P§`）不关气泡。`powerSign` 也随关卡销毁清理。
- z 序：`decals` 在 `gui`/`MenuBottom` 之下，气泡底部尖角落在底栏/法术钮上层区域下方。

### 23.2 实测落位与素材
- `capshell` 新增 `mkpowersign <x> <y>` 调试指令（在 `Defense` 里按 `onExit` 同样的参数 `new SignNewPower` 并挂到 `_lv.decals`），在隐藏桌面抓得原版两张落位帧。
- 用 FFDec 导出的 144×54 九帧 PNG 与原版真机帧配准：
  - 锚点 `(140,527)` → PNG 整数左上角 **`(113,477)`**（偏移 `(-27,-50)`）；
  - 锚点 `(75,527)` → PNG 整数左上角 **`(48,477)`**（同一偏移 `(-27,-50)`）；
  - 帧内容 alpha>250 像素平均差 **4.25**（配到循环中的帧 6，气泡本身有轻微循环位移）。
- `tools/pack_sign_new_power.py` 打包 `assets/sprites/SignNewPower.png`（`1296×54`，9 列 1 行，每格 144×54，`anchor=(0,0)`）。
- 运行时：第 1 关 `note1` 为 `"NotificationPowerReinforcement"` 的波次解锁增援时置 `powerSignLeft_=113`，
  `note1` 为 `"NotificationPowerFireball"` 的波次解锁火球时置 `powerSignLeft_=48`；`powerSignActive_` 时以 `lf%9`（`lf = int(levelTime_*30)`）贴到 `(powerSignLeft_, 477)`。
  在 `DrawPowers()` 里先画气泡、再画 `MenuBottom` 底栏与法术钮（复刻 `decals` 在 `gui` 下方的层叠关系）。点选法术进入 `pendingPower_` 时关闭气泡。

### 23.3 顺手修正：法术钮 `isActive` 可点选时点
`§_-B5§::onFrameUpdate` 在 opening 计数（`§_-AP§=17`）结束的那一 tick 就置 `isActive = true` 并立刻调 `§_-m§()` 播 `refresh`；
`§_-Cj§` 的门槛是 `isActive && §_-FS§`（`§_-FS§` 在 `§_-m§()` 里已置 true），所以 **`refresh` 动画播放期间按钮就已可点选**，不用等 `refresh` 17 帧播完。
此前本工程只在 `phase == Ready`（`Refresh` 播完后）允许点选，晚了约 0.57s。现改为 `phase == Ready || phase == Refresh` 都可点选（点选后转 `Ready`）。

### 23.4 验证结果（700×600 native `--sdr`）
- 第 1 关跳过教程 → 开战 → 连点两次波次旗提前召唤到第 3 波触发增援 `note1` 解锁 → 抓 `ps_on`：
  出现「NEW POWER!」气泡于 `(113,477)`，气泡区域 `(108..262, 475..532)` 对原版真机 `sign_reinf` 帧平均差 **3.19**。
- 增援完成 opening 后点增援钮 `(140,561)` → 抓 `ps_off`：气泡消失，原气泡区域恢复草地（RGB 均值 `[109,128,32]`），增援按钮进入选中红叉态。
- 对照图：`build/Release/sign_new_power_cmp.png`（三行：原版 `sign_reinf`、本工程开启态 `ps_on`、本工程点钮关闭后 `ps_off`——第三行已是修复 `isActive` 点选时点后的版本，气泡已消失）。

## 24. 【半成品交接】大百科/解锁暂停弹窗（sendPauseNotification 模态弹窗）：素材与真机参数已备齐，C++ 逻辑尚未接入

> **交接状态说明（重要）**：本节记录的是**尚未接入运行时的准备工作**。当前 C++ 源码自上一次成功构建后未再改动（无半成品编译错误），
> 增量构建已通过，`kingdomrush.exe` 可正常运行。新增的弹窗 PNG 图集只是躺在 `assets/sprites/` 里，**除两张 Power 50 帧图集的 idle 格 33 已被升级为烘焙版外，其余均未写进 `data_sprites.h`，也暂无代码引用**。
> 接手者只需按下面参数写表项和 `PauseModal` 状态机即可把这块做完，**不需要重新抓图或测量坐标**。

### 24.1 已完成的真值采集（原版隐藏桌面注入抓帧）
- 工具链：`tools/capshell/patch_block.as` 已新增并编译进 `C:\Soft\kr_live\game.swf` 两条指令：
  - `sendnote <Name>`：当前支持 `NotificationPowerReinforcement` / `NotificationPowerFireball` / `NotificationTipChallenges` / `NotificationTipArmor` / `NotificationTipRallyPoint`。
    **坑**：在重编的 `Defense` 里 `flash.utils.getDefinitionByName("Notification...")` 抛 **Error #1065**（字符串类名查找不到），所以 `krSendNote` 改用直接 `new Notification...(lv, true)`，再照 `Level.sendPauseNotification`（`Level.as:1419`）执行 `lv.pause(true); lv.gui.addChild(n);`。
  - `evn <MouseEvent常量名> <instanceName>`：按实例 `name`（如 `butClose`）深度优先找首个对象并派发鼠标事件（同样内部用 `flash.events.MouseEvent[常量名]` 转驼峰串）。实测全部命中 `butClose`。
- 原版弹窗真机参考帧保存位置（同时复制到 `build/Release/ref_<name>.png`）：
  - `NotificationEnemyGoblin`（点第 1 波 NEW ENEMY 卡 `evp CLICK 0.0.8.0.0.0` 打开的）：`build/Release/ref_gob_idle.png` / `ref_gob_over.png` / `ref_gob_press.png` / `ref_gob_closed.png`（原始在 `C:/Soft/kr_live/runM1/`）。`gob_closed` 显示关弹窗后卡片与气泡都消失、背景恢复未压暗。
  - `NotificationPowerReinforcement`：`build/Release/ref_rei_idle.png` / `ref_rei_over.png` / `ref_rei_press.png` / `ref_rei_closed.png`（中间 0.4s 帧 `ref_rei_cl_04.png`；原始在 `runM3/`）。`rei_closed` 证实增援钮已变彩色图标（解锁）且左下 `(113,477)` 出现了 `NEW POWER!` 气泡。
  - `NotificationTipChallenges`：`build/Release/ref_tip_idle.png` / `ref_tip_over.png` / `ref_tip_press.png`（在 `runM3/`）。另英雄模式开局自动弹的就是它（`Level.as:728` `challengeShow` 每局只弹一次），旧参考帧 `C:/Soft/kr_live/runP0/heroic_pre.png` 也可对照。
  - `NotificationPowerFireball`：`build/Release/ref_fb_idle.png` / `ref_fb_over.png` / `ref_fb_press.png`（原始在 `runM4/`）。

### 24.2 关键源码规律（`Notification.as` 及各子类 `.as`）
- 通用基类 `Notification.as`：
  - 构造播 `playGUINotificationOpen()`（`notifOpen.opus` 音量 **1.0**）。
  - `inTime` 默认 **34**，`inTimeCounter` 到 `inTime` 那一 tick 才给 `butClose` 挂 CLICK/ROLL_OVER/ROLL_OUT/MOUSE_DOWN/MOUSE_UP 监听并进入 `ENABLED`（期间播头 `play()` 到 `idle` 标签帧被帧脚本 `stop()` 停住）。
  - `butCloseRollOver` 播 `playGUINotificationOver()`（`notifOver.opus` 音量 **0.6**）并 `butClose.gotoAndStop("over")`；`ROLL_OUT`→`idle`，`MOUSE_DOWN`→`press`，`MOUSE_UP`→`over`。
  - `butClose` CLICK `close()` 的执行顺序（严格照此顺序）：① 播 `playGUINotificationClose()`（`notifClose.opus` 音量 **1.0**）→ ② 立即执行 `onExit()` → ③ 移除按钮监听、`currentStatus = OUT`、`gotoAndPlay("out")`。
  - OUT 每 tick `++outTimeCounter`，当 `outTimeCounter == outTime` 时执行 **`level.pause(true)`（解除关卡暂停并触发 PauseLayer 20 帧淡出）+ `destroyThis()`**（注意：这里不再播 close 音效，音效在 `close()` 已播）。即 OUT 共渲染 `outTime` 帧（帧号 `outStart + outTicks`，`outTicks=0..outTime-1`），第 `outTime` tick 销毁。
  - 弹窗打开时 `PauseLayer`（0.25 alpha 黑罩，20 帧 `Strong.easeOut` 淡入）在 `gui` 内、HUD 和 `MenuBottom` 之上，弹窗在遮罩之上。已实测 `ref_rei_idle` 里 `START BATTLE` 牌与法术钮均按 ×0.75 压暗，黄 TIP 条是弹窗的一部分保持亮色。
- 四个已打包弹窗的参数表（全部来自 SWF 标签、`addFrameScript` 和 `.as` 覆盖字段）：

| key | symbol / 图集 | cell 尺寸 / cols×count | 舞台整数左上 `(tx,ty)` | idleIdx | outStart..outStop | inTime / outTime | `onExit()` 行为（点击关闭钮立即执行） |
|---|---|---|---|---|---|---|---|
| Goblin | 7606 → `ModalAnimGoblin` | 620×360, 6×48 | `(13,79)` | 33 | `34..47` | 34 / 15 | `notificationHolder.closeSelected()` → 关闭选中二层卡（`notifStatus_=2, closeTick=0`） |
| Reinf | 7335 → `NotificationPowerReinforcement` | 587×456, 16×50 | `(64,88)` | 33 | `34..49` | 34 / 15 | `UnlockPower(1)` + 生成增援 `SignNewPower`（无闪电锚点 `(140,527)` → 气泡 PNG 左上 **`(113,477)`**） |
| Fireball | 7344 → `NotificationPowerFireball` | 587×456, 16×50 | `(64,88)` | 33 | `34..49` | 34 / 15 | `UnlockPower(0)` + 火球 `SignNewPower`（无闪电锚点 `(75,527)` → 气泡 PNG 左上 **`(48,477)`**；已存在则移动到此） |
| Tip | 7162 → `ModalAnimTip` | 545×515, 5×26 | `(84,31)` | 17 | `18..25` | 17 / 7 | `onExit()` **为空**（不要 closeSelected） |

- 入场 IN 帧号：播头从 0 每 tick +1，`frame = min(pmInTicks_, idleIdx)`；`pmInTicks_` 达到 `inTime` 那一 tick 起进入 `ENABLED`（之后一直画 `idleIdx`）。所有图集的 `idleIdx` 格已替换为真机烘焙版，所以直接 `DrawSprite(animAtlas, frame, topleft)` 即可同时覆盖动画段与静态 idle。

### 24.3 已生成的素材与烘焙方法（`tools/build_pause_modals.py` 已修好可完整重跑）
- 烘焙方法：FFDec 静态帧的纸面/横幅/OK 钮/底部黄 TIP 条与真机一致，唯一差异是**拍立得照片**嵌套子时间轴默认位置不同。做法：沿用 FFDec idle 帧的干净 alpha 轮廓，把 **`alpha>=250` 的内部像素 RGB 全部替换为真机截图对应像素**（`tools/build_pause_modals.py` 读取 `assets/sprites/ModalIdle<tag>.png` 再塞进动画图集的 idle 格）。
- 单帧烘焙预览图（当前运行时未引用）：`assets/sprites/ModalIdle{Goblin,Reinf,Fireball,Tip}.png`，模拟贴到 0.75 压暗底上的平均残差（box 全框 / alpha>0 区域）分别为：
  Goblin `0.98 / 0.71`、Reinf `1.58 / 0.62`、Fireball `1.62 / 0.56`、Tip `0.67 / 0.50`。
- 动画图集（已生成在 `assets/sprites/`）：
  - `ModalAnimGoblin.png`（`3720×2880`，cell 620×360，6 列 × 8 行共 48 格，第 33 格为烘焙 idle）
  - `ModalAnimTip.png`（`2725×3090`，cell 545×515，5 列 × 6 行共 26 格，第 17 格为烘焙 idle）
  - 现有 `NotificationPowerReinforcement.png` / `NotificationPowerFireball.png`（各 9392×1824，cell 587×456，16 列 × 4 行共 50 格）的第 33 格已被更新为烘焙 idle。
- 8 张 `butClose` over/press 不透明补丁图（像素直接取自原版 over/press 帧，画在 idle 卡上覆盖按钮区即 1:1 替换，框内其余背景像素与 idle 一致）：

| Tag | Over / Press 图集名（均为 1×1 图） | patch 整数框 `(x0,y0,x1,y1)`（宽×高） | 推荐 `butClose` 点击命中框（PNG alpha>0 框） |
|---|---|---|---|
| Goblin | `ModalBtnGoblinOver` / `ModalBtnGoblinPress` | `(402,363,570,424)`（168×61） | `(414,345,558,414)` |
| Reinf | `ModalBtnReinfOver` / `ModalBtnReinfPress` | `(433,350,586,415)`（153×65） | `(460,357,604,426)`（实心核心约 `445..572, 358..408` 也可用） |
| Fireball | `ModalBtnFireballOver` / `ModalBtnFireballPress` | `(433,376,579,438)`（146×62） | `(449,382,593,451)` |
| Tip | `ModalBtnTipOver` / `ModalBtnTipPress` | `(410,448,578,527)`（168×79） | `(422,448,566,517)` |

### 24.4 接入 C++ 的步骤清单（按此顺序改即可）
1. **`data_sprites.h` 改动**：
   - 两张已有 Power 行把第 7 字段 `anchorY` 从 `1.0f` 改成 `0.0f` 并加 `0.0f`（`anchorX=0`），即改成：
     `{"NotificationPowerFireball", 587, 456, 16, 4, 50, 0.0f, 0.0f},`
     `{"NotificationPowerReinforcement", 587, 456, 16, 4, 50, 0.0f, 0.0f},`
     （已 grep 确认这两图集名目前无 C++ 绘制代码引用，改 anchor 安全。）
   - 追加 10 行（注意第 7 是 `anchorY`、第 8 是 `anchorX`，全部左上角 `(0,0)`）：
     `{"ModalAnimGoblin", 620, 360, 6, 8, 48, 0.0f, 0.0f},`
     `{"ModalAnimTip", 545, 515, 5, 6, 26, 0.0f, 0.0f},`
     加 8 张按钮补丁 `{"ModalBtn<tag>Over", w, h, 1, 1, 1, 0.0f, 0.0f}` / `Press`（宽高用上表 patch 框算出的 `bw, bh`）。
2. **`game.h`**：加 `PauseModal` 状态字段（如 `int pmType_{ -1 }; int pmStatus_{ 0 };` IN=0/ENABLED=1/OUT=2、`int pmInTicks_{}; int pmOutCounter_{}; int pmBtnState_{}; float pmAcc_{}; int pmDimTicks_{}; bool pmDimOut_{}; float pmDimAlpha_{};`），
   以及 `bool challengeShow_{ false };`（会话级标志，**不要**在 `ResetLevel` 里重置，对应 `game.challengeShow`）和 `bool waveNoteModalShown_[64]{};`（在 `ResetLevel` 里清零）。声明 `OpenPauseModal(int)` / `ClosePauseModal()` / `UpdatePauseModal(float)` / `DrawPauseModal()`。
3. **时序更新**：`UpdatePauseModal(delta)` 在 `Update()` 中（挨着 `UpdateTutorial`）以 30Hz 累加器推进 tick；`pmStatus_==IN` 时 `pmInTicks_` 递增到 `inTime` 转 `ENABLED`；`OUT` 时 `++pmOutCounter_`，到 `outTime` 则 `pmType_ = -1`、`pmDimOut_ = true; pmDimTicks_ = 0` 并解除关卡暂停（PauseLayer 淡出由 `pmDimAlpha_` 的 Strong.easeOut 公式计算，同 `UpdateTutorial`）。
   - `Tick()` 顶部的早退条件从 `if (tutPage_ >= 0) return;` 改为弹窗未销毁时也 `return;`（弹窗从打开一直到 OUT 的第 `outTime` tick 前都算 `LEVEL_PAUSED`）。弹窗销毁后自然恢复 `Tick()`，无需另存 `paused_` 状态（原版 `pause(true)` 是开关切换）。
   - 关卡暂停期间 `UpdateNotificationCard` 的计时与 hover 也跳过（`notificationHolder.update()` 在 `Level` 的 `LEVEL_NORMAL` 分支内），避免弹窗关卡时卡片提前关闭。
4. **交互**：在 `HandleLevelClick` 里教程块附近加弹窗拦截：只要弹窗未销毁，所有关卡点击都 `return;`；仅当 `pmStatus_ == ENABLED` 且点中 `butClose` 命中框时调用 `ClosePauseModal()`（严格按 ① `notifClose` 音效 → ② 按类型 `onExit()`（见上表）→ ③ 置 `OUT`、`pmOutCounter_=0`）。`UpdatePauseModal` 里按 `mouse_` 是否在命中框更新 `pmBtnState_`（0 idle / 1 over / 2 press）并在进入 over 时播 `notifOver`（0.6 音量）；`DrawPauseModal` 在 `DrawScene` 的 `DrawTutorial()` 之后调用：先画 `pmDimAlpha_` 压暗黑矩形，再 `DrawSprite(animAtlas, 当前帧号, topleft)`，然后在 `ENABLED` 且 `pmBtnState_>0` 时把对应 Over/Press 补丁画到 `patchBox` 左上角。
5. **触发点接回真值**（替换当前近似逻辑）：
   - `StartWave(size_t i)` 里目前对 `note1` 直接 `UnlockPower` + 置 `powerSignActive_` 的代码**删掉**，改为：当 `i >= 1 && i < mode_->nwaves` 且 `note1` 为 `"NotificationPowerReinforcement"` 或 `"NotificationPowerFireball"` 且该波未弹过 → `OpenPauseModal` 对应类型（对应 `Level.as:1217` `indexWaves != 0` 且 `notification != ""` 在波启动时 `sendPauseNotification`；波仍按原逻辑 `waves_[i].started = true` 启动，但关卡被模态弹窗暂停）。`note1` 是 `GameSettings.NOTIFICATION_*` 的那些行是**生成脚本未解析 `GameSettings` 常量的历史数据**（`data_levels.h` 里存成了字面量 `"GameSettings.NOTIFICATION_..."`），本次不接它们（若以后要接需先在 `gen_cpp_data.py` 解析常量值）。
   - `HandleLevelClick` 里二层卡点击块（目前点击卡直接 `notifStatus_=2` 关卡的近似）改为：仅当 `notifActive_ && notifStatus_ == 0` 且点中卡身 `HitBox(p,22,70,82,125)` → `notifBubble_ = false`（对应 `click()` 里 `notificationSign.closeMe()`）+ `OpenPauseModal(Goblin)`（`levelIndex_==0` 哥布林卡；音效由 `OpenPauseModal` 统一播，不要在卡点击处再播一次）。卡片的 `CLOSING` 退场交给后续弹窗 `onExit` 的 `closeSelected()`。百科菜单本身未做，弹窗直接展示文字介绍页（即原版 `NotificationEnemyGoblin` 页面本身就是百科信息卡）。
   - `ResetLevel()` 末尾：若非战役模式（`modeIndex_ != 0`）且 `!challengeShow_` → `challengeShow_ = true;` 弹 `Tip`（`NotificationTipChallenges`）。对应 `Level.as:726-731`（`sendnote` 实测它在 `go 1 1` 英雄模式开局自动弹出）。
6. **验证命令参考**（隐藏桌面 `--sdr --native --seconds`）：
   - 点卡开百科弹窗：跳过教程 `--click 3.0,265,485`（SKIP），开战 `--click 4.2,620,545`（START BATTLE），等第 1 波开始弹卡后 `--click 6.5,50,95` 点卡 → `--shot` 约 9s 抓弹窗 idle，对 `ref_gob_idle.png` 比 ROI（建议 `(60..625, 85..420)`），预期 mean diff ≈ **1~2**（烘焙图本身残差 0.98 + 边缘微小差）。
   - 关百科弹窗：继续 `--click` 点 OK 钮（Goblin 按钮中心约 `(486,390)`），约 1.5s 后抓帧确认弹窗消失、卡片退场、气泡关闭、草地恢复未压暗。
   - 第 3 波增援弹窗：提前召唤到第 3 波（连点波次旗或 `--click 5.2,310,42` / `5.6,310,42`）→ 抓弹窗 idle 对 `ref_rei_idle.png`；点 OK 钮（Reinf OK 中心约 `(510,382)`）→ 关闭后增援钮进入解锁动画且 `(113,477)` 出现 `NEW POWER!` 气泡，点增援钮可关气泡。
   - 英雄模式 `NotificationTipChallenges`：`--level 1 --mode 1` 进关即应自动弹该弹窗（背景 0.25 压暗），静态 idle 对 `ref_tip_idle.png` 预期 mean diff ≈ **1~2**。

### 24.5 其它顺手发现的数据问题（未改）
- `src/data_levels.h` 的 `note1` / `note2` 里大量字符串是字面量 `"GameSettings.NOTIFICATION_..."`（`gen_cpp_data.py` 没解析 `GameSettings` 常量），共 8 个 `note1` 和多个 `note2` 受影响；要用它们触发通知需先在生成脚本里解析常量值（常量值在 `GameSettings.as` 可查）。

### 23.5 未做
- 解锁时的大弹窗 `NotificationPowerReinforcement` / `NotificationPowerFireball`（`sendPauseNotification` 暂停式弹窗）本体仍未做；
  当前仍在对应波开始时直接解锁并同步显示气泡（比原版的「关弹窗时生成气泡」时点早，气泡坐标、贴图、帧循环与关闭规则一致）。

## 25. 大百科/解锁暂停弹窗（sendPauseNotification）接入 C++ + SignBuildHere 时序修正（本轮）

### 25.1 接入内容（按 §24.4 落地）
- `src/data_sprites.h`：`NotificationPowerFireball` / `NotificationPowerReinforcement` 改为左下 0,0（`0.0f, 0.0f`）；新增 `ModalAnimGoblin`(620×360, 6×8, 48)、`ModalAnimTip`(545×515, 5×6, 26) 与 8 张 `ModalBtn*Over/Press`（1×1 格）。
- `src/game.h`：`pmType_`（-1 none / 0 Goblin / 1 Reinf / 2 Fireball / 3 Tip）、`pmStatus_`（0 IN / 1 ENABLED / 2 OUT）、`pmInTicks_ / pmOutCounter_ / pmBtnState_ / pmAcc_ / pmDimTicks_ / pmDimOut_ / pmDimAlpha_`，会话级 `challengeShow_`（ResetLevel 不重置）、每关 `waveNoteModalShown_[64]`（ResetLevel 清零），方法 `OpenPauseModal / ClosePauseModal / UpdatePauseModal / DrawPauseModal`。
- `src/game.cpp`：
  - `Update()`：`UpdateTutorial` 之后 `UpdatePauseModal(delta)`；`pmType_ >= 0` 时不调 `UpdateNotificationCard`（对应 `notificationHolder.update()` 只在 `LEVEL_NORMAL` 分支）。
  - `Tick()`：`tutPage_ >= 0 || pmType_ >= 0` 早退（弹窗自打开到 OUT 第 outTime tick 前都算暂停；销毁 tick 起恢复）。
  - `HandleLevelClick`：弹窗未销毁时拦截一切点击，仅 `ENABLED` 且命中 `butClose` 框时 `ClosePauseModal()`。
  - `UpdatePauseModal`：30Hz 累加 tick；IN 每 tick `++pmInTicks_`，到 `inTime` 转 ENABLED；OUT 每 tick `++pmOutCounter_`，到 `outTime` 销毁并置 `pmDimOut_`（PauseLayer 20 帧 Strong.easeOut 淡退，与 UpdateTutorial 同公式）；`pmBtnState_` 由 `mouse_` 命中框 + `mouseDown_` 得 0/1/2，只在 0→非 0 时播 `notifOver`(0.6)。
  - `ClosePauseModal`：严格 ① `notifClose`(1.0) → ② `onExit()`（Goblin：`notifStatus_=2, notifCloseTick_=0`；Reinf：`UnlockPower(1)` + 气泡 `(113,477)`；Fireball：`UnlockPower(0)` + 气泡 `(48,477)`（已有则移动）；Tip：空）→ ③ `pmStatus_=2, pmOutCounter_=0`。
  - `DrawPauseModal`：帧号 IN=`min(pmInTicks_, idleIdx)`、ENABLED=`idleIdx`、OUT=`min(outStart+pmOutCounter_, outStop)`；ENABLED 且悬停/按下时在 patch 框左上画 Over/Press 补丁。绘制顺序 `DrawHud → DrawPowers → DrawTutorial → DrawBuildMenu → DrawPauseModal`；压暗黑罩与教程共用一处（`max(tutDimAlpha_, pmDimAlpha_)`，避免叠两层）。
  - 触发点：`StartWave(i)` 对第 3/7 波 `note1` 不再直接解锁，改为 `i>=1 && !waveNoteModalShown_[i] && pmType_<0` 时 `OpenPauseModal`（解锁+气泡改由 onExit 执行）；二层卡点击改为 `notifBubble_=false; OpenPauseModal(0)`（音效由 OpenPauseModal 播一次）；`ResetLevel` 末尾非战役模式首次 `OpenPauseModal(3)`。
- 顺手修正 `SignBuildHere`(389) 生命周期（源码：`TutorialIntro.as:224-229` 在教程 `destroyThis()` 里创建、`TowerHolder.as:235` 建塔时 `closeMe()`）：新增 `buildSignActive_`，教程关闭 tick 置真、`BuildTower` 扣钱建塔时置假；不再绑 `preBattle_`。原来绑 `preBattle_` 会让开战后 `BUILD HERE!` 提前消失（见 `ref_gob_closed.png`），且非战役（无教程）也会错误显示。

### 25.2 验证结果（隐藏桌面 `--hidden --sdr --native`，700×600）

| 项 | 抓帧 / 命令要点 | 参考 | 结果（平均绝对差） |
|---|---|---|---|
| Goblin idle | `gob_open`：SKIP 3.0 (265,485) → START 4.2 (620,545) → 点卡 6.5 (50,95)，shotat 9.0 | `ref_gob_idle.png` | `ModalIdleGoblin` alpha≥250 掩膜内 mean **0.039**、max 2.67 |
| Goblin 关闭 | `gob_closed`：8.7 点 OK (486,390)，shotat 11.5 | `ref_gob_closed.png` | 全图 mean 2.35（弹窗/压暗/卡片/气泡消失，`BUILD HERE!` 仍在）；残差来自敌人位置、开波旗相位、羊朝向 |
| Reinf idle | `rei_open`：4.2 START 后 5.2 / 5.6 点波次旗 (310,42)，shotat 8.0 | `ref_rei_idle.png` | 掩膜内 mean **0.003**、max 3.3 |
| Reinf over / press | `rei_over`（`--hover 510,382`）/ `rei_press`（+ `--press`） | `ref_rei_over/press.png` | 按钮补丁框 `(433,350,586,415)` mean **0.000** |
| Reinf 关闭 | `rei_closed`：8.0 点 OK (510,382)，shotat 10.4 | — | OUT 后增援钮变彩色、`(113,477)` 出 `NEW POWER!`；该 run 未点卡，卡片/气泡按原版保留 |
| Fireball idle | `fb_open`：关闭 Reinf(7.0 OK 510,382) 后 8.6/9.0/9.4/9.8 点旗，shotat 12.6 | `ref_fb_idle.png` | 掩膜内 mean **0.003** |
| Fireball over | `fb_over`（`--hover 520,405`） | `ref_fb_over.png` | 按钮框 `(433,376,579,438)` mean **0.000** |
| Fireball 关闭 | `fb_closed`：13.2 点 OK (520,405)，shotat 16.2 | — | 火球钮变彩色；`NEW POWER!` 从增援位移到 `(48,477)`（对应 onExit 移动已存在气泡） |
| Tip idle（英雄模式开局） | `tip_t`：`--level 1 --mode 1 --shotat 5.0` | `ref_tip_idle.png` | 掩膜内 mean **0.003**（背景差异是模式不同：ref 是战役数据 20/265/0/7，移植侧英雄 1/170/0/6） |
| Tip over / press | `tip_over`（`--hover 494,482`）/ `tip_press` | `ref_tip_over/press.png` | 按钮框 `(410,448,578,527)` mean **0.000** |
| Tip 关闭 | `tip_closed2`：3.5 点 OK (494,482)，shotat 6.0 | `tip_t` | 全图 mean 43.6（弹窗与压暗消失，回到 WAVE 0/6 战前，`START BATTLE!` / `BUILD HERE!` 可见） |
| 弹窗拦截 | `gob_block`：Goblin 弹窗期间 8.3 点波次旗 (310,42) | `ref_gob_idle.png` | WAVE 仍 1/7、金币仍 265（未提前开波/未加奖励） |
| 建塔移除 BUILD HERE | `built`：SKIP 3.0 → 点塔位 (241,220) → 4.6 建弓塔 (241,154) | — | 金币 265→195，`BUILD HERE!` 消失 |

备注：
- `ref_rei_over/press`、`ref_fb_over` 在掩膜内仍有少量差（over 0.29 / press 0.08 / fb_over 0.26），集中在弹窗底部黄 TIP 条的 `!` 图标 `(221..258,486..523)` 等处——原版该装饰有持续微动画，烘焙 idle 是静帧；按钮补丁框本身逐像素一致。
- `tip_closed` 第一次用 2.5s 点 OK 没关掉：那是加载阶段弹窗尚未 ENABLED（inTime 前不挂监听，与原版一致）；3.5s 正常。
- 对照图：`build/Release/{gob_open,gob_closed,rei_open,rei_over,rei_press,rei_closed,fb_open,fb_over,fb_closed,tip}_cmp.png`、`gob_block_hud.png`、`tutpost_view.png`、`built`、`tip_closed2_view.png`。

### 25.3 未做 / 备注
- 其余 `note1/note2`（`NotificationEnemyFatOrc`、`NotificationTipArmor`、`NotificationTipRallyPoint`、`GameSettings.NOTIFICATION_*` 字面量）未接；`pmType_<0` 才开新弹窗，interval=0 连锁波同时带 note 的极端情况会跳过第二个弹窗（当前 19 关数据未出现）。
- 弹窗烘焙 idle 里的装饰微动画（黄 TIP 条 `!` 等）仍是静帧。
- 弹窗期间 `levelTime_` 仍随真实时间增长（只影响旗/气泡等动画相位，不影响暂停逻辑）。

## 26. 专精主动技框架 + 游侠 / 火枪 / Tesla 六项主动技（本轮，P1-6 部分完成）

### 26.1 数据
- 新增 `tools/gen_specials.py` → `src/data_specials.h`：从 `tools/settings.json`（GameSettings.as 导出）生成 8 条专精分支共 18 项专精技能（`key / label / cost1 / costNext / maxLevel / cd / p[0..5]`；单位全部为 SWF 帧 @30Hz，与 settings.json 原值一致，例如 poisonCoolDown 12 = 0.4×30、sniperCoolDown 420 = 14×30、shrapnelCoolDown 270 = 9×30、thornCoolDown 240 = 8×30、overchargeArea 260、chargedBoltRange 80）。
- 重新生成：`python tools\gen_specials.py`。

### 26.2 框架（src/game.h / src/game.cpp）
- `Tower` 增加 `specLv_[3] / specCd_[3] / specAux_[3] / specUid_[3]`；`Enemy` 增加 `uid`（狙击等锁定目标用稳定句柄）、`rootT / rootTickT`（荆棘定身与每秒伤害）；`Shot` 增加 `poisonDps / poisonDur / dmgHi`（kind 3 = 破片炸弹）；新增 `ShockRing`（超载电场）。
- 径向菜单：塔到专精（tier 4 & spec 1/2）后出现技能钮——slot0 上 `c+(0,-66)`、slot1 下 `c+(0,66)`、slot2 左 `c+(-66,0)`（兵营 slot2 为右上 `c+(66,-66)`，左侧保留集结点）。按钮 24px、标签用 `TowerSpecialDef.label`（PSN/THN/SNP/SHR/OCH/CHG…），旁边显示 `lv/max` 与下一级价格。
- `BuySpecial`：首级收 `cost1`，之后每级收 `costNext`（对应各 `Tower*.upgradeTower("special_*")`：poison 250/250、thorn 300/150、sniper 250/250、shrapnel 300/300、overcharge 250/125、charged 250/250…），扣钱并计入 `t.spent`（出售返还 60% 含技能投入）；**买完菜单保持打开**（原版 quickMenu 对 specials 的 closeOnExcec=false）。
- `SpecialReady(key)` 只放出已接线技能：`poison / thorn / sniper / shrapnel / overcharge / charged`；其余 12 项数据已在表中但菜单暂不显示（避免买到无效果的空技能）。
- dev 调试参数（仅测试用）：`--cash N` 覆盖开局金币；`--trace <file>` 追加写 `[levelTime] 事件` 日志（`TraceEvent`，路径为空时不写文件）。

### 26.3 已实现技能（逐项对照 SWF 源码）

| 技能 | 源码依据 | 实现 |
|---|---|---|
| 游侠·毒箭 `poison` | `TowerArcherRanger.createBullet/§_-Dx§` + `DebuffPoison.as` | 冷却 12 帧到点且射程内有未中毒目标时，按路径进度最靠前选未中毒目标，箭矢命中施加毒：dps = 5×level、持续 90 帧(3s)、真实伤害（I_ARMOR 无视护甲）；中毒期间该目标不再被选为毒箭目标；中毒敌人绿色着色 |
| 游侠·荆棘 `thorn` | `TowerArcherDruid.onFrameUpdate/freeThornsOnEnemies/upgrade` | 240 帧冷却到点后，若射程内 ≥2 个未阻挡的地面非 Boss 敌人 → 蓄力 34 帧；第 17 帧定身最多 2+2×level 个（抽查闪避），定身 30×level 帧(1/2/3s)、每 30 帧(1s) 40 点真实伤害；定身期间不能移动/攻击；结束后冷却按 240+34 帧循环 |
| 火枪·狙击 `sniper` | `TowerArcherMusketeer.§_-Gg§/§_-Eo§` + `EnemyCommon.snipe` | 420 帧冷却；选 1.5 倍射程内活跃非 Boss、最靠前敌人；5+18 帧瞄准后开火：以 20%×level 概率直接击杀（"headshot" 弹出），否则物理伤害 = RandInt(35..65) + 20%×level×最大生命；再 18 帧收枪并重置普攻与冷却（runSpecial 阻塞普攻） |
| 火枪·霰射 `shrapnel` | `TowerArcherMusketeer.§_-Ds§/§_-DG§` + `BombShrapnel.as` | 270 帧冷却；0.5 倍射程内地面敌人；26 帧动作，第 16 帧在目标前方路径点周围按 70° 间隔投 6 颗破片炸弹（随机 25..65 / ×0.7 椭圆偏移、4..8 帧落地）；落地椭圆 50×1.5 × 50 内敌人受 10×level..40×level 物理半甲伤害，按到中心归一化距离线性衰减 |
| Tesla·连锁 `charged` | `TowerEngineerTesla.shoot` + `RayTesla.as` | Tesla 普攻改为即时连锁闪电：首目标=普攻目标，跳数 3 + charged 等级（每跳在 80px 内选最近未命中活跃敌人），伤害倍率 1 / 0.75 / 0.5，半甲（E_ARMOR） |
| Tesla·超载 `overcharge` | `TowerEngineerTesla.evalOvercharge` + `StaticField.as` | 每次 Tesla 开火在塔处生成电场 `ShockRing`：18 帧由 0 扩到 260×260×0.7 椭圆，到点对所有活跃敌人造成 10×level..10+10×level 真实伤害（I_ARMOR）；场景中绘制扩张蓝环 |

### 26.4 验证（隐藏桌面 `--hidden --sdr --native`，`--cash 5000`，脚本点击购买，`--trace` 记录）

- 游侠（spot0 (241,200) 建弓塔→升 3 级→选 ranger）：`trace_ranger2.txt`：poison 250/250/250 + thorn 300/150/150，现金 5000→3080；开战后 `[16.43..22.63]` 毒箭按 12 帧节拍连续 15 dps / 3.00s 命中哥布林；`[17.70] thorn lv=3 rooted=2 max=8`。截图 `build/Release/ranger_fight2`。
- 火枪（选 musketeer）：`trace_musk.txt`：sniper×3 + shrapnel×3 购买正常；`[sniper lv=3 chance=60 headshot=1]`、`[shrapnel lv=3 bombs=6 center=(315,138)]`。截图 `musk_fight`。
- Tesla（建工程师→升 3 级→选 tesla）：`trace_tesla3.txt`：overcharge 250/125/125 + charged 250/250；`[15.64] tesla chains=1/5`（射程内仅 1 个目标）、`[19.14] tesla chains=5/5`；`[16.21] overcharge lv=3 hits=0`、`[19.71] hits=2`。截图 `tesla_fight`（Tesla 塔图可见）。
- 回归：`--level 1 --auto`（`reg_auto`）、`--level 1 --mode 1` Tip 弹窗（`reg_tip`）均正常退出；增量构建无错误。
- 说明：本轮专精技能用事件日志 + 截图验证行为；没有抓原版专精战斗的逐像素参考帧，因此**未做像素级对照**。

### 26.5 未做 / 后续
- 其余 12 项专精技能未接线（数据与菜单槽已生成）：Arcane deathray / teleport，Sorcerer polymorph / elemental，BFG missile / cluster，Paladin healing / holystrike / shield，Barbarian throwing / dual / nets。这些专精塔当前菜单只保留出售（兵营保留集结点），不会出现可买的空技能。
- 简化点：游侠毒箭的目标重选只在本次开火时做（原版 §_-SG§ 会重选并在冷却窗口切换）；霰弹落点用 `dist+24` 近似原版 `road[currentNode+2]`；Tesla 连锁伤害一次结算（原版 RayTesla 分 14 帧摊还）；荆棘「定身次数/单目标上限（thornMaxTimes）」未限制。
- 敌人 debuff 视觉仍是着色近似（中毒绿 / 减速蓝 / 灼烧橙），原版叠加剪辑动画未接。

## 27. 剩余专精主动技接线（第二轮，除 Sorcerer「元素召唤」外全部接入）

### 27.1 数据/框架
- `tools/gen_specials.py` 重新生成 `src/data_specials.h`：按 SWF `displayTowerMenu` 的槽位顺序修正——Sorcerer 为 **[elemental(槽0), polymorph(槽1)]**、BFG 为 **[cluster(槽0), missile(槽1)]**（其余分支顺序与原版一致）。
- `SpecialReady()` 放行：`poison/thorn/sniper/shrapnel/overcharge/charged`（§26）+ 本轮 `deathray/teleport/polymorph/cluster/missile/healing/holystrike/shield/throwing/dual/nets`；**只有 `elemental` 仍未放行**（菜单不显示，数据在表中）。
- `BuySpecial` 买入钩子：`dual` 每级给每个士兵 +10 攻击（SoldierBarbarian.upgradeDualWeapons）；`shield` 给每个士兵 +15 护甲（SoldierPaladin.upgradeShiledOfValor）；`throwing` 首购给士兵 `spCd=90`；`deathray` 冷却=660-60×等级；`polymorph` 冷却=660-60×等级；`teleport/cluster/missile/healing/nets` 首购把冷却设为表内 `cd`。
- 新增 `Enemy.teleN`（传送次数，上限 3）、`Soldier.spCd`（投斧冷却）、`Shot.tgtUid`（BombBox/导弹跟踪目标 uid）；`Enemy` 无新增 debuff 字段（猎网复用 `slowT/slowFactor`）。
- **UpdateShots 重写**：循环内先拷贝 `Shot cur = shots_[i]`（修复命中/分裂时 push_back 导致引用失效的隐患），并补上回写 `shots_[i].t = cur.t`（第一版漏写会让所有飞行物永不落地，已修复并回归）。投射物新增：`kind 3` 破片/集束碎片（椭圆 1.5×、中心 max→边缘 min 线性衰减、半甲）、`kind 4` BFG BombBox 载具、`kind 5` 追踪导弹（每 tick 更新目标位置，命中按 kind 3 衰减结算）。
- 士兵回复改为按 GameSettings：`kBarracks[i].regen` 每 `regenReload`(30) 帧回一次（民兵 5/s、骑兵 7/s、骑士 10/s、圣骑 25/s、蛮兵 20/s），替换原来所有兵种固定 10hp/s 的近似。

### 27.2 本轮接入的 11 项技能（源码依据 / 实现）

| 技能 | 源码依据 | 实现 |
|---|---|---|
| Arcane·死亡射线 `deathray` | `TowerMageArcane.shoot/§_-G3§` + `RayArcaneDesintegrate` + `EnemyCommon.desintegrate` | 冷却 660-60×等级 帧（首次购买即设为该值）；冷却到 0 后下一次普攻若目标非 Boss 则直接分解（`DesintegrateEnemy`：无金币、无尸体、蓝色特效与 "zap" 弹出），随后重置冷却与普攻 |
| Arcane·传送 `teleport` | `TowerMageArcane.evalTeleport/§_-BO§` + `TeleportPortal` + `EnemyCommon.teleportMe` | 冷却 300 帧；选射程内最靠前的活跃非 Boss 敌人，5 帧后在目标位置开 50×35 椭圆传送门：最多 (3+等级)×等级 个敌人（每个最多被传 3 次）沿路径回退 20+5×等级+rand(-3..6) 个节点（按路径点累计距离对齐），并解除阻挡 |
| Sorcerer·变形 `polymorph` | `TowerMageSorcerer.evalPolymorph/§_-4D§` + `EnemyCommon.polymorph` | 冷却 660-60×等级；10 帧施法后目标变为 `EnemySheepGround/Flying`（生命与上限取当前/上限的 50%，金币 0，移速 ×1.5，清空护甲/魔抗/闪避并脱离近战），之后按羊的图集/剪辑继续走 |
| BFG·集束炸弹 `cluster` | `TowerEngineerBfg.§_-6w§/§_-5F§` + `BombBox` + `BombFragment` | 冷却 510 帧；选射程内地面敌人，15 帧后发射载具飞向目标前方路径点上方（25 帧），到达后沿目标 `road[currentNode+2]` 每 7 节点投 1+2×等级 颗碎片（±6px 抖动，飞行 10..10+n 帧）；每颗为 kind 3：area 70 椭圆、伤害 80→60 衰减、半甲 |
| BFG·追踪导弹 `missile` | `TowerEngineerBfg.§_-P3§/§_-P1§` + `Missile.as` | 冷却 330 帧；选 1.2×等级 射程内敌人（含飞行），14 帧后发射追踪导弹（0.6s 飞行），命中椭圆 area 40、伤害 min=60+40×等级 .. max=100+40×等级 衰减、半甲 |
| Paladin·治疗 `healing` | `SoldierPaladin § true§/canHeal/heal` | 冷却 300 帧到点且存在生命 ≤70% 的圣骑士时进入 20 帧蓄力，结束对每个 ≤70% 的存活圣骑士治疗 RandInt(40×等级, 60×等级)（不超过上限），带金色光效 |
| Paladin·神圣打击 `holystrike` | `SoldierPaladin §_-AY§/holyStrike` | 每 tick 10% 概率且塔 80px 内有地面敌人时开始 31 帧蓄力；第 15 帧对所有范围内地面活跃敌人造成 RandInt(25×等级, 45×等级) 无视护甲伤害（holyStrike 默认 I_ARMOR）|
| Paladin·勇气盾 `shield` | `SoldierPaladin.upgradeShiledOfValor` | 购买即给每个士兵 +15 护甲（被动，无冷却）|
| Barbarian·投斧 `throwing` | `SoldierBarbarian §_-D6§/§_-OZ§` + `Axe.as` | 每个存活蛮兵独立 90 帧冷却；冷却到点若椭圆范围 [40px, 240+20×等级 px] 内有活跃敌人（优先路径最靠前），投出固定伤害 24+10×等级 的物理斧（0.3s 弹道）|
| Barbarian·双持 `dual` | `SoldierBarbarian.upgradeDualWeapons` | 购买每级给每个士兵 +10 最小/最大攻击（被动）|
| Barbarian·猎网 `nets` | `SoldierBarbarian §_-FY§/§_-SU§` + `DebuffNet.as` | 冷却 90 帧；只针对 150px 椭圆内**未减速的飞行敌人**，命中后速度降低 (30+15×等级)%（写入 slowFactor），持续 90 帧(3s) |

### 27.3 验证（隐藏桌面 `--hidden --sdr --native`；`--cash 5000`；脚本点击购买；`--trace` 日志）

| 项 | 命令/关卡 | 日志证据（`build/Release/`） |
|---|---|---|
| Paladin 购买 + 神圣打击 | L1 战役，spot0 | `trace_pal.txt`：healing 150/150/150、holystrike 220/150/150、shield 250 全部扣款正确；`[23.07] holystrike lv=3 hits=2` |
| 神圣打击（多目标） | L6 战役 spot3、spot4 | `trace_pal6.txt`：`[17.54..35.34] holystrike lv=3 hits=1..10`；`trace_pal9.txt` 同 |
| 治疗 | L1/L6 脚本对局 | 首轮未观察到触发；**已由 §30 补测验证**（L19 战役压测：`soldier low kind=2 hp=120/200` → `healing lv=3 healed=1 hp=60`，截图 `paladin_heal_frame.png`）|
| Barbarian 投斧 | L1 战役 spot0 | `trace_barb.txt`：throwing lv3 `dmg=54` ×5 次（24+10×3）|
| 投斧 + 猎网（飞行怪） | L6 战役 spot3 | `trace_barb6.txt`：throwing lv1 `dmg=34` 命中哥布林/暗影射手/土匪/强盗等；`[17.90/20.90/23.90] nets lv=3 slow=75% target=EnemyGargoyle`（90 帧节拍，只打石像鬼）|
| Arcane 传送 | L1 战役 spot0 | `trace_arc.txt`：`[21.71] teleport lv=3 nodes=33 max=18 teleported=5` |
| Arcane 死亡射线 | L1 战役 spot0（只买 deathray） | `trace_arc3.txt`：`[28.84] deathray lv=3 target=EnemyGoblin`（冷却 660-180=480 帧）|
| Sorcerer 变形 | L1 战役 spot0 | `trace_sor.txt`：`[27.50] polymorph lv=3` |
| BFG 导弹 + 集束 | L1 战役 spot0 | `trace_bfg2.txt`：`[22.81] missile lv=3 dmg=180..220` → `[23.37] missile hit at=(345,141)`；`[27.64] cluster lv=3 bombs=7 at=(322,135)` → `[28.44] cluster open fragments=7`；`[34.54] missile lv=3`（间隔 330 帧）|
| 回归：游侠（UpdateShots 重写后） | L1 战役 spot0 | `trace_ranger3.txt`：购买 poison×3+thorn×3；毒箭 12 帧节拍、`[17.60] thorn lv=3 rooted=2 max=8`；金币 3080→3118 说明命中有击杀 |

- 截图（引擎异步回读写文件，不经剪贴板）：`pal_fight`、`pal6_fight`、`barb_fight`、`barb6_fight`、`arc_fight`、`arc3_fight`、`sor_fight`、`bfg_fight2`、`ranger_fight3`、`pal8_fight`、`pal9_fight`。
- 飞行单位不被近战阻挡：`UpdateSoldiers` 获取/攻击目标都 `continue` 掉 `e.st.flying`，猎网命中石像鬼的日志也侧面证实石像鬼正常飞行通过；此前 HANDOFF 的该条遗留实际已无问题。

### 27.4 未做 / 简化点
- **Sorcerer·元素召唤 `elemental` 未实现**（需要新的召唤物士兵 AI/血条/重生逻辑），菜单不显示；其余 17 项全部可购买可用。
- 圣骑士「治疗」未取得运行触发证据（见 27.3）；实现按塔级每 300 帧检查一次，而非原版每个圣骑士独立计时。
- 圣骑士神圣打击/野蛮人投斧与猎网按塔级统一状态机实现（原版挂在每个士兵的 runSpecial 上，3 个士兵各自独立计时/动画）。
- 传送用「路径点序号对应的累计距离」跳转并截断到节点；变形羊保留敌人对象（只改 type/血量/速度/金币并清阻挡），没有原版的 EnemyPolymorphNormal 变形特效；BombBox 变为 15 帧后发射、41 帧循环结束（原版 63 帧节拍）；追踪导弹为直线插值追踪；这些均为行为近似。

## 28. Sorcerer·元素召唤接入 + 专精投射物/Tesla 闪电弧绘制（18/18 专精技完成）

### 28.1 Sorcerer·元素召唤 `elemental`
- 素材：`C:\Soft\kr_sprite_test\DefineSprite_3055_SoldierElemental`（96 帧 PNG）打包为 `assets/sprites/SoldierElemental.png`（cell 73×60，16×6），`src/data_sprites.h` 增加 `{"SoldierElemental", 73, 60, 16, 6, 96, 1.0f}`；`SoldierArt(5)` → `SoldierElemental`。
- 代码：`SpecialReady()` 放行 `elemental`；`BuySpecial` 首购生成 1 个 `Soldier(kind 5)` 加入塔的 `soldiers`（并加入 `soldiers_`），之后每级只刷新数值（对应 `SoldierElemental.upgrade`）：生命/上限 = 500+100×等级（600/700/800）、护甲 = 30+10×等级、攻击 = 40+10×等级 .. 80+10×等级（lv3 为 70..110）、reload 60、regen 20/30 帧、respawn 240 帧；升级即回满。
- 行为：走通用士兵 AI（向 rally 移动、110px 内选敌、贴近阻挡）；攻击时按 `SoldierElemental.areaAttack` 以面朝方向前 30px 为心、椭圆 70×(70×0.7) 内最多 4 个活跃地面敌人逐个造成物理伤害（P_ARMOR），并带一次地面烟尘特效 + trace。
- 框架改动：士兵重生循环从兵营分支提前到所有塔（元素与兵营共用）；新增 `Soldier.respawnTicks`，死亡重生时间按 `kBarracks[i].respawn`（原固定 300；圣骑 420、元素 240）。
- 验证 `trace_elm.txt`：elemental 350/150/150 扣款正确；`[20.04] elemental area hits=0 dmg=70..110`、`[22.04] elemental area hits=4 dmg=70..110`；截图 `build/Release/elm_fight`（岩石元素在 (315,150) 拦截哥布林）。

### 28.2 专精投射物与 Tesla 闪电弧绘制（Draw 只提交绘制，计时在 UpdateEffects）
- 新增 `LightningArc{from,to,t,life=14 tick}`：Tesla 连锁每一跳记录一段（首段从塔口 `(x+6,y-62)` 出发），`UpdateEffects` 倒计时；`DrawScene` 用 `RayTesla` 14 帧图集在 from→to 中点按长度横向拉伸绘制。验证截图 `build/Release/tesla_arc`（闪电弧从塔顶连到目标）。
- `shots` 绘制补齐此前没有任何画面的 kind 3/4/5，并把旧 1/2 换成图集：
  - kind 1 魔法弹 → `BoltSorcerer` 帧 0（0.8×，沿方向旋转）；
  - kind 2 工程师炮弹 → `BombCommon` 帧 0（0.5×，旋转）；
  - kind 3 破片/集束碎片 → `BombShrapnel` 帧 0（0.7×，旋转）；
  - kind 4 BombBox 载具 / kind 5 追踪导弹 → `BombBfg` 帧 0（0.42×，载具竖直飞行、导弹沿方向）；
  - 图集缺失时回退为原来的发光圆团。

### 28.3 状态
- **18/18 专精主动技全部可购买可用**（此前唯一未接线的 elemental 已接入）。
- 增量构建通过；改动后重跑 `trace_elm.txt` 与 `tesla_arc` 截图验证。

## 29. 敌人状态叠加层图集回接（中毒 / 灼烧 / 猎网 / 电击 / 圣光打击 / 狙击准星）

- 素材：§21.1 提到、从敌人身体图集里剥离的共享子剪辑在 `C:\Soft\kr_sprite_test` 已有 FFDec 导出帧：
  `10778 debuff_Poison`(13 帧, 10×11)、`10797 effect_Burn`(18, 43×50)、`10803 effect_TeslaHit`(19, 15×16)、
  `10807 effect_Sniper`(19, 45×43)、`10813 effect_HolyStrike`(11, 15×7)、`13050 effect_Net`(2, 25×25)。
  帧标签经 SWF 解析确认均为 `off / on[/ onEnd]`（`effect_Net` 只有 off/on 两帧）。
- 打包为 `assets/sprites/FxPoison.png / FxBurn.png / FxTeslaHit.png / FxSniper.png / FxHolyStrike.png / FxNet.png`
  （cols=min(n,16)，anchor 0.5/0.5），`src/data_sprites.h` 增加 6 行（第 7/8 字段 0.5, 0.5）。
- 绘制（`DrawEnemy` / `DrawScene` 只提交已有状态，计时都在 `UpdateEnemies`）：
  - 中毒 `poisonT>0` → `FxPoison` 帧 1..12 循环（跳过第 0 帧 "off"），相位 `lf + uid*3`；原绿色 tint 保留；
  - 灼烧 `burnT>0` → `FxBurn` 帧 1..17，位置略低于身体中心；
  - 减速/猎网 `slowT>0` → `FxNet` 帧 1（"on"；帧 0 是 "off"）；目前减速只来自野蛮人猎网，故直接当网覆盖层；
  - 特斯拉电击：连锁命中时 `Enemy.fxKind=1, fxFrames=14`（与 RayTesla 14 tick 同步）播放 `FxTeslaHit` 帧 1..14；
  - 神圣打击：命中时 `fxKind=2, fxFrames=11` 播放 `FxHolyStrike` 帧 1..10；
  - 狙击准星：musketeer 瞄准期间（specAux 1..23）在目标身上画 `FxSniper` 帧 1..18（`DrawScene` 遍历塔的 sniper 槽）。
- 锚点：以敌人身体中心近似 `pos + (0, -(18 + 10*size))`（size 取自 `EnemyStat.size` 0..2）。原版是父时间轴的 placement 矩阵，
  剥离出干净身体图集时没有保留该矩阵，所以个别体型可能略有偏移（功能上不影响）。
- 未接：`debuff_Cursed`（诅咒，无对应机制）、`effect_Stun`（眩晕，无机制）、`effect_Healing`（士兵治疗闪光）、`buff_shield`/`buff_rage`（士兵 buff）。
- 验证：增量构建通过；截图 `build/Release/ranger_fx`（19.6s）顶部被毒箭命中的哥布林绿色 tint + 中毒泡叠加。

## 30. Paladin 治疗触发补测 + 治疗对象锁定修正 + 诊断 trace / 连拍参数

- **场景**：L19 战役，`--cash 50000`，脚本点击：spot1 (322,166) 军营→军士→军士→圣骑士，买 `healing×3 + holystrike×3`（不买盾，保留 50 护甲）；另建 spot0 (392,139) 游侠(poison×3)、spot2 (519,224) 火枪(sniper×3+shrapnel×3)、spot5 (422,281) Tesla(overcharge×3+charged×2)。开战后点波次旗 6 次（interval=0 链式起始，共起 W0..W14 15 波），敌人里的 EnemyTrollSkater/Troll 等能打穿圣骑士「25 hp/s 回复」的线。
- **运行证据**（`build/Release/paladin_heal_trace.txt` = `trace_pd12.txt`）：
  - `[31.11..32.17] soldier kind=2 engages EnemyTrollSkater ...`：3 名圣骑士先后接敌；
  - `[32.21] soldier low kind=2 hp=120/200`：血量 60% ≤ 70% 阈值（`canHeal` 条件成立）；
  - `[32.77] healing lv=3 healed=1 hp=60`：20 tick 蓄力结束，治疗 1 名圣骑士 +60（120→180）；
  - 冷却期间再次跌破：`[34.27] 140/200`、`[35.27] 136/200`、`[36.07] 138/200`。
- **截图**（引擎异步回读文件，不经剪贴板）：`build/Release/paladin_heal_frame.png`（即连拍 `palb_17`，进程 34.95s ≈ levelTime 32.7s，对应 [32.77] 治疗完成瞬间）与放大图 `paladin_heal_zoom.png`：接敌处圣骑士带金色治疗光晕，周围圣骑士绿色血条已不满；下一帧 `palb_18` 光晕消失可作对照。
- **修正**：原实现在 20 tick 蓄力结束才判断「hp ≤ 70%」，常因期间 regen 把血拉回 70% 以上而出现 `healed=0`（旧 trace 的 [30.40]/[41.40] healed=0）。现改为蓄力开始瞬间（对应原版 `SoldierPaladin.canHeal`）把低血士兵位掩码存入 `Tower.specUid_[slot]`，蓄力结束只治疗掩码内的士兵（对原版“每个圣骑士在 ≤70% 时只治疗自己”的塔级等价实现），trace 改为 `healing lv=%d healed=%d hp=%d`（实际回复总量）。修正后 healed=1 稳定出现。
- **新增 dev 观测**：`--burst prefix,t0,t1,...` 按进程时间连拍多张 `prefix_0, prefix_1 ...`（自动延后退出 1.5s）；`--trace` 新增 `soldier kind=%d engages %s ...`（接敌）与 `soldier low kind=%d hp=.../...`（首次跌破 70%，回到 75% 以上后重置）。

## 31. 英雄系统第一步：单英雄 Gerald 部署并参与战斗（冒烟通过）

### 31.1 数据来源
- `tools/settings.json` → `heroes.heroGeneral`（`HERO_PALADIN`，Gerald）：按等级 1..5 的 `health/regen/armor/minDamage/maxDamage` 数组 + 公共 `reload 30 / range 130 / regenReload 30 / respawn 450 / size 2`；当前只取 1 级（400 HP / regen 100 / 护甲 30 / 攻 11..18）。
- 英雄出生点：`LevelN.as` 的 `this.§_-0i§ = [new Point(...)]` 首元素 → `kHeroSpawn[19]`（L1 (672,346)、L2 (311,541)、L3 (40,362)、…、L19 (40,253)）；已核对 L1–L18 首点到该关 P0_V0 路径距离 0.6–12.5 px（就在路旁）。
- `Level.as §_-Ad§:1165`：`heroRoomEnabled && selectedHero != 0 && (campaign || §_-Gb§)` 时 `entities.addChild(new SoldierHeroGerald(rallyPoint, pos, null, spawnPoint))`，每关仅一次（`§_-SP§`）。**英雄房间/升级菜单未移植，当前固定部署 Gerald（所有模式）**。
- 图集 `SoldierHeroGerald`（86×108，16×11，162 帧，底部居中锚点）此前已打包；标签：`idle 0 / running 1..4 / fighting 6..15 / fighting2 17..28 / lvlUp 30..55 / respawning 57..74 / block 76..98 / courage 100..151 / dead 153..160`。

### 31.2 实现（src/game.h / src/game.cpp）
- `Soldier.kind = 6` 表示英雄（`SoldierArt(6) → SoldierHeroGerald`）；新增 `Soldier.range`（普通兵 110，英雄 130）控制索敌半径；`Game.hero_` + `heroSelected_`。
- `ResetLevel`：开头 `hero_.Reset(); heroSelected_=false`（并随 `soldiers_.clear()` 清空）；末尾 `SpawnHero()` 在 `kHeroSpawn[levelIndex_]` 生成 Gerald（`rally=pos`，hp/maxHp 400、armor 30、dmg 11..18、reload 30、regen 100/30 tick、respawnTicks 450、life=-1 永久），加入 `soldiers_`。
- 战斗：复用 `UpdateSoldiers` 通用士兵逻辑——向 rally 走、`s.range` 内选最近敌人并阻挡、按 reload 打物理伤害；阵亡走敌人攻击士兵分支（`dead=true, respawnT=450`）。英雄不属于任何塔，重生倒计时在 `UpdateSoldiers` 内逐 tick 推进，到点回满血在 rally 复活（`hero died/respawn` trace）。
- 部署/移动（`SoldierHero.clickEvents / §_-Nh§ / changeRallyPoint` 简化）：`HandleLevelClick` 里先判英雄——点中英雄（`Len(p-pos) < 34`）→ `heroSelected_=true` 并在脚下画黄圈；随后点地图任意点 → `ChangeHeroRally(p)`：改 `rally/home`、解除当前阻挡目标、清 `atkTimer`、金色落点特效、取消选中（死亡/复活期间只改集结点）。
- 绘制：`DrawSoldier` 英雄分支按帧表取帧（idle 0 / running 1..4 / fighting 6..15 / dead 153..160），血条在 `y-86`（宽 34）；选中时画选中环。
- Trace 事件：`hero spawn Gerald ...`、`hero select at=...`、`hero move to=...`、`soldier kind=6 engages ...`、`hero died ...`、`hero respawn at=...`。

### 31.3 冒烟验证（L1 战役；`build/Release/hero_smoke_trace.txt` = `trace_hero3.txt`）
```
[0.00] hero spawn Gerald at=(672,346) hp=400 armor=30 dmg=11..18 range=130
[2.53] hero select at=(672,346)
[3.13] hero move to=(520,330)
[25.97] soldier kind=6 engages EnemyGoblin hp=20 at=(416,407)
[27.30] soldier kind=6 engages EnemyGoblin hp=20 at=(416,407)
```
- 截图 `hero_smoke_frame.png` + 放大 `hero_smoke_zoom.png`：Gerald 以 fighting 帧持剑举盾、头顶绿色血条，旁边有击杀哥布林的金币 `+3` 弹出；`hero_spawn_frame.png` 是未移动时英雄站在默认出生点 (672,346) 的画面。
- 未在冒烟内触发：`hero died / respawn`（英雄 400 血且每秒回 100，第 1 关普通怪打不死），仅代码审阅，待强度对局再验。

### 31.4 未做 / 后续
- 英雄头像/血条 HUD（`heroPortrait`）、选择 UI、插旗集结点指示（`heroRallyPoint` 实体）；
- 英雄经验/升级（`lvlUp` 帧、`masterXp` 表、`heroGeneral` 5 级成长）与格挡反击/勇气等技能；
- 其余 8 个英雄（仅 `SoldierHeroGerald` 有图集，其余英雄图集未打包）；
- 英雄房间菜单与 `heroRoomEnabled/selectedHero` 状态、模式部署条件（`§_-Gb§`）、`NotificationTipHeroes`。

## 32. 英雄系统第二步：经验与升级（1→10 级成长 + lvlUp 动画）

### 32.1 源码依据
- `SoldierHero.§_-SB§`：累计经验 `§_-2l§ += xp`；等级 == 10 直接返回；阈值 `heroes.masterTable.masterXp[level]`；达到即 `level += 1`、`levelUpWithAnimation(true)`，再 `§_-SB§(0)` 递归处理连升。
- `gainXpByDamage(dmg)` → `§_-SB§(dmg * xpMultiplier)`（heroGeneral.xpMultiplier = 3）。
- `hitEnemy`：未闪避时先按 `enemy.getArmorDamage(P_ARMOR, dmg, 0)`（护甲减免后的伤害）给经验，再 setDamage；若这一下打死（`!isActive && isDead`）额外 `§_-AB§(enemy.initHealth)` = `max(1, 20% × 最大生命)`。
- `SoldierHeroGerald.levelUpWithAnimation`：按 `heroGeneral.health/regen/armor/minDamage/maxDamage[level-1]` 重设数值（`health = initHealth` 即升级回满），并 `gotoAndPlay("lvlUp")`（帧 30..55，共 26 tick ≈ 0.87s）。
- 升级后还会调用 `upgradeBlockCounterAttack()/upgradeCourage()`（这两个技能本身尚未移植）。

### 32.2 实现（src/game.h / src/game.cpp）
- `kHeroGeneral` 扩为 10 级数组（`settings.json heroes.heroGeneral` 原值：health 400..580、regen 100..145、armor 30..80、minDamage 11..24、maxDamage 18..40），加 `kHeroMasterXp[10] = {0,300,900,2000,4000,8000,12000,16000,20000,26000}`。等级上限按 §_-SB§ 的 `level == 10`（`heroGeneral.maxLevel = 5` 在原版这段代码里没用到）。
- `Game.heroXp_ / heroLevel_`（`ResetLevel` 与 `SpawnHero` 重置为 0/1）。
- `HeroAddXp(xp)`：累加并 `while (heroLevel_ < 10 && heroXp_ >= kHeroMasterXp[heroLevel_])` → 升级、应用新等级 hp/maxHp/regen/armor/dmgMin/dmgMax（回满血）、`Soldier.lvlAnim = 26`、金色光效，trace `hero level up lvl=%d xp=%d hp=%.0f regen=%d armor=%d dmg=%d..%d`。
- 经验来源（`UpdateSoldiers` 英雄攻击分支 kind==6）：按实际扣血 `min(before, before - hp)` ×3 加经验；若击杀再加 `max(1, 20% × 敌人 maxHp)`；trace `hero xp +%d (total %d lvl %d) target=%s`。
- 升级动画：`lvlAnim > 0` 的 26 tick 内英雄原地不动（跳过索敌/攻击），`DrawSoldier` 用 lvlUp 帧 `30 + (26 - lvlAnim)`。
- 新增 `Soldier.lvlAnim`。

### 32.3 冒烟验证（L1 战役，跳教程→选英雄→移到 (520,330)→开战→点旗快推 6 波并关两个解锁弹窗）
- `build/Release/hero_levelup_trace.txt`（= `trace_hero_lvl2.txt`）：
  ```
  [0.00] hero spawn Gerald at=(672,346) hp=400 armor=30 dmg=11..18 range=130
  [2.51] hero select at=(672,346)
  [3.11] hero move to=(520,330)
  [30.50..39.51] hero xp +… 连续击杀哥布林（12 次命中），累计 295 → 320
  [39.51] hero level up lvl=2 xp=320 hp=420 regen=105 armor=30 dmg=12..20
  ```
  2 级数值与 `heroGeneral` 第 2 项（420/105/30/12/20）一致。
- 连拍 `--burst hlvl,41.4..43.65` 抓到升级动画：`hero_levelup_frame.png`（`hlvl_3`）与放大 `hero_levelup_zoom.png`——Gerald 被白蓝升级光晕包裹、血条回满为绿色、旁边 +3 金币弹出；下一帧 `hlvl_4` 仍在 lvlUp 帧内。
- 同一局未做：2→3 级连升验证（阈值 900，需更多击杀），仅按同一逻辑循环。

### 32.4 未做 / 后续
- 英雄头像/经验条 HUD（`heroPortrait.updateXp/updateHealth`）、升级时的 `MenuUpgradeItemBuyAnim` 提示；
- Gerald 的 `blockCounterAttack`（格挡反击）与 `courage`（勇气光环）技能、其余英雄（图集/数值）；
- 英雄阵亡/重生实跑、英雄房间菜单与 `selectedHero/heroRoomEnabled`、模式部署条件。

## 33. 英雄系统第三步：Gerald 技能（勇气 Courage + 格挡反击 Block Counter）

### 33.1 源码依据（SoldierHeroGerald.as / DebuffSoldierCourage.as）
- 解锁：`upgradeCourage()` 在等级 2/5/8 → courageLevel 1/2/3；`upgradeBlockCounterAttack()` 在等级 4/7/10 → blockCounterLevel 1/2/3（二者都由 `levelUpWithAnimation` 调用）。
- 参数（heroGeneral）：courageRangeWidth 180（椭圆 180×126）、courageReloadTime 6s=180 tick、courageDurationTime 6s=180 tick、courageHealPercent 15、courageArmor 0+5×level、courageDamage 0+2×level（min/max 同加）、courageModifier 1；blockCounterChance 0+20×level（20/40/60%）、blockCounterDamageReturn 50+50×level（100/150/200%）、blockCounterModifier 2。
- **勇气**（`runSpecial/evalCourage/canCourage/doCourage`）：`courageReloadTimeCounter` 每 tick +1；英雄非升级/非攻击前摇/非格挡/非行走时，若冷却就绪且 180×126 椭圆内 **≥2 名处于战斗状态的可增益士兵**（`isActive && canBeCourage && isFighting`；英雄 `canBeCourage=false`）→ 开始 `courage` 动画（帧 100..151，52 tick），并 `§_-Aw§(1, courageLevel)` 得经验 50×courageLevel×courageModifier；第 17 tick `doCourage()`：给范围内所有可增益士兵挂 `DebuffSoldierCourage`——立即回复 15% 最大生命、护甲 +5×level、min/max 伤害 +2×level，持续 180 tick 后撤销属性。
- **格挡反击**（`dodgeHit/evalBlockCounterAttack/getDamageCounterAttack`）：敌人攻击命中前调 `soldier.dodgeHit()`；英雄有等级且不在格挡/升级/勇气中时按 blockCounterChance 判定 → 本次伤害无效（`attackIsDodged`），播 `block` 动画（帧 76..98，24 tick），`§_-Aw§(2, blockCounterLevel)` 得经验 50×level×blockCounterModifier，第 5 tick 对当前敌人结算 `dodgeDamage × blockCounterDamageReturn / 100` 的 I_ARMOR 伤害。
- 说明：反编译源码里 `dodgeDamage` 只有声明与读取、没有任何赋值点；本实现把被格挡那一下的敌人伤害骰值存入 `dodgeDamage`（即 `heroBlockDmg_`），使反击伤害有意义（代码注释已标注）。

### 33.2 实现（src/game.h / src/game.cpp）
- `Soldier`：`courageT / courageArmorB / courageDmgB`（勇气增益剩余 tick 与已加属性）；`Game`：`heroCourageLevel_ / heroBlockLevel_ / heroCourageReload_ / heroCourageCharge_ / heroBlockCharge_ / heroBlockDmg_`（ResetLevel 与 SpawnHero 清零）；`HeroAddXp` 升级时按 2/5/8 与 4/7/10 设置技能等级。
- `UpdateSoldiers`：
  - 所有士兵：`courageT` 到期撤销护甲/伤害加成；
  - 英雄（kind 6）：每 tick `++heroCourageReload_`；`heroBlockCharge_>0` 时原地播 block 动画，第 5 tick 对目标结算反击真实伤害，24 tick 结束；`heroCourageCharge_>0` 时原地播 courage 动画，第 17 tick 给 180×126 椭圆内（非英雄、存活）士兵施加/刷新增益（回血 15%、护甲 +5×lv、攻 +2×lv、持续 180 tick），52 tick 结束并清空勇气冷却与充能；空闲且 courageLevel>0、冷却就绪、自己有目标时统计椭圆内正在战斗（有 target）的士兵 ≥2 → 开始施放并加经验。
  - 绘制：英雄 block 帧 76..98、courage 帧 100..151；被增益士兵在通用士兵绘制后叠一层金色光晕（原版 `DebuffSoldierCourage` 剪辑未打包，暂用光晕代表）。
- `UpdateEnemies`：被阻挡敌人攻击士兵时，若目标是英雄且 heroBlockLevel>0、不在动画中，按 20×level% 判定格挡 → 本次不掉血、`heroBlockCharge_=1, heroBlockDmg_=该次伤害骰`，并按公式加经验。
- trace 新增：`hero courage start lv=%d xp=%d`、`hero courage lv=%d buffed=%d +heal15% +armor%d +dmg%d`、`hero block lv=%d chance=%d hit=%d xp=%d`、`hero block counter lv=%d pct=%d dmg=%d target=%s`。

### 33.3 冒烟验证（L1 战役 `--cash 2000`：spot6 (466,391) 兵营升到 3 级 + 英雄移到 (480,370)，点旗快推波次到 W6）
- `build/Release/hero_courage_trace.txt`（= `trace_hero_skill1.txt`）关键行：
```
[38.64] hero level up lvl=2 xp=304 hp=420 regen=105 armor=30 dmg=12..20
[39.54] hero courage start lv=1 xp=354
[40.07] hero courage lv=1 buffed=3 +heal15% +armor5 +dmg2
[47.24] hero courage start lv=1 xp=584
[47.77] hero courage lv=1 buffed=3 +heal15% +armor5 +dmg2
[54.94] hero courage start lv=1 xp=845
[55.47] hero courage lv=1 buffed=3 +heal15% +armor5 +dmg2
```
升到 2 级后 ~0.9s 首次施放（冷却 180 tick + 52 tick 动画 ≈ 7.7s 节拍：39.54→47.24→54.94 ✓），每次增益 3 名士兵（兵营 3 人）。
- 截图 `hero_courage_frame.png`（连拍 `hcour_4`）+ 放大 `hero_courage_zoom.png`（hcour_4/5）：Gerald 处于 courage 动画（蓝白发光 + 青色光圈），下方 3 名士兵与哥布林交战并带增益光晕。
- **格挡反击未在冒烟内触发**：blockCounterLevel 需英雄 4 级（阈值 2000 XP；本场景 38s 才 2 级 304 XP）。代码已接，已由 §34 用 `--hero-level 4` 补测验证。

### 33.4 未做
- `DebuffSoldierCourage` 原版剪辑（symbol 3236）未打包，士兵增益暂用金色光晕；
- 格挡反击实跑、英雄阵亡/重生实跑、英雄头像/经验条 HUD（`heroPortrait`）、其余英雄图集与数值、HeroRoom 菜单。

## 34. 格挡反击运行验证 + dev 参数 --hero-level

- 新增 dev 参数 `--hero-level N`（1..10，默认 1）：`SpawnHero` 直接按 `heroGeneral` 第 N 级数组生成属性，并按等级解锁技能（勇气：≥2→1、≥5→2、≥8→3；格挡：≥4→1、≥7→2、≥10→3）；spawn trace 带 `lvl / courageLv / blockLv`。用于验证高等级技能，不影响正常 1 级开局。
- 修正：`SpawnHero` 里残留的两行 `heroCourageLevel_ = 0; heroBlockLevel_ = 0;` 会覆盖上面算好的技能等级，已删除（计时器仍清零）。
- 冒烟（L1 战役 + `--hero-level 4` + 同一套快推点击：跳教程→选英雄→移到 (520,330)→开战→点旗推进并关两个解锁弹窗）：
  `build/Release/hero_block_trace.txt`（= `trace_hero_block2.txt`）：
```
[0.00] hero spawn Gerald lvl=4 at=(672,346) hp=460 armor=40 dmg=15..25 range=130 courageLv=1 blockLv=1
[34.50] hero block lv=1 chance=20 hit=2 xp=292
[34.60] hero block counter lv=1 pct=100 dmg=2 target=EnemyGoblin
[42.27] hero block lv=1 chance=20 hit=2 xp=642
[42.37] hero block counter lv=1 pct=100 dmg=2 target=EnemyGoblin
```
  - `hero block`：20% 判定命中，本次哥布林 2 点伤害被无效（hero 未掉血），并按 `§_-Aw§(2, blockCounterLevel)=50×1×2=100` 计入经验（192→292、542→642）；
  - ~0.1s 后（charge 第 5 tick）`hero block counter` 对目标结算 `dodgeDamage(2) × (50+50×1)% = 2` 无视护甲伤害。
- 截图：`hero_block_frame.png`（连拍 `hblk_2`，进程 37.1s ≈ levelTime 34.8s 格挡瞬间）+ `hero_block_zoom.png`（`hblk_0/1/2` 三帧对比：普通站姿 → 起手 → 蓝白格挡闪光）；`hblk_4` 已恢复站姿。

## 35. 英雄头像 HUD（§_-2n§ / symbol 10189）

### 35.1 素材与位置
- 素材：`C:\Soft\kr_clips\ui10189\DefineSprite_10189__-2n\1..9.png`（9 帧 52×60，对应 `portrait "0001".."0009"` 九名英雄），打包成 `assets/sprites/HeroPortrait.png`（468×60，9×1，anchor 0,0），`data_sprites.h` 增加 `{"HeroPortrait", 52, 60, 9, 1, 9, 0.0f, 0.0f}`；当前只部署 Gerald，使用 frame 0（"0001"）。
- 位置：`§_-2n§` 构造 `x=35, y=60`（原版作为 `hud` 子节点）；`DrawHeroPortrait()` 在 `DrawHud()` 末尾调用（世界之上、教程/弹窗压暗之下）。
- 头像帧内烘焙布局（逐行扫描 PNG 得到）：血条本地 (2,49) 48×3；经验条本地 (2,54) 48×3；右下角等级数字框约 (39,34) 12×12（PNG 内烘焙了 "1"）。

### 35.2 动态元素（对照 §_-2n§ 方法）
- 血条：盖深底后按 `hero.hp / hero.maxHp` 画绿色填充（`updateHealth`：`healthbar.scaleX = health / initHealth`）。
- 经验条：`cur = masterXp[level-1]`、`next = masterXp[level]`，白色填充比例 `(xp - cur) / (next - cur)`，10 级满条（`updateXp`）。
- 等级数字：用 (39,34) 12×12 深色底盖住烘焙的 "1"，再用 `FontSGPM10` 画当前等级（`§_-2N§` TextField `updateLevel`）。
- 选中态：`heroSelected_` 时画黄色描边框（`selected` 子节点）；悬停时浅黄描边（`rollOver` 的 GlowFilter 0xFFFFC4）。
- 死亡/重生：英雄 `dead` 时叠暗色遮罩 + 底部重生进度条 `1 - respawnT/respawnTicks`（`§_-FK§ loadingMask` 近似）。
- 交互：点击头像矩形 (35,60)-(87,120)（存活时）等价于点英雄本体——未选中→`heroSelected_=true`（trace `hero select (portrait)`），已选中→取消（`hero deselect (portrait)`）；随后点地图仍走 `ChangeHeroRally`。

### 35.3 冒烟验证（L1 战役，点头像选英雄 → 点地图移动 → 开战快推 W6）
- `build/Release/hero_portrait_trace.txt`（= `trace_hero_hud2.txt`）：
```
[2.28] hero select (portrait)
[2.88] hero move to=(520,330)
[39.47] hero level up lvl=2 xp=320 hp=420 regen=105 armor=30 dmg=12..20
```
- 截图 `hero_portrait_frame.png`（进程 46s ≈ levelTime 43.7s）+ 放大 `hero_portrait_zoom.png`：HUD 左上 (35,60) 出现头像（黄框），等级框显示 **2**，绿色血条基本满（升级回满），经验条左侧白色约 3%（(320-300)/(900-300)）；另附 `hero_portrait_lvl1_frame.png`（30s，1 级，等级框显示 1）。

### 35.4 未做
- 头像死亡重生遮罩未实跑（需英雄阵亡）；其余 8 个英雄头像帧已打包但英雄本体未移植；头像悬停的 GlowFilter 用描边近似；`heroRallyPoint` 插旗实体未做。





















