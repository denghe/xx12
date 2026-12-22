# 六角色动作核对

本次使用随项目提供的 2010 年 SWF，SHA-256 为 `d5ae674118bb069b64bb960b8429fce8924b1c4539c4b91229b2cc1f433ef1a3`。原版播放器是 Adobe Flash Player 32.0.0.465 独立版。导出的类位于 `cmake-build-debug/smc_audit/exp/scripts/com/smbc/`。复测命令见 [README](README.md)。

## 对照清单

|对象|可回查的依据|移植处理和实测范围|
|---|---|---|
|Mario|Mario.as 的 jump、SHOOT_TMR、stopFlagPoleSlide、flagDelayTmrLsr，MarioFireBall.as|普通起跳 650，满速起跳 700。射击姿势 75 ms，火球横速 475、重力 1350、反弹 270。首次升级播放 grow 系列。落旗镜像抓杆，松手后向右移 6 px。实测普通跳、火球、两段升级和三种形态出口。|
|Link|Link.as 的 setStats、ATK_DUR、atkTmrLsr 和 ATK_ANIM_TMR|横速上限 175，起跳 530，重力 1000。剑击前段 150 ms，后续按 30 Hz 切帧。第三形态剑气按攻击阶段发射。实测平砍、顶砖、升级和出口，回旋镖未做本轮双端实拍。|
|Bill|Bill.as 的 shoot、TD_TMR、SHOOT_TMR、checkState，BillLegs.as 的 checkFrame|站立开枪上身下沉 2 px，特定移动瞄准再加 1 px。下沉 60 ms，持枪 250 ms。walk-2 单独下沉。空中顶砖继续翻滚。原版直射实拍 54 帧角色层逐帧一致。趴射、斜射由 C++ 组合测试复核。|
|Bill 抱杆|SWF 中 1194 的 slide_1/2/3，位图 1153、1172、1183|19×45 源图，矩阵比例 1.75，偏移 (-16.65,-78.75)。两端分别取整，覆盖 34×79，锚点 (-17,-79)。修复原来 33 列的重采样。三种形态的实拍下滑姿势都能在对应的 C++ 序列找到。|
|Simon|Simon.as 的 pressJmpBtn、checkState、groundAbove 和 checkFrame|起跳瞬间选 crouch，上升选 jump，下落用 stand。顶砖先恢复站姿碰撞高度，1-1 实测接触脚底 y=380。鞭击按 115 ms 计时器推进，连续帧相位尚有差异。二段跳和飞斧没有单独的双端场景。|
|Mega Man|MegaMan.as 的 setStats、setState、swapPs、powerUpEnd，MegaManHead.as 的 checkFrame|头部独立锚点。只有黑色背景创建蓝色头发轮廓，偏移 (+1,-4)。行走从 openClosed 开始，第三步使用 covered，头发随帧切换。第一次升级交替显示头盔。黑色背景条件来自源码，本次实拍是蓝天关。|
|Samus|Samus.as 的 WALK_SPEED、setStats、powerUpStart、STILL_SHOOT_TMR、MOVE_SHOOT_TMR，SamusShot.as|输入速度 180 经 vxMax 限至 150，平地与下旗后均在实机日志确认。起跳 500，重力 700。站立与移动射击姿势为 50 / 140 ms。第二次升级交替显示形态。实拍覆盖波动枪，炸弹未单独对照。|
|镜头|Level.as 的 scrollScreen|默认左右阈值均为 256，修正原先的 214 和禁止回滚。特殊 Boss 镜头未实拍。|
|顶砖和金币|Character.as 的 groundAbove，Brick.as 的 startBounce、updateGround，FlyingCoin.as|角色向下位移速度 100。砖块初速度 -150、重力 1000，先算位移再加速。金币初速度 -620、重力 1550，下落到起点上方 70 px 时生成慢速 200 分飘字。|
|升级与颜色|Character.as 的 freezeTmrDur、flash、updClone，AnimationTimers.as，Level.moveDuringFreezeTmrHandeler|冻结 1000 ms，闪色按 30 Hz，换形态按 100 ms。使用每个角色的 ARGB 替换表。冻结时继续更新飘字。第二次升级保留 Flash 替代位图的引用，避免漏采。|
|旗杆与进门|FlagPole.as 的 touchPlayer、updateStats，Character.as 的 hitPickup，LevelExit 碰撞矩形|旗帜以 220 px/s 下移，分数反向上升。字形取自 DefineFont3 的 ScoreFont 47。松手延时 300 ms。角色进入门洞前在建筑前方，接触出口后停止绘制。独立干净场景检查覆盖门洞及左右砖墙。|
|进门后|StatManager.as 的 timeScoreConverterTmrLsr，Level.as 的 raiseFlag、startWinEndTmrMusic，Firework.as|按 10 ms 计数折算剩余时间，每点 50 分。旗帜升速 90，尾数 1/3/6 依次触发对应次数的烟花，每发 400 ms、500 分。按角色胜利曲时长加 1000 ms 尾音等待。烟花计分有 C++ 测试，双端采集只到 4.7 秒。|

## 原版实拍结果

在 1-1 通过探针设置角色、起点和强化等级，按时间派发方向键、Z 和 X，升级时将拾取物放在角色处。移动场景含平地移动、停步和跳跃。每个进程在独立 Win32 隐藏桌面上运行。原版从舞台及角色显示对象采集，C++ 从 DX12 后缓冲采集。角色层使用统一锚点和灰色背景，场景保留原始坐标、弹道、建筑和遮挡。没有进行真人键鼠从标题开始的全关卡通关。

Flash 使用实际 dt，上限 45 ms，动画计时器独立运行。C++ 使用固定 60 Hz。按 Flash 记录的实际按键时间向上取整到 C++ 逻辑步，截图配对用最近的 60 Hz 时间点。以下每一行均为实际配对数，角色像素完全一致包括进门后双方都为空的样本。场景统计范围是 y=64 到 479，HUD 差值另记入 CSV。

|场景|配对帧|同时间角色层一致|同时间场景一致|
|---|---:|---:|---:|
|移动和跳跃|856|692|55|
|射击或近战|344|328|172|
|顶砖|281|259|1|
|两次升级|880|411|318|
|三种形态下旗进门|4,333|3,464|1,021|
|合计|6,694|5,154|1,567|

### 尚有差异

- 升级闪烁相位、步态、挥鞭和弹道仍会在对应时刻不同。顶砖场景的问号砖动画起始相位也不同。Bill 顶砖有一次采样间隔达到 81 ms，最大脚底纵坐标差 26.26 px。
- 对每张角色图再裁去纯色外边，与同一角色同一动作的所有 C++ 帧做精确内容查找。8 个样本没有找到完全相同的内容。Mario 三个形态在旗杆第 0 帧仍显示传送前的站姿，Link 升级第 72 帧和 Bill 第 66 帧处于第二次换色入口，Mega Man 升级第 128、129 帧处于 neutral，下旗第 48 帧为 walk 状态与 stand 图像并存。这项统计不代表同时刻相同。
- 18 个出口场景首次隐藏的采样时间相差 4–62 ms，横坐标最多相差约 3.47 px。隐藏后逐帧对比 124×100 的门区与关卡静态底图，Flash 1,954 帧、C++ 2,089 帧均无残影。原版相机有小数时检查相邻两种整数像素对齐。
- 24 个旗杆房间 × 6 人 × 3 形态的 432 组属于 C++ 回归。232,140 张截图中 161,412 张为隐藏阶段。独立脚本读取同一图集生成参照，全部通过。这项检查能发现渲染或位置错误，仍需 Adobe 实拍发现导出器自身的偏差。

## 结果位置

以下目录相对于 `cmake-build-debug/smc_adobe/`。每个查看器可用方向键逐帧切换。每个场景保留 `frames.csv`、`summary.json`、并排图、各帧差值和源图。

|内容|位置|
|---|---|
|六角色五场景|review/index.html、final_flash/、native_review/|
|第二形态旗杆|compare_power2/index.html、power2/、cpp_power2/|
|第三形态旗杆|compare_power3/index.html、power3/、cpp_power3/|
|432 组 C++ 回归|matrix_s6/summary.json、matrix_s6.log|
|独立动作回归|action_s6/summary.json、action_s6/actions.png、action_s6/recoil.png|
## 伤害、血量和管道复核（新增）

依据 data/DamageValue.as、data/HealthValue.as、各 Projectile 的 confirmedHit，以及 Adobe 独立播放器探针 boss1..3 的实时属性输出，原版数值如下。普通 Bill 子弹为 25，机枪和散射为 30。Mario 火球 250，Link 剑击 34/50/75，远程剑 50，Mega Man 普通弹 25、蓄力 50/75，火焰蓄力 50/100，Samus 三种光束均 40、炸弹 100，Simon 鞭子 34/50/80、斧头 60。原版探针在 6-4 报告 Mario 对库巴血量 1,250，其他角色 600。普通敌人血量是 Goomba 100、Koopa 125、Beetle 160、Bloopa 175、Cheep 飞行 50/水中 75、Piranha 75、Spiny 100、Hammer Bro 200、Lakitu 200。移植版已经改为按这些血量扣除，移除了原来把敌人固定成 1 点血的错误。带 bulletProof 的 Beetle 和 Bullet Bill 仍拒绝普通子弹，属于原版规则。

管道原版由 Character.enterPipeVert/enterPipeHorz 驱动，速度 50 px/s，进入时使用 stand cel，Mario 的大形态使用 crouch cel。角色进入遮挡层后才隐藏。事件管理器等待 500 ms 再载入目标房间，目标房间的竖管出口从管顶下方按显示对象高度开始上升，Bill、Mega Man、Samus 等角色高度不同。移植版增加了 Down、Right、Wait、Up 四段状态，记录 pipe、hidden、heroSprites 和房间号。六角色 × 三种强化形态的独立 Adobe/C++ 隐藏桌面采样保存在 cmake-build-debug/smc_adobe/pipe_review1..3，逐帧 PNG 和 CSV 均保留。管道查看器的时间戳仍需按房间切换分段阅读，跨房间的世界坐标差值没有被当作画面偏差统计。

原版还为受击敌人使用 30 Hz 闪色、白闪、短暂停顿和死亡抛物线。当前图集已经导出对应 Hit/White 帧，移植版接入了投射物命中去重、近战每次挥击去重、蓄力弹伤害、炸弹爆炸窗口、剑气四向碎片和敌人死亡抛物线。
