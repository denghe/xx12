# Robokill GPT-63

本项目从同目录的 `robokill.swf` 移植到 C++23 / xx12，使用 800×600 舞台。运行时读取 `assets/` 中的图像和 24 kbps Opus 音频，无需 Flash Player。

## 界面语言

每次启动读取当前用户的 Windows 显示语言。中文系统使用简体中文，其余系统使用英文。可用 `--lang zh` 或 `--lang en` 临时覆盖本次启动的界面和语音语言。两种语言共用存档，名字仍用英文字母、数字和空格输入。

中文贴图位于 `assets/images/zh/`，未替换的图片沿用原资源。中文已烘焙到随游戏发布的位图字体。更新中文文案或重新导出英文字体后，在仓库根目录执行 `python examples/robokill_gpt63/tools/generate_ui_fonts.py --zh C:/Windows/Fonts/NotoSansSC-VF.ttf` 可刷新字图。下文用原版英文按钮名标明对应操作。

## 开场、加载与标题

普通启动会按原版顺序播放：加载画面 → 三段开场动画 → 标题页。加载界面使用原版 `loadingImage`、进度条与四角圆角贴图，含淡入、进度填充、淡出，最短 6.5 秒；按 Esc / Enter 或点击可提前跳过。开场三段对应 `Story` / `Story2` / `Story3`，保留原版底图、叠加特效、飞船位移、逐字打印文本、黑色淡入淡出和右下角 SKIP 按钮，同样可用 Esc / Enter 跳过。

标题页直接使用 `menu.jpg` 原画，不再叠加文字标题或深色面板。原版 `MainMenu_constructor` 的 32 个场景对象（叠加混合的旋转/脉冲/闪烁光效、遮罩与标题辉光）按 100 Hz 逻辑步更新；START / OPTIONS / CREDITS 使用原版按钮贴图和滑入动画，鼠标悬停切换到 `menu_button_over.png`，右下角解锁提示板滑入。按钮文字与开场/剧情文字使用从 SWF 导出的字体生成的小型 BMFont 图集（`assets/fonts/`），可用 `tools/generate_ui_fonts.py` 重新生成。

OPTIONS 和 CREDITS 按原版 `MainMenu.options()` / `credits()` 实现：OPTIONS 为 Music、Sound、Level of Detail 三组 OFF/ON（LOW/HIGH）切换按钮和 BACK，选中项使用 `menu_button_over.png`；CREDITS 为标题、PROGRAMMING / MICHAEL REITZENSTEIN、GRAPHICS AND SFX / ROD SMITH、版权行和 BACK。进入与返回沿用 100 Hz 左右交替滑入/滑出动画。设置会写入存档目录的 `prefs.txt` 并在下次启动时恢复；关闭音乐或音效会分别静音背景音乐与游戏音效，Low 细节会隐藏标题页的小型光效。

`--skip-intro` 可直接进入标题页；隐藏桌面与无头回归会自动跳过加载和开场，以保持测试速度。`ROBOKILL_OUTPUT_MODE=sdr|hdr` 可覆盖输出模式，便于截取与 HDR 桌面无关的对比画面。

## 构建

在仓库根目录的 VS Developer PowerShell 中运行

```powershell
cmake -S . -B cmake-build-release -G Ninja -DXX12_BUILD_EXAMPLES=ON -DCMAKE_BUILD_TYPE=Release
cmake --build cmake-build-release --target robokill_gpt63
.\cmake-build-release\examples\robokill_gpt63\robokill_gpt63.exe
```

## 游戏操作

- 标题页按 Enter 或点击 START：没有任何档案时按原版 `MainMenu` 直接进入 `ENTER YOUR NAME:` 创建 0 号档案；已有档案时进入原版风格选档页，五个档案按钮（显示档案名，空槽显示 `(EMPTY SLOT)`）加 BACK，沿用标题页背景、原版按钮贴图和左右交替的滑入/滑出动画。
- 点击空槽进入 `ENTER YOUR NAME:` 页面，输入最多 12 个大写字母、数字或空格，Backspace 退格，Enter 或点击 CONTINUE 确认并写入档案名；点击已有档案进入 `SELECT A MISSION` 选关页。选关页按原版分为 EPISODE 1（MISSION 1～4）、EPISODE 2（MISSION 5～7）、EPISODE 3（MISSION 8～10）以及通关后的 ENDING，未解锁的关卡按钮减淡且不可点击；BACK 返回来源页面（选档页或标题页）。
- 选关页点击已解锁的 MISSION 会从该关起点开始，保留档案中的角色等级、经验、现金和装备。完成关卡后解锁下一关，全部完成后解锁 ENDING；`currentmission` 随版本 3 存档保存。点击 `ENDING` 进入结算场景查看当前档案的现金与累计击杀数，确认后返回标题页。
- 使用 WASD 或方向键移动，鼠标瞄准，按住左键让已装备的枪械按各自射速开火。数字键 1～5 或 Q/E 可把拥有且等级足够的武器换到第一枪位。清敌后朝门口移动，金色钥匙可开锁。
- 进入关卡起始房间时按原版显示 Foreman 通讯窗（面板淡入、Foreman 说话/眨眼动画、逐字打字与任务语音，超时自动淡出，可点击 SKIP 立即淡出）。第一关通讯窗结束后左侧滑入 ControlHelp 操作提示面板，换房两次后移除；通讯窗显示期间玩家保持待传送状态，关闭后才触发传送入场光效。按原版 `PlayerBase.beforeTeleporting()` / `MainScene.hasCommWindow()`：传送前（含通讯窗期间及关闭后的 80 tick）玩家固定在落点，不能移动、转向或开火，且不能打开背包、地图和暂停菜单。
- 点击右下角按钮或用 M、I、P 打开地图、背包和暂停菜单。第一次进关时，尚未打开过背包则 INV 按钮间歇发出白色光晕，打开过背包后改为 MAP 按钮发光，两者都打开过之后不再发光（对应 `MainScene._update` 的 `inventoryHelp` / `mapHelp`）。暂停后点击「保存退出」返回选档页，按 P 或 Esc 继续游戏。
- 地图、背包、商店、暂停和帮助界面按原版 `InventoryScreen` 布局绘制：面板边框、标题、属性与说明文字、武器/升级槽、7×4 背包格、OK 按钮均使用原版坐标与字号。玩家挂接的全部武器绘制在躯干之下、头部与肩甲之下，头部和肩部会遮住枪身根部，与原版 `ZOrder` 分层一致。
- 五个槽位分别保存到 `%LOCALAPPDATA%\xx12\Robokill\profile0.sav` 至 `profile4.sav`。磁盘序号从 0 开始。
- 按 F2 / N 修改所选槽位名称。最多 20 个大写英文字母、数字或空格。Backspace 退格，Enter 确认，Esc 取消。为空槽保存名称会创建初始进度。
- 按 Delete 后核对槽号和名称。Y、Enter 或弹窗中的 DELETE 确认，N、Esc 或 CANCEL 取消。空槽禁用删除。

## 商店、装备与通关

- 第一关从出生点向上再向右走到商店图标。离开图标后再次靠近可以重新开店。同一关内，货架首次生成后保留 6000 个游戏逻辑步，约为 60 秒。
- 把商品拖到空背包格或合适的空装备槽购买。把自己的物品拖到货架上出售。购买价是出售价值的 7 倍。悬停查看等级、属性与价格。拖到格子外取消操作。
- 背包有 28 格，装备区上方有 4 个枪位，下方有 4 个辅助槽。支持五类武器、每类三档，以及护盾、充能、额外现金、复仇、寻宝和应急修复。背包满时可先装备或出售物品，再回来拾取。
- 按 M 查看目标和当前位置。清完房间后，点击已探索房间的传送点或商店图标可返回对应房间；已探索房间随存档保留（读档时由已清房间恢复）。第 3、5、8、9 关分别需要完成 4、3、4、4 个不同房间的目标。目标房间须清除敌人、避过剩余敌弹并打开宝箱。第 10 关还要击败十波增援。
- 结算页按 Enter 或点击 NEXT MISSION 进入下一关。保留角色、现金和装备，重置地图、钥匙和货架。按 Esc 返回选档，再次读档会恢复结算页。最后一关可选择 REPLAY，带着角色和装备重玩。

## 音效与语音

中文模式优先加载 `assets/sounds/zh/` 中的同名 Opus，单条缺失或解码失败时沿用对应原声。十关通讯、任务完成、升级、拾取钥匙和两级护盾警报共 15 条中文配音，以原声为参考在本机使用 Qwen3-TTS 合成，游戏运行时无需语音模型。第二关保留通讯干扰，并将插话的机器人嘲讽译成中文。商店老板的外星语保留原声。

音效库按原版 `Audio/GameSound.as` 的 `eqVolume` 与 `minDelay` 从 `assets/sounds/` 的 `*_embed.opus` 加载，背景音乐按 `GameSoundScene` 状态机处理。主要行为与原版调用点对应：

- 通讯窗打开 40 tick 后播放本关任务语音 `Quest_n`；点击 SKIP 立即停止该语音并淡出通讯窗；通讯窗关闭后主音乐用 2 秒淡入 `droneBig`。
- 玩家传送落地时播放 `teleport`（原版 `Sounds.teleport.play()`，音量 1.0）。
- 进入商店播 `alienTalk_1`；购买成功播 `alienTalk_2`；卖出播 `alienTalk_3`；现金不足或（商店内）等级不足播 `alienTalk_4`。每次先停止上一条店主语音。
- 首次打开背包时机器人打字循环播放 `textPrint`（约 12% 总音量，打字结束或关闭背包即停）；HUD 面板开合播放 `slide`。
- 玩家开火按武器种类播 `shoot` / `shotgunShoot` / `grenadeShoot` / `laserShoot` / `pulseShoot`；敌人开火按 `EnemyBase.getFireSound` 类型表或导弹的 `rocketShoot`；命中、爆炸、开门、拾取、拖拽、升级、护盾警报、经验结算、关卡结算、陷阱、油桶、刷怪、小房间环境音 `cavern` 均按原版补齐。
- 门音效对照 `Door.as` / `GameLevel.createDoors`：房间清空后 `openProgress == 0` 时播一次 `doorOpen`（音量 0.6，最小间隔 200 ms；原版 MP3 与移植 Opus 时长均约 0.79 秒，本身就是短促单次音效）；门进度按 AS3 `int` 截断，每次 +2.5 实际步进 2，约 50 tick 开完。从相邻房间进入有敌人的新房间时，身后那扇门先呈打开状态并播 `doorClose`（0.4，200 ms）再滑下关闭；进入已清房间不会播 `doorClose`。
- 标题/选档音乐 `menuTrack` 进入游戏后压低到 0.4，开场音乐 `introTrack` 随剧情结束或跳过淡出；OPTIONS 的 Music / Sound 开关分别静音背景音乐与音效。

原版 `StaticLaserBase.playerLaserHit`、`LaserTile.laserBeam`、`FlameThrowerTile.flameTurretFire`、`FloorProp.propSounds` 对应实体已随房间陷阱数据一并实现：

- 生成器 `tools/generate_rooms.py` 从原版 `decalSet` 提取 `LaserTile` 和 `FlameThrowerTile` 到 `room_data.h` 的 `layoutTraps[]`（104 套布局中 6 套有陷阱，分布在 21 个房间（第 3、4、8 章）。进入房间时按布局创建陷阱状态并登记为占格、不可破坏的障碍物（激光/火塔底图占 52×52），阻挡玩家与子弹；子弹命中只闪白，不会破坏。
- `FlameThrowerTile` 沿 `effectiveAngle()` 方向每 100 tick 从炮口位置发射一枚 `BigTurretBullet`（350 px/s，速度乘数 0.9～1.1，伤害为护盾容量的 10%），同时播 `flameTurretFire`（音量 1.0，最小间隔 250 ms）。
- `LaserTile` 每 200 tick 向同行/同列的配对炮塔发射持续 100 tick 的固定中点光束（纹理 `85.png`，随机粗细 0.5～1.5 倍，长度按距离拉伸），发射时播 `laserBeam`（0.7，最小间隔 100 ms）；光束每 tick 用 45×45 玩家框与拉伸后的判定框做重叠检测，命中一次造成 20% 容量伤害并播 `playerLaserHit`（0.6），同时喷出 `LaserHit` 与 5 个 `EnemyHit` 粒子。
- 底图按原版叠两层加法混合的动态副图：`LaserTile` 为 `decal_free_33.png`（本地 y=15 闪烁+呼吸、y=19 呼吸），`FlameThrowerTile` 为 `gun_flash_2.png`（速度 2.5）与 `red_glow.png`（速度 1），呼吸/闪烁公式与 `pulseAlpha` 一致。
- `FloorProp` 动画帧 4、8、12、13、17、21 在进房时分别循环播放 `propSounds_5`、`propSounds_9`、`propSounds_13`、`propSounds_14`、`propSounds_18`、`propSounds_22`（0.6，最小间隔 500 ms），同一时刻仅首个道具出声；换房、重开或返回选档页立即停止。

`--trace-input` 测试模式下音效事件会写入存档目录的 `audio.log`，每行形如 `t=1.57 tick=40 screen=7 play Quest_1 vol=1.000`，便于回归核对播放与停止顺序。

## 数据和物理

`room_data.h` 收录 10 张地图的 465 个房间及 104 套地板布局（含 6 套带激光/火焰陷阱的布局）。坐标按原版 15×11 网格、每格 52 像素导入。装饰物（`FloorProp`）除位置和帧号外还保存 `decalSet` 里的 `baseRotation`、`baseScaleX`、`baseScaleY`、`baseAlpha`：生成器在变换非默认时才写出这四个字段，房间进入时存入 `Block`，绘制和受击高亮都会应用缩放、旋转和透明度（碰撞体积仍按未缩放的帧尺寸）。地面单位受坑洞和障碍物阻挡，飞行单位可越过坑洞。普通子弹遇到实体障碍会停止，激光在目标位置判定命中。木箱可击碎，油罐可连锁引爆。

战斗按原版 `GameSceneStack.update` 每 10 毫秒执行一步，每帧最多补算 5 步。`attacks.cpp` 对照敌人及子弹类实现开火窗口、伤害倍率、生命值和各关难度。`motion.cpp` 对照 `PathfindToPoint`、`moveTowardsPlayer`、`moveRandomly` 和惯性参数实现矩形寻路。`inventory.cpp` 处理交易、掉落和装备。`missions.cpp` 处理地图、目标及结算。掉落概率和升级经验已按 `PickupBase.maybeCreatePickup`、`EnemyBase.experience` 和 `PlayerBase.experienceForLevel` 校准。

主角的炮身和头部跟随鼠标，腿部是独立的坦克式底盘。原版在有移动输入时用移动向量设置 `PlayerLegs.baseRotation`，每逻辑步最多转 2 度，停止输入后保留朝向并冻结步行动画。当前移植使用原版 20 张 `player_legs` 序列帧、独立腿部角度、惯性移动和独立炮身旋转。

武器挂点直接按 `PlayerBase.as` 的 `offsetsX=[6,-6,16,-16]`、`offsetsY=[14,14,16,16]` 和 `tformed()` 计算。原版 `baseRotation` 是鼠标方向减 90 度，炮图以炮口反方向为锚点，0、2 号挂点水平翻转。升级页按 `InventoryScreen.LevelUp.as` 的 HUD tick 显示 `shieldCount` 和 `damageCount`，并在第 140 tick 显示该等级新解锁的武器。升级页排版也按原版拆分：`Shields`、`+`、护盾数字、`Damage`、`+`、伤害百分比分别使用 SFC 28 号字的独立槽位，等级数字 70 号居中在星星里，解锁提示 24 号字从 `(204,317)` 逐字打出（`GameObjectFilterTextType`，速度 5/2、延迟 40 tick，大小写与原文一致），OK 按钮位于原版 `(521,332)` 并带悬停换图和 15 tick 滑入；同时补上全屏 40% 暗幕、`LevelUpFrame_constructor` 的 4 个旋转脉动光晕和 `levelup_star2` 底光、5 个 `levelup_star` 星爆。这里没有加入原版不存在的属性选择分支。掉落图标保留原版 `PickupBase._update` 的速度衰减，并按 `properPluginCount()` 显示 `uncommon_glow` 或 `rare_glow`。

版本 3 存档可读取旧存档的已解锁武器。五槽独立保存角色、装备、背包、货架、已开锁的门、已清房间、地面掉落、已领取奖励和通关目标。重进已清房间不会刷新守敌。障碍物、未清房间的战斗和末关未完成的增援序列会重建。

构建直接使用已生成的数据。如要重新导出，先用 FFDec 将 scripts 导出到临时目录，再执行

```powershell
python examples/robokill_gpt63/tools/generate_rooms.py "$env:TEMP/robokill_scripts/scripts/Levels"
```

`prepare_assets.py` 记录图像复制和音效转码步骤。重复使用的位图会由 FFDec 以数字 ID 导出。

## 对照原版补漏

按原版 AS 逐项复查后补齐的功能：

- 事件文字：`RewardText`、`PickupText`、`notice` 统一走 `TextLayer`（36 号字缩放淡入淡出），已接入 `INCOMING!`、`SHUTTLES RESCUED`、`RARE WEAPON FOUND`、`BACKPACK FULL` 等事件。
- HUD：现金与等级数字改用从 SWF 导出的原版 `Pixelation-34` 像素字体（7 号字、金色 `0xFFCF37`），按原版 `(39,2)` / `(785,2)` 基准定位后与 `CASH:$`、`XP LEVEL:` 底图同排居中对齐（可见字形在第 2–6 行）；钥匙超过 5 把时显示 `x N`；护盾低于一半且房间有敌人时叠加加法混合的 `shield_low` 闪烁，护盾低于 20% 时再显示红色 `SHIELDS CRITICAL!`；有门禁的房间会在门上方画箭头（缺钥匙时用 `keyRequired`）；第 7 章起始房显示原版飞船；地板按章节染色。
- 伏击房（布局 flag bit 6 且未清房）：进房先播 `trap`，敌人传送入场并隐身，伏击阶段（50 步）结束后播 `teleport` 与传送粒子再淡入行动。
- 掉坑与死亡：掉坑按 `GameObjectBase` 节奏缩小淡出；护盾归零进入死亡流程，扣 100 现金并回到最近激活的 `RespawnPoint` 房间（没有则回起始房），同时回收已清房间。
- 规则与持久化：进房时把离玩家 200 像素内的敌人挪到 400 像素外（挪不开则移除）；已清房间不再生成守敌；`collected` 过滤已领拾取物；陷阱/拾取限制、门、目标、已清房间、掉落、已领奖励与 `spawn`、`totalkills` 全部随存档保存。
- 首次拾取教学：对应原版 `PickupBase.maybeCreatePickup` 的 `expediatedDrop` 强制掉落（前 6 次掉落判定为空，第 7 次强制生成 1 级 `Light Blaster`）；该武器带 `pickMeUp` 标记，地面显示 `PICK ME UP!` 闪烁金字（`GameObjectFilterBlink`，100 tick 间隔），玩家拾取时自动打开一次背包界面（`PickupWeapon.pickup` 中的 `if(pickMeUp) HUDDisplay.open(gs, Inventory)`），普通武器/道具拾取不会弹背包。标记随 `drop` 存档行最后一个字段保存，旧存档默认按 0 读取。
- 武器与道具：`Shotgun` 4 发弹丸改为原版的固定 -9/-3/+3/+9 度加 ±1 度抖动；升级道具名称改回原版 `RIOT SHIELD`、`SHIELD CHARGER`、`CASH SENSOR`、`REVENGE DETONATOR`、`RARE WEAPON SENSOR`、`EMERGENCY REPAIR`；背包 `TOTAL KILLS` 改为跨关卡累计。
- ENDING 场景：选关页点击 `ENDING` 打开原版 `End` 场景（`mission_complete` 图、`Total Cash Gained Before Destruction:` / `Total Number Of Robots Destroyed:` 两行 28 号 SFC 橙字及 `OK` 按钮），数值从当前档案读取，OK / Enter / Esc 返回标题。

- 装饰物变换：生成器已从 `decalSet` 导入 `FloorProp` 的 `baseRotation`、`baseScaleX/Y`、`baseAlpha`（45 处带变换的装饰物，落到 465 个房间后共 228 个带变换的装饰物对象，旋转含 90、180、-90、±180、-360、-450 度），多个房间的缩小、旋转或半透明装饰物按原版显示。对照原版引擎后确认 `decalSet` 中另有若干只写在编辑器数据里的字段在原版运行时没有视觉效果：`GameLevel.getFloor` 烘焙 `FloorTile` 时只读位置和帧号，不调用 `syncObj`、不套 `ColorTransform`，所以 `FloorTile` 的缩放/亮度/透明度不生效；`IdiotLightBase._update` 每 tick 把 `Pulse`/`Flicker` 的 `baseAlpha` 覆写为 0→1 淡入，因此其 `baseAlpha` 不生效；`FloorProp._update` 每 tick 把 tint 重置为身份矩阵，`baseBrightness` 也不生效（`baseBrightness` 只在烘焙 `FloorDecal`/`FreeFloorDecal` 时使用，移植版已正常应用）。这些死数据保持不应用，以与原版画面一致。免费版联网注册提示（`PremiumContent` / `NagScreen`）不实现。

## 隐藏桌面回归测试

```powershell
python examples/robokill_gpt63/tools/run_hidden_interaction.py 50 cmake-build-release/robokill-interaction.log cmake-build-release/examples/robokill_gpt63/robokill_gpt63.exe
```

测试程序为子进程指定临时 LOCALAPPDATA 和独立 Win32 桌面。它向游戏窗口发送键盘和鼠标消息，核验五槽操作、碰撞、清障、失败重试、拖放买卖、换装、传送、掉落与重启恢复。启动时检查指定攻击的发射步数、伤害、弹速和武器射速，并对每个房间模拟 300 步。

从空的临时存档开始连续测试十关

```powershell
python examples/robokill_gpt63/tools/run_hidden_campaign.py cmake-build-release/examples/robokill_gpt63/robokill_gpt63.exe cmake-build-release/robokill-campaign.log
```

该脚本只允许隐藏桌面、`--headless`、`--trace-input` 和新建的测试目录。它不预置武器、金钱、等级或任务目标。角色按实际击杀经验升级，货架和掉落按正常概率生成，失败会按原流程重试。最终日志应包含 `PASS`、十次按顺序的 `COMPLETE` 和每次升级时的等级。

十关结算用例仍保留，用于快速覆盖十个结算分支。它使用预置进度和强化角色，不替代上面的新档连续流程。

调试时可使用 `--state game|saves|map|inventory|paused|help|credits|story`（其中 `help` 为原版 OPTIONS 设置页，保留旧状态名以兼容测试）、`--slot 1..5`、`--episode 0..9`、`--room X,Y` 和 `--weapon 1..5`。直接进入游戏会写入所选槽位，请使用独立的测试目录。`--reset-save` 打开所选槽位的确认弹窗。`--trace-input` 开启状态记录，此时 F8 将渲染后缓冲区保存到测试存档目录的 `backbuffer.png`。

正常启动时默认关闭垂直同步、不限帧，HDR 为 `Auto`。F7 开关垂直同步，F8 截图，F9 显示或隐藏渲染状态，F10 开关 120 FPS 限帧，F11 切换 HDR 输出。

自动压力驱动使用隐藏桌面、独立存档和普通窗口消息。它会持续移动、瞄准、开火、清理障碍、收集掉落并经过正常出口和房间构建流程。`--autoplay-cheat` 只在测试进程中启用低护盾回满和清房后的自动出口辅助，`--crash-test-after N` 用于在第 N 个逻辑步主动触发异常以验证日志。

后台回归可以用 `--speed 10` 将逻辑步进提高到十倍。默认值为 `1`，允许范围是 `0.1` 到 `100`。该参数只改变逻辑 tick 的补算速度，渲染和存档格式保持不变。

```powershell
python examples/robokill_gpt63/tools/run_hidden_autoplay.py `
  cmake-build-release/examples/robokill_gpt63/robokill_gpt63.exe `
  cmake-build-release/robokill-autoplay.log 10
```

该脚本先做一次受控异常回归，再进行长时自动游玩。它检查 `robokill-crash.log` 最多保留 64 条尾部 checkpoint，并从状态遥测核对四个武器挂点和敌人主体动画偏移。

矩阵模式可以按 CPU 核心并发启动多个独立个体。每个个体使用自己的隐藏桌面、临时存档、`--instance` 标识、interaction 日志和 crash 日志。

```powershell
python examples/robokill_gpt63/tools/run_hidden_matrix.py `
  cmake-build-release/examples/robokill_gpt63/robokill_gpt63.exe `
  cmake-build-release/robokill-matrix.json `
  --jobs 8 --seconds 30
```

默认矩阵会组合不同速度、敌人密度和四枪配置。可以用 JSON 数组替换默认矩阵，每项使用 `name`、`speed`、`density` 和 `loadout`。加入 `--crash-test-after 200` 会让每个个体主动触发一次异常，汇总报告会记录每个 crash 日志的大小、尾部 checkpoint 数量和最后一条记录。

## 多开与设备丢失诊断

矩阵默认每个 EXE 名字分配至多 8 个用例。父进程按组复制程序，所有副本都从原始 EXE 的目录加载资源。每批文件名独立，所有进程退出后清理副本。超过 8 个并发任务时，默认每次提交间隔 0.1 秒。下例将四个配置各重复五次，按 8、8、4 分组并立即启动。

```powershell
$exe = "cmake-build-debug/examples/robokill_gpt63/robokill_gpt63.exe"
python examples/robokill_gpt63/tools/run_hidden_matrix.py $exe cmake-build-debug/rk20.json --jobs 20 --repeat 5 --seconds 35 --stagger 0 --per-image 8
python examples/robokill_gpt63/tools/run_hidden_matrix.py $exe cmake-build-debug/rk20-remove.json --jobs 20 --repeat 5 --seconds 16 --stagger 0 --device-loss-after 500

# 强制所有进程使用 DXGI 适配器 0，并以十倍逻辑速度长时间运行
python examples/robokill_gpt63/tools/run_hidden_matrix.py $exe cmake-build-debug/rk50-amd.json --matrix examples/robokill_gpt63/tools/amd10x.json --repeat 50 --jobs 50 --same-exe --shared-desktop --stagger 0 --adapter-index 0 --seconds 600
```

报告中的 `images` 列出各副本分配的用例数，`peakPlaying` 和 `allPlayingSeconds` 根据自动游玩区间统计峰值和所有用例共同运行的秒数。`launchSpanSeconds` 记录各工作进程开始启动游戏的时间跨度。报告旁的 `-artifacts` 目录保留各实例的日志。每批使用不同的报告名可避免混入旧日志。

要让所有进程直接运行同一个 Debug EXE，可用 `--same-exe`。这个选项与 `--per-image` 互斥，原程序和原日志都保留在原目录，报告仅收集本轮新增的引擎错误。下例在一个隐藏桌面上同时启动 50 份，每个进程有独立的临时存档。五组配置各跑十份，每份游玩 610 秒。

```powershell
python examples/robokill_gpt63/tools/run_hidden_matrix.py $exe cmake-build-debug/rk50.json `
  --matrix examples/robokill_gpt63/tools/stress50.json --repeat 10 --jobs 50 `
  --same-exe --shared-desktop --stagger 0 --seconds 610
```

同一 EXE 的多个进程可能使用不同显卡。在本机 AMD 驱动上，最小 DX12 探针共用 DxcCache 目录时只有 10/12 份启动成功，使用独立的 `AMD_SHADER_DISK_CACHE_PATH` 后 12/12 成功，每个目录都生成了 `.parc` 文件。

xx12 默认在创建 AMD 设备前独占一个缓存目录，优先复用同名 EXE 的空闲目录。新目录使用 EXE 名称和 16 位随机串。外部提供的缓存路径优先。矩阵的 `--amd-cache isolated` 会清除测试进程继承的路径，以验证引擎的隔离逻辑。直接启动游戏时可用 `--shader-cache default` 关闭引擎隔离。

引擎按 DXGI 的枚举顺序尝试硬件适配器，默认对每张卡最多尝试 3 次。设备创建失败后会继续尝试下一张卡。隐藏测试开启 `--headless --trace-input` 时，`adapter.log` 按顺序记录 PID、适配器编号、厂商、设备 ID、LUID、尝试次数和 HRESULT。矩阵将其归档为每个实例的 `.adapter.log`，并在 JSON 中汇总 `initialVendors`。AMD 为 `0x1002`，Intel 为 `0x8086`。检查各显卡的 3D 计数器和各实例的逻辑步数，可以确认实际吞吐量。

Intel UHD 770 用最小 DX12 探针在共享缓存目录和独立缓存目录各启动 12 份，均为 12/12 成功。当前没有发现 AMD 这类十槽设备创建失败。

若要区分短时卡顿和窗口持续无响应，可用 `--message-timeout-ms 8000` 允许单次窗口消息等待 8 秒。默认等待 1500 毫秒。即使放宽超时，超过 1500 毫秒后才成功的消息仍会记入 `slowMessages`。发送失败会记录 Win32 返回码和耗时，驱动脚本主动结束的进程会标记 `terminatedByHarness`。

标题页诊断脚本专门测试同名启动，默认用一个副本开 12 份，仍使用隐藏桌面和独立存档。第一条命令按顺序暂停并记录设备状态，第二条持续绘制标题页。

```powershell
python examples/robokill_gpt63/tools/run_hidden_startup.py $exe cmake-build-debug/title-stages --pause font assets uploaded layout recorded drawn presented retired --hold 1 --observe 4
python examples/robokill_gpt63/tools/run_hidden_startup.py $exe cmake-build-debug/title-live --count 20 --pause --observe 10
```

`uploaded`、`drawn`、`retired` 会分别等待 GPU 完成资源上传、场景绘制和显示提交。其余暂停点只暂停 CPU，每 20 毫秒检查设备状态和放行信号，30 秒超时。可加 `--variant no-save` 跳过存档选择、`--variant no-sdf` 跳过标题圆角矩形，或用 `--per-image 8` 做改名对照。探针只在隔离测试目录下配合 `--headless --trace-input` 生效。

运行期间确认设备丢失后，引擎记录 HRESULT、PID 和可用的 DRED 数据，释放设备并以该 HRESULT 退出。游戏不再尝试重建设备，未存档的进度会丢失。Robokill 同时在存档目录的 `robokill-crash.log` 中保存设备报告、角色和战斗状态以及最近最多 64 条 checkpoint。设置环境变量 `ROBOKILL_DRED=1` 可启用 DRED 和调试层。

`--device-loss-after N` 通过 `ID3D12Device5::RemoveDevice` 主动移除设备。矩阵核对单次设备选择、逻辑步、两份日志和退出码 `0x887A0005`，并归档每个实例的 `.engine.log` 和 `.crash.log`。注入导致的退出计入 `crashes` 和 `expectedDeviceExit`。没有注入时，设备丢失一律计为失败。

## 崩溃现场

程序启动时安装 Windows 未处理异常和 `std::terminate` 处理器。每个存档目录会生成 `robokill-crash.log`，其中包含异常码、异常地址、进程和线程号，以及最近 64 条固定大小的 checkpoint。正常退出会写入 `shutdown clean`，便于区分崩溃、强制结束和正常关闭。checkpoint 覆盖状态变化、进房、保存前后和战斗 tick，和 `interaction.log`、`campaign.log` 配合可以还原最后一个逻辑步。
